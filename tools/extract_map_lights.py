#!/usr/bin/env python3
import argparse
import json
import math
import os
import pickle
import re
import struct
import sys
import zlib

MPQ_FILE_IMPLODE = 0x00000100
MPQ_FILE_COMPRESS = 0x00000200
MPQ_FILE_ENCRYPTED = 0x00010000
MPQ_FILE_PATCH = 0x00100000
MPQ_FILE_SINGLE = 0x01000000
MPQ_FILE_SECTOR_CRC = 0x04000000
ATTEN = (0.0, 0.7, 0.03)
MAP_HALF = 32.0 * (1600.0 / 3.0)
GAMMA = 2.2
RADIUS_CAP = 40.0
RECORD_CAP = 8192
ADT_NAME = re.compile(r"^WORLD\\MAPS\\([^\\]+)\\([^\\]+)_(\d+)_(\d+)\.ADT$")


def crypt_table():
    table = [0] * 0x500
    seed = 0x00100001
    for index1 in range(0x100):
        index2 = index1
        for _ in range(5):
            seed = (seed * 125 + 3) % 0x2AAAAB
            temp1 = (seed & 0xFFFF) << 0x10
            seed = (seed * 125 + 3) % 0x2AAAAB
            temp2 = seed & 0xFFFF
            table[index2] = (temp1 | temp2) & 0xFFFFFFFF
            index2 += 0x100
    return table


CT = crypt_table()


def hash_string(text, hash_type):
    seed1 = 0x7FED7FED
    seed2 = 0xEEEEEEEE
    for ch in text.replace("/", "\\").upper():
        c = ord(ch)
        seed1 = (CT[(hash_type << 8) + c] ^ ((seed1 + seed2) & 0xFFFFFFFF)) & 0xFFFFFFFF
        seed2 = (c + seed1 + seed2 + ((seed2 << 5) & 0xFFFFFFFF) + 3) & 0xFFFFFFFF
    return seed1


def decrypt(data_bytes, key):
    data = list(struct.unpack("<%dI" % (len(data_bytes) // 4), data_bytes))
    seed = 0xEEEEEEEE
    for i in range(len(data)):
        seed = (seed + CT[0x400 + (key & 0xFF)]) & 0xFFFFFFFF
        ch = (data[i] ^ ((key + seed) & 0xFFFFFFFF)) & 0xFFFFFFFF
        key = ((((~key) << 0x15) & 0xFFFFFFFF) + 0x11111111) | (key >> 0x0B)
        key &= 0xFFFFFFFF
        seed = (ch + seed + ((seed << 5) & 0xFFFFFFFF) + 3) & 0xFFFFFFFF
        data[i] = ch
    return data


def read_header(handle):
    handle.seek(0)
    magic = handle.read(4)
    base = 0
    if magic == b"MPQ\x1b":
        _user_size, hdr_off, _user_hdr = struct.unpack("<III", handle.read(12))
        base = hdr_off
        handle.seek(base)
        magic = handle.read(4)
    if magic != b"MPQ\x1a":
        raise ValueError("bad magic %r" % (magic,))
    header_size, archive_size, fmt, shift = struct.unpack("<IIHH", handle.read(12))
    hash_off, block_off, hash_n, block_n = struct.unpack("<IIII", handle.read(16))
    hi_hash = hi_block = 0
    if fmt >= 1 and header_size >= 44:
        ext = handle.read(header_size - 32)
        if len(ext) >= 12:
            _hiblock, hi_hash, hi_block = struct.unpack_from("<QHH", ext, 0)
    hash_pos = (hi_hash << 32) | hash_off
    block_pos = (hi_block << 32) | block_off
    return {
        "base": base,
        "fmt": fmt,
        "shift": shift,
        "header_size": header_size,
        "archive_size": archive_size,
        "hash_pos": hash_pos,
        "block_pos": block_pos,
        "hash_n": hash_n,
        "block_n": block_n,
    }


class Archive:
    def __init__(self, path):
        self.path = path
        self.handle = open(path, "rb")
        self.header = read_header(self.handle)
        self.handle.seek(self.header["base"] + self.header["hash_pos"])
        raw_hash = self.handle.read(self.header["hash_n"] * 16)
        self.handle.seek(self.header["base"] + self.header["block_pos"])
        raw_block = self.handle.read(self.header["block_n"] * 16)
        if len(raw_hash) != self.header["hash_n"] * 16 or len(raw_block) != self.header["block_n"] * 16:
            raise ValueError("short table")
        self.hashes = decrypt(raw_hash, hash_string("(hash table)", 3))
        self.blocks = decrypt(raw_block, hash_string("(block table)", 3))
        bad = 0
        valid = 0
        for i in range(0, len(self.hashes), 4):
            bi = self.hashes[i + 3]
            if bi == 0xFFFFFFFF or bi == 0xFFFFFFFE:
                continue
            if bi < self.header["block_n"]:
                valid += 1
            else:
                bad += 1
        if bad > valid:
            raise ValueError("hash decrypt looks wrong")

    def close(self):
        self.handle.close()

    def lookup(self, name):
        ha = hash_string(name, 1)
        hb = hash_string(name, 2)
        start = hash_string(name, 0) & (self.header["hash_n"] - 1)
        n = self.header["hash_n"]
        for step in range(n):
            i = (start + step) & (n - 1)
            a, b, _loc, bi = self.hashes[i * 4:(i + 1) * 4]
            if bi == 0xFFFFFFFF:
                return None
            if a == ha and b == hb and bi != 0xFFFFFFFE:
                return bi
        return None

    def extract(self, name):
        bi = self.lookup(name)
        if bi is None:
            return None
        off, comp, uncomp, flags = self.blocks[bi * 4:(bi + 1) * 4]
        if flags & (MPQ_FILE_PATCH | MPQ_FILE_ENCRYPTED):
            return None
        if uncomp > 48 * 1024 * 1024 or comp > 48 * 1024 * 1024:
            return None
        self.handle.seek(self.header["base"] + off)
        sector = 512 << self.header["shift"]
        if flags & MPQ_FILE_SINGLE or not (flags & (MPQ_FILE_COMPRESS | MPQ_FILE_IMPLODE)):
            blob = self.handle.read(comp)
            if not (flags & (MPQ_FILE_COMPRESS | MPQ_FILE_IMPLODE)):
                return bytes(blob[:uncomp])
            if flags & MPQ_FILE_COMPRESS and blob and blob[0] == 2:
                try:
                    return zlib.decompress(blob[1:])
                except zlib.error:
                    return None
            return None
        nsectors = (uncomp + sector - 1) // sector
        table_bytes = self.handle.read((nsectors + 1) * 4)
        if len(table_bytes) < (nsectors + 1) * 4:
            return None
        offs = struct.unpack("<%dI" % (nsectors + 1), table_bytes)
        out = bytearray()
        for i in range(nsectors):
            self.handle.seek(self.header["base"] + off + offs[i])
            chunk = self.handle.read(offs[i + 1] - offs[i])
            if not chunk:
                return None
            plain = uncomp - sector * (nsectors - 1)
            stored = not (flags & MPQ_FILE_COMPRESS) or (
                len(chunk) >= sector or (i == nsectors - 1 and len(chunk) == plain and chunk[0] not in (0, 2, 8))
            )
            if stored:
                out += chunk
                continue
            mask = chunk[0]
            payload = chunk[1:]
            if mask == 0:
                out += payload
            elif mask == 2:
                try:
                    out += zlib.decompress(payload)
                except zlib.error:
                    return None
            else:
                return None
        return bytes(out[:uncomp])


def norm_path(text):
    return text.replace("/", "\\").strip().upper()


def interesting(key):
    return key.endswith(".ADT") or key.endswith(".M2") or key.endswith("\\MAP.DBC") or key == "DBFILESCLIENT\\MAP.DBC"


def archive_order(data_root):
    top = os.listdir(data_root)
    patches = []
    for name in top:
        if re.fullmatch(r"(?i)patch-.+\.mpq", name):
            path = os.path.join(data_root, name)
            if os.path.isfile(path):
                patches.append(path)
    locale = os.path.join(data_root, "enUS")
    locale_names = os.listdir(locale) if os.path.isdir(locale) else []
    locale_questions = []
    for name in locale_names:
        if re.fullmatch(r"(?i)patch-enus-.\.mpq", name):
            path = os.path.join(locale, name)
            if os.path.isfile(path):
                locale_questions.append(path)
    ordered = list(patches)
    ordered.extend(locale_questions)
    patch_mpq = os.path.join(data_root, "patch.MPQ")
    if os.path.isfile(patch_mpq):
        ordered.append(patch_mpq)
    patch_locale = os.path.join(locale, "patch-enUS.MPQ")
    if os.path.isfile(patch_locale):
        ordered.append(patch_locale)
    base_low_to_high = ["common.MPQ", "common-2.MPQ", "expansion.MPQ", "lichking.MPQ"]
    locale_low_to_high = [
        "locale-enUS.MPQ",
        "speech-enUS.MPQ",
        "expansion-locale-enUS.MPQ",
        "lichking-locale-enUS.MPQ",
        "expansion-speech-enUS.MPQ",
        "lichking-speech-enUS.MPQ",
    ]
    bases = []
    for name in reversed(base_low_to_high + locale_low_to_high):
        root = locale if name.lower().endswith("-enus.mpq") or "enus" in name.lower() else data_root
        path = os.path.join(root, name)
        if os.path.isfile(path):
            bases.append(path)
    ordered.extend(bases)
    return ordered


def cstring(buf, offset):
    if offset < 0 or offset >= len(buf):
        return ""
    end = buf.find(b"\x00", offset)
    if end < 0:
        end = len(buf)
    return buf[offset:end].decode("latin1", "replace")


def parse_map_dbc(blob):
    if not isinstance(blob, (bytes, bytearray)) or len(blob) < 20 or blob[:4] != b"WDBC":
        return None
    count, fields, rec_size, str_size = struct.unpack_from("<IIII", blob, 4)
    body = 20 + count * rec_size
    if fields != rec_size // 4 or body + str_size > len(blob):
        return None
    strings = blob[body:body + str_size]
    rows = []
    for i in range(count):
        rec = blob[20 + i * rec_size:20 + (i + 1) * rec_size]
        map_id = struct.unpack_from("<i", rec, 0)[0]
        directory = cstring(strings, struct.unpack_from("<I", rec, 4)[0])
        rows.append((map_id, directory))
    return {"count": count, "fields": fields, "record_size": rec_size, "rows": rows}


def read_values(blob, version, track, kind):
    if track + 20 > len(blob):
        return []
    _interp, _gs, time_count, _time_off, val_count, val_off = struct.unpack_from("<hHIIII", blob, track)
    sequences = []
    if version >= 264:
        if val_count == 0 or val_count > 64 or val_off <= 0 or val_off + val_count * 8 > len(blob):
            return []
        for seq in range(val_count):
            inner, inner_off = struct.unpack_from("<II", blob, val_off + seq * 8)
            sequences.append((inner, inner_off))
    else:
        sequences.append((val_count, val_off))
    values = []
    width = {"f": 4, "f3": 12, "u8": 1, "q": 8}[kind]
    for inner, inner_off in sequences:
        if inner == 0 or inner > 4096 or inner_off <= 0:
            continue
        if inner_off + inner * width > len(blob):
            continue
        for key in range(inner):
            at = inner_off + key * width
            if kind == "f":
                values.append(struct.unpack_from("<f", blob, at)[0])
            elif kind == "f3":
                values.append(struct.unpack_from("<3f", blob, at))
            elif kind == "u8":
                values.append(blob[at])
            else:
                raw = struct.unpack_from("<4h", blob, at)
                values.append(tuple(part / 32767.0 for part in raw))
    return values


def finite3(value):
    return all(math.isfinite(part) for part in value)


def ident():
    return ((1.0, 0.0, 0.0, 0.0), (0.0, 1.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0), (0.0, 0.0, 0.0, 1.0))


def mul4(a, b):
    rows = []
    for r in range(4):
        row = []
        for c in range(4):
            row.append(a[r][0] * b[0][c] + a[r][1] * b[1][c] + a[r][2] * b[2][c] + a[r][3] * b[3][c])
        rows.append(tuple(row))
    return tuple(rows)


def translation(x, y, z):
    return ((1.0, 0.0, 0.0, x), (0.0, 1.0, 0.0, y), (0.0, 0.0, 1.0, z), (0.0, 0.0, 0.0, 1.0))


def scaling(x, y, z):
    return ((x, 0.0, 0.0, 0.0), (0.0, y, 0.0, 0.0), (0.0, 0.0, z, 0.0), (0.0, 0.0, 0.0, 1.0))


def rotation(quat):
    x, y, z, w = quat
    n = x * x + y * y + z * z + w * w
    if n < 1.0e-12:
        return ident()
    s = 2.0 / n
    xx, yy, zz = x * x * s, y * y * s, z * z * s
    xy, xz, yz = x * y * s, x * z * s, y * z * s
    wx, wy, wz = w * x * s, w * y * s, w * z * s
    return (
        (1.0 - (yy + zz), xy - wz, xz + wy, 0.0),
        (xy + wz, 1.0 - (xx + zz), yz - wx, 0.0),
        (xz - wy, yz + wx, 1.0 - (xx + yy), 0.0),
        (0.0, 0.0, 0.0, 1.0),
    )


def apply4(matrix, point):
    x, y, z = point
    return (
        matrix[0][0] * x + matrix[0][1] * y + matrix[0][2] * z + matrix[0][3],
        matrix[1][0] * x + matrix[1][1] * y + matrix[1][2] * z + matrix[1][3],
        matrix[2][0] * x + matrix[2][1] * y + matrix[2][2] * z + matrix[2][3],
    )


def column_scale(matrix):
    best = 0.0
    for col in range(3):
        length = math.sqrt(matrix[0][col] ** 2 + matrix[1][col] ** 2 + matrix[2][col] ** 2)
        if length > best:
            best = length
    return best if best > 1.0e-8 else 1.0


def bone_local(pivot, quat, scale, trans):
    return mul4(
        translation(*pivot),
        mul4(rotation(quat), mul4(scaling(*scale), mul4(translation(-pivot[0], -pivot[1], -pivot[2]), translation(*trans)))),
    )


def first_vec3(values, default):
    for value in values:
        if finite3(value):
            return value
    return default


def first_quat(values):
    for value in values:
        if finite3(value) and math.isfinite(value[3]):
            return value
    return (0.0, 0.0, 0.0, 1.0)


def bone_matrices(blob, version):
    if len(blob) < 0x40 or blob[:4] != b"MD20":
        return None
    count, offset = struct.unpack_from("<II", blob, 0x2C)
    if count > 1024 or offset <= 0 or offset + count * 0x58 > len(blob):
        return None
    bones = []
    for index in range(count):
        at = offset + index * 0x58
        parent = struct.unpack_from("<h", blob, at + 8)[0]
        pivot = struct.unpack_from("<3f", blob, at + 0x4C)
        trans = first_vec3(read_values(blob, version, at + 0x10, "f3"), (0.0, 0.0, 0.0))
        quat = first_quat(read_values(blob, version, at + 0x24, "q"))
        scale = first_vec3(read_values(blob, version, at + 0x38, "f3"), (1.0, 1.0, 1.0))
        if not finite3(pivot) or not finite3(trans) or not finite3(scale):
            local = ident()
        else:
            local = bone_local(pivot, quat, scale, trans)
        bones.append((parent, local))
    resolved = [None] * count
    for _ in range(count):
        progress = False
        for index, (parent, local) in enumerate(bones):
            if resolved[index] is not None:
                continue
            if parent < 0 or parent >= count or parent == index:
                resolved[index] = local
                progress = True
            elif resolved[parent] is not None:
                resolved[index] = mul4(resolved[parent], local)
                progress = True
        if not progress:
            break
    for index, (parent, local) in enumerate(bones):
        if resolved[index] is None:
            resolved[index] = local
    return resolved


def best_color(values):
    chosen = None
    rank = -1.0
    for value in values:
        if not finite3(value):
            continue
        peak = max(value)
        if peak > rank:
            rank = peak
            chosen = value
    return chosen


def point_light_cutoff(color):
    peak = max(color)
    target = peak / (1.0 / 256.0)
    if peak <= 0.0 or target <= max(ATTEN[0], 1.0):
        return 0.0
    remaining = target - ATTEN[0]
    linear = ATTEN[1]
    radius = 2.0 * remaining / (linear + math.sqrt(linear * linear + 4.0 * ATTEN[2] * remaining))
    return min(radius, 200.0)


def parse_model_lights(blob):
    if not isinstance(blob, (bytes, bytearray)) or len(blob) < 0x110 or blob[:4] != b"MD20":
        return []
    version = struct.unpack_from("<I", blob, 4)[0]
    if version < 256 or version > 264:
        return []
    light_count, light_off = struct.unpack_from("<II", blob, 0x108)
    if light_count == 0 or light_count > 64 or light_off <= 0:
        return []
    stride = 16 + 7 * 20
    if light_off + light_count * stride > len(blob):
        return []
    matrices = bone_matrices(blob, version)
    if matrices is None:
        return []
    lights = []
    for index in range(light_count):
        at = light_off + index * stride
        kind, bone = struct.unpack_from("<Hh", blob, at)
        position = struct.unpack_from("<3f", blob, at + 4)
        if kind != 1 or not finite3(position):
            continue
        visibility = read_values(blob, version, at + 16 + 6 * 20, "u8")
        if visibility and max(visibility) <= 0:
            continue
        color = best_color(read_values(blob, version, at + 16 + 2 * 20, "f3"))
        intensities = [value for value in read_values(blob, version, at + 16 + 3 * 20, "f") if math.isfinite(value)]
        ends = [value for value in read_values(blob, version, at + 16 + 5 * 20, "f") if math.isfinite(value) and value > 0.0]
        if color is None or not ends:
            continue
        intensity = max(intensities) if intensities else 1.0
        if not math.isfinite(intensity) or intensity <= 0.0:
            continue
        stored = tuple(max(0.0, channel) * intensity for channel in color)
        if max(stored) <= 0.0 or not finite3(stored):
            continue
        if bone < 0 or bone >= len(matrices):
            model_pos = position
            bone_scale = 1.0
        else:
            model_pos = apply4(matrices[bone], position)
            bone_scale = column_scale(matrices[bone])
        if not finite3(model_pos) or not math.isfinite(bone_scale) or bone_scale <= 0.0:
            continue
        lights.append((model_pos, stored, max(ends) * bone_scale))
    return lights


def chunk_map(blob):
    found = {}
    offset = 0
    while offset + 8 <= len(blob):
        magic = blob[offset:offset + 4][::-1]
        size = struct.unpack_from("<I", blob, offset + 4)[0]
        start = offset + 8
        if size > len(blob) - start:
            break
        if magic not in found:
            found[magic] = blob[start:start + size]
        offset = start + size
    return found


def parse_adt(blob):
    chunks = chunk_map(blob)
    if struct.unpack_from("<I", chunks.get(b"MVER", b"\x00\x00\x00\x00"), 0)[0] != 18:
        return []
    names = chunks.get(b"MMDX")
    offsets = chunks.get(b"MMID")
    doodads = chunks.get(b"MDDF")
    if not names or not offsets or not doodads or len(offsets) % 4 or len(doodads) % 36:
        return []
    paths = []
    for index in range(len(offsets) // 4):
        paths.append(norm_path(cstring(names, struct.unpack_from("<I", offsets, index * 4)[0])))
    placements = []
    for index in range(len(doodads) // 36):
        name_id, _uid, px, py, pz, rx, ry, rz, scale, _flags = struct.unpack_from("<II3f3fHH", doodads, index * 36)
        if name_id >= len(paths) or not paths[name_id].endswith(".M2"):
            continue
        if not all(math.isfinite(part) for part in (px, py, pz, rx, ry, rz)):
            continue
        if scale == 0:
            continue
        placements.append((paths[name_id], px, py, pz, rx, ry, rz, scale / 1024.0))
    return placements


def linear_channel(channel, peak):
    gamma_channel = max(channel, 0.0)
    if peak <= 1.0:
        return gamma_channel ** GAMMA
    return (gamma_channel / peak) ** GAMMA * peak


def runtime_cutoff(color):
    peak = max(color)
    uploaded = tuple(linear_channel(channel, peak) for channel in color)
    return point_light_cutoff(uploaded)


def rx(angle):
    c, s = math.cos(angle), math.sin(angle)
    return ((1.0, 0.0, 0.0), (0.0, c, -s), (0.0, s, c))


def ry(angle):
    c, s = math.cos(angle), math.sin(angle)
    return ((c, 0.0, s), (0.0, 1.0, 0.0), (-s, 0.0, c))


def rz(angle):
    c, s = math.cos(angle), math.sin(angle)
    return ((c, -s, 0.0), (s, c, 0.0), (0.0, 0.0, 1.0))


def mul3(a, b):
    rows = []
    for r in range(3):
        rows.append(tuple(a[r][0] * b[0][c] + a[r][1] * b[1][c] + a[r][2] * b[2][c] for c in range(3)))
    return tuple(rows)


def apply3(matrix, point):
    return tuple(matrix[row][0] * point[0] + matrix[row][1] * point[1] + matrix[row][2] * point[2] for row in range(3))


def conventions():
    builders = [("model axes", lambda rxd, ryd, rzd: ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)))]
    axes = {
        "RxRyRz": lambda ax, ay, az: mul3(rx(ax), mul3(ry(ay), rz(az))),
        "RzRyRx": lambda ax, ay, az: mul3(rz(az), mul3(ry(ay), rx(ax))),
        "RyRzRx": lambda ax, ay, az: mul3(ry(ay), mul3(rz(az), rx(ax))),
        "RxRzRy": lambda ax, ay, az: mul3(rx(ax), mul3(rz(az), ry(ay))),
        "RyRxRz": lambda ax, ay, az: mul3(ry(ay), mul3(rx(ax), rz(az))),
        "RzRxRy": lambda ax, ay, az: mul3(rz(az), mul3(rx(ax), ry(ay))),
    }
    for name, build in axes.items():
        for sign, sign_name in ((1.0, "+"), (-1.0, "-")):
            for extra, extra_name in ((0.0, "z0"), (-90.0, "zm90"), (90.0, "zp90")):
                label = "%s %s %s" % (name, sign_name, extra_name)

                def make(build=build, sign=sign, extra=extra):
                    def apply_rot(rxd, ryd, rzd):
                        return build(
                            math.radians(sign * rxd),
                            math.radians(sign * ryd),
                            math.radians(sign * rzd + extra),
                        )

                    return apply_rot

                builders.append((label, make()))
    return builders


def place(placement, rotate):
    _directory, model, _base, px, py, pz, rxd, ryd, rzd, scale, mx, my, mz, cr, cg, cb, radius, _offset = placement
    origin = (MAP_HALF - pz, MAP_HALF - px, py)
    spun = apply3(rotate(rxd, ryd, rzd), (mx * scale, my * scale, mz * scale))
    return (origin[0] + spun[0], origin[1] + spun[1], origin[2] + spun[2], cr, cg, cb, radius, model)


def median(values):
    ordered = sorted(values)
    mid = len(ordered) // 2
    if len(ordered) % 2:
        return ordered[mid]
    return 0.5 * (ordered[mid - 1] + ordered[mid])


def score_convention(placements, rotate, oracle_by_base, offset_bases):
    grouped = {}
    for placement in placements:
        base = placement[2]
        if base not in offset_bases:
            continue
        point = place(placement, rotate)
        grouped.setdefault(base, []).append(point)
    distances = []
    for base, rows in oracle_by_base.items():
        if base not in offset_bases or base not in grouped:
            continue
        points = grouped[base]
        for row in rows:
            ox, oy, oz = row
            best = None
            for point in points:
                dist = (point[0] - ox) ** 2 + (point[1] - oy) ** 2 + (point[2] - oz) ** 2
                if best is None or dist < best:
                    best = dist
            if best is not None:
                distances.append(math.sqrt(best))
    return distances


def load_oracle(path):
    with open(path, "r", encoding="utf-8") as handle:
        document = json.load(handle)
    grouped = {}
    for light in document["lights"]:
        if light.get("source") != "m2_authored_light_placement":
            continue
        model = light["model"].replace("/", "\\")
        base = model.split("\\")[-1].lower()
        pos = light["world_position"]
        grouped.setdefault(base, []).append((float(pos[0]), float(pos[1]), float(pos[2])))
    return grouped


def smoke(archives):
    campfire = None
    brazier = None
    for archive in archives:
        if campfire is None:
            campfire = archive.extract(r"World\AZEROTH\ELWYNN\PASSIVEDOODADS\CAMPFIRE\ElwynnCampfire.m2")
        if brazier is None:
            brazier = archive.extract(r"World\GENERIC\ORC\PASSIVE DOODADS\BRAZIERS\TallBrazier01.m2")
    fires = parse_model_lights(campfire) if campfire else []
    braziers = parse_model_lights(brazier) if brazier else []
    if len(fires) != 1 or abs(fires[0][0][2] - 0.3672) > 0.01 or abs(fires[0][2] - 1.6666666) > 0.02:
        raise SystemExit("campfire light parse failed: %s" % (fires,))
    if len(braziers) != 1 or abs(braziers[0][0][2] - 1.805) > 0.05:
        raise SystemExit("brazier light parse failed: %s" % (braziers,))
    return fires[0], braziers[0]


def read_indexed(archives, index, key):
    tried = set()
    for slot in index.get(key, []):
        tried.add(slot)
        data = archives[slot].extract(key)
        if data:
            return data
    for slot, archive in enumerate(archives):
        if slot in tried:
            continue
        data = archive.extract(key)
        if data:
            return data
    return None


def main(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--data", default="/home/wotw/ProjectDescension/Data")
    parser.add_argument("--manifest", default="/home/wotw/ProjectDescension/MaterialCache/local_light_manifest.json")
    parser.add_argument("--output", default="")
    parser.add_argument("--report", default="/tmp/maplights-report.txt")
    parser.add_argument("--cache", default="/tmp/maplights-placements.pkl")
    args = parser.parse_args(argv)
    order = archive_order(args.data)
    archives = []
    opened = []
    for path in order:
        try:
            archives.append(Archive(path))
            opened.append(path)
        except (OSError, ValueError, struct.error) as exc:
            print("skip %s (%s)" % (path, exc), file=sys.stderr)
    print("opened %d archives" % len(archives), file=sys.stderr)
    smoke(archives)
    print("smoke ok", file=sys.stderr)
    index = {}
    listfile_notes = []
    for slot, archive in enumerate(archives):
        blob = archive.extract("(listfile)")
        if not blob:
            listfile_notes.append("no listfile %s" % os.path.basename(archive.path))
            continue
        text = blob.decode("latin1", "replace")
        added = 0
        for line in text.splitlines():
            key = norm_path(line)
            if not interesting(key):
                continue
            chain = index.get(key)
            if chain is None:
                index[key] = [slot]
                added += 1
            elif chain[-1] != slot:
                chain.append(slot)
        listfile_notes.append("%s indexed %d" % (os.path.basename(archive.path), added))
        print("indexed %s" % os.path.basename(archive.path), file=sys.stderr)
    map_key = "DBFILESCLIENT\\MAP.DBC"
    map_blob = read_indexed(archives, index, map_key)
    parsed = parse_map_dbc(map_blob) if map_blob else None
    if parsed is None or parsed["count"] != 377 or parsed["fields"] != 66 or parsed["record_size"] != 264:
        raise SystemExit("Map.dbc winner is not the 377-row file: %s" % (None if parsed is None else (parsed["count"], parsed["fields"], parsed["record_size"])))
    map_source = None
    for slot in index.get(map_key, []):
        trial = archives[slot].extract(map_key)
        if trial and trial[:4] == b"WDBC":
            map_source = os.path.basename(archives[slot].path)
            break
    directories = {}
    for map_id, directory in parsed["rows"]:
        directories.setdefault(directory.upper(), []).append(map_id)
    adts = []
    folders = set()
    for key in index:
        match = ADT_NAME.match(key)
        if not match or match.group(1) != match.group(2):
            continue
        if "_OBJ" in key or "_TEX" in key or "_LOD" in key:
            continue
        adts.append(key)
        folders.add(match.group(1))
    print("adts %d folders %d" % (len(adts), len(folders)), file=sys.stderr)
    model_uses = {}
    adt_fail = 0
    for number, key in enumerate(adts):
        if number % 400 == 0:
            print("adt %d/%d" % (number, len(adts)), file=sys.stderr)
        blob = read_indexed(archives, index, key)
        if not blob:
            adt_fail += 1
            continue
        folder = ADT_NAME.match(key).group(1)
        for model, px, py, pz, rxd, ryd, rzd, scale in parse_adt(blob):
            model_uses.setdefault(model, []).append((folder, px, py, pz, rxd, ryd, rzd, scale))
    print("models referenced %d adt failures %d" % (len(model_uses), adt_fail), file=sys.stderr)
    parsed_models = {}
    model_fail = 0
    for number, model in enumerate(model_uses):
        if number % 500 == 0:
            print("m2 %d/%d" % (number, len(model_uses)), file=sys.stderr)
        blob = read_indexed(archives, index, model)
        if not blob:
            model_fail += 1
            parsed_models[model] = []
            continue
        parsed_models[model] = parse_model_lights(blob)
    placements = []
    contributed = {}
    for model, uses in model_uses.items():
        lights = parsed_models.get(model) or []
        if not lights:
            continue
        base = model.split("\\")[-1].lower()
        for folder, px, py, pz, rxd, ryd, rzd, scale in uses:
            if folder not in directories:
                continue
            contributed[model] = contributed.get(model, 0) + len(lights)
            for model_pos, color, end_scale in lights:
                reach = end_scale * scale
                cutoff = runtime_cutoff(color)
                radius = min(reach, cutoff, RADIUS_CAP)
                if not math.isfinite(radius) or radius <= 0.0:
                    continue
                offset = math.sqrt(model_pos[0] ** 2 + model_pos[1] ** 2 + model_pos[2] ** 2)
                placements.append((folder, model, base, px, py, pz, rxd, ryd, rzd, scale, model_pos[0], model_pos[1], model_pos[2], color[0], color[1], color[2], radius, offset))
    with open(args.cache, "wb") as handle:
        pickle.dump({"placements": placements, "directories": directories, "contributed": contributed, "map_source": map_source, "order": opened}, handle)
    print("placements %d cached" % len(placements), file=sys.stderr)
    oracle = load_oracle(args.manifest)
    offset_bases = {item[2] for item in placements if item[17] > 0.5}
    ranked = []
    for label, rotate in conventions():
        distances = score_convention(placements, rotate, oracle, offset_bases)
        if not distances:
            continue
        ranked.append((median(distances), len(distances), label, rotate, distances))
    ranked.sort(key=lambda item: (item[0], item[1], item[2]))
    lines = []
    lines.append("archive order high to low:")
    for path in opened:
        lines.append("  %s" % os.path.relpath(path, args.data))
    lines.append("listfiles:")
    lines.extend("  %s" % note for note in listfile_notes)
    lines.append("Map.dbc winner: %s records=377 fields=66" % map_source)
    lines.append("adt files: %d failures: %d model extract failures: %d" % (len(adts), adt_fail, model_fail))
    lines.append("placements before map multiply: %d" % len(placements))
    lines.append("offset basenames: %s" % ", ".join(sorted(offset_bases)))
    if not ranked:
        lines.append("no oracle distances")
        chosen = None
    else:
        chosen = ranked[0]
        lines.append("chosen rotation: %s median %.4f yards over %d oracle rows" % (chosen[2], chosen[0], chosen[1]))
        for item in ranked[:8]:
            lines.append("  %.4f n=%d %s" % (item[0], item[1], item[2]))
        farthest = sorted(chosen[4], reverse=True)[:8]
        lines.append("farthest matches: %s" % ", ".join("%.2f" % dist for dist in farthest))
    lines.append("models:")
    for model, count in sorted(contributed.items(), key=lambda item: (-item[1], item[0]))[:80]:
        lines.append("  %6d %s" % (count, model))
    wrote = False
    record_count = 0
    if chosen is not None and chosen[0] <= 1.0 and chosen[1] >= 10:
        records = []
        for placement in placements:
            world = place(placement, chosen[3])
            for map_id in directories.get(placement[0], []):
                records.append((map_id, world[0], world[1], world[2], world[3], world[4], world[5], world[6]))
        records.sort()
        record_count = len(records)
        lines.append("records: %d" % record_count)
        if record_count > RECORD_CAP:
            lines.append("over cap %d; file not written" % RECORD_CAP)
        elif args.output:
            with open(args.output, "wb") as handle:
                handle.write(struct.pack("<4sII", b"VML1", 1, record_count))
                for rec in records:
                    handle.write(struct.pack("<i3f3f3ff", rec[0], rec[1], rec[2], rec[3], rec[4], rec[5], rec[6], 0.0, 0.7, 0.03, rec[7]))
            wrote = True
            lines.append("wrote %s" % args.output)
    else:
        lines.append("oracle gate failed; file not written")
    lines.append("wrote: %s" % wrote)
    report = "\n".join(lines) + "\n"
    with open(args.report, "w", encoding="utf-8") as handle:
        handle.write(report)
    print(report)
    for archive in archives:
        archive.close()
    return 0 if wrote else 2


if __name__ == "__main__":
    sys.exit(main())
