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
RECORD_CAP = 1048576
POINT_RECORD_COUNT = 2976
ADT_NAME = re.compile(r"^WORLD\\MAPS\\([^\\]+)\\([^\\]+)_(\d+)_(\d+)\.ADT$")
GLOW_ALLOW = frozenset(path.replace("/", "\\").strip().upper() for path in (
    r"World\AZEROTH\ELWYNN\PASSIVEDOODADS\LAMPPOST\LampPost.m2",
    r"world\AZEROTH\LORDRN\PASSIVEDOODADS\LAMPPOST\LampPost.m2",
    r"World\Expansion02\Doodads\Generic\Forsaken\FK_LampHanging.M2",
    r"World\Expansion02\Doodads\Generic\Forsaken\FK_Lamppost.m2",
    r"World\Expansion02\Doodads\Generic\VRYKUL\Chandelier\VR_Chandelier_01.M2",
    r"World\Expansion02\Doodads\Generic\VRYKUL\LAMPPOST\VR_LampPost_01.m2",
    r"World\Expansion02\Doodads\Generic\VRYKUL\LAMPPOST\VR_LampPost_Snow_01.M2",
    r"World\Expansion02\Doodads\Generic\VRYKUL\Lights\VR_HangingLight_01.M2",
    r"World\Expansion02\Doodads\Generic\VRYKUL\Lights\VR_HangingLight_02.M2",
    r"World\Expansion02\Doodads\Generic\VRYKUL\Lights\VR_HangingLight_03.M2",
    r"World\Expansion02\Doodads\Generic\VRYKUL\Lights\VR_StandingLight_01.M2",
    r"World\Expansion02\Doodads\Generic\VRYKUL\Lights\VR_StandingLight_Snow_01.M2",
    r"World\Expansion02\Doodads\GrizzlyHills\Trappers\TrapperLamppost_01.M2",
    r"world\EXPANSION04\DOODADS\pandaren\LANTERN\PA_LANTERN_HOUSE_01.M2",
    r"World\GENERIC\HUMAN\PASSIVE DOODADS\HangingLanterns\GeneralHangingLantern01.m2",
    r"World\GENERIC\HUMAN\PASSIVE DOODADS\LampPosts\DuskwoodLamppost.m2",
    r"world\GENERIC\Orc\Passive Doodads\lanterns\orc_walllantern_01.m2",
    r"World\GENERIC\TAUREN\PASSIVE DOODADS\LAMPPOSTS\TaurenLampPost02.m2",
    r"World\Expansion02\Doodads\Generic\VRYKUL\Torch\VR_Torch_01.M2",
    r"World\Expansion02\Doodads\Generic\VRYKUL\Torch\VR_Torch_01_Blue.M2",
    r"World\Expansion02\Doodads\Generic\VRYKUL\Torch\VR_Torch_Snow01.M2",
    r"World\Expansion02\Doodads\ZulDrak\Decorations\ZulDrak_Torch_01.M2",
    r"World\Generic\PassiveDoodads\Lights\Bigcandle.m2",
    r"World\GENERIC\PASSIVEDOODADS\LIGHTS\FreestandingTorch01.m2",
    r"world\GENERIC\PASSIVEDOODADS\lights\generaltorch03.M2",
    r"world\Expansion06\Doodads\tauren\7TR_TAUREN_BRAZIER_LIT01.M2",
    r"World\GENERIC\ORC\PASSIVE DOODADS\FIREPITS\LargeFirePit01.m2",
    r"world\expansion07\doodads\dungeon\doodads\8DU_MECHAGON_FLOODLIGHTS07.M2",
    r"world\expansion07\doodads\dungeon\doodads\8DU_MECHAGON_FLOODLIGHTS08.M2",
    r"world\expansion07\doodads\dungeon\doodads\8DU_MECHAGON_FLOODLIGHTS09.M2",
    r"world\expansion07\doodads\dungeon\doodads\8du_mechagon_floodlights10.m2",
    r"world\expansion07\doodads\dungeon\doodads\8DU_MECHAGON_FLOODLIGHTS11.M2",
    r"world\expansion07\doodads\dungeon\doodads\8du_mechagon_floodlights12.m2",
    r"world\expansion07\doodads\dungeon\doodads\8du_mechagon_teslacoil03.m2",
    r"world\Expansiona01\doodads\eos\azzar\faire\Azz_floodlight01.m2",
    r"World\Expansion02\Doodads\Generic\Forsaken\FK_PlagueBarrel.m2",
    r"World\Expansion02\Doodads\Generic\Forsaken\FK_PlagueBarrelBroken01.m2",
    r"World\Expansion02\Doodads\Generic\Forsaken\FK_PlagueBarrelBroken02.m2",
    r"World\Expansion02\Doodads\Generic\Scourge\SC_PlagueBarrel.M2",
    r"World\Expansion02\Doodads\Generic\Scourge\SC_PlagueBarrel_02.M2",
))
ELWYNN_LAMP = r"WORLD\AZEROTH\ELWYNN\PASSIVEDOODADS\LAMPPOST\LAMPPOST.M2"
GOLDSHIRE_TILES = frozenset((
    r"WORLD\MAPS\AZEROTH\AZEROTH_31_49.ADT",
    r"WORLD\MAPS\AZEROTH\AZEROTH_31_48.ADT",
    r"WORLD\MAPS\AZEROTH\AZEROTH_31_50.ADT",
    r"WORLD\MAPS\AZEROTH\AZEROTH_30_49.ADT",
    r"WORLD\MAPS\AZEROTH\AZEROTH_32_49.ADT",
))
GOLDSHIRE_POST = (-9477.8, 51.9, 57.0)
ELWYNN_BOX = (-10254.0, -7939.0, -1935.0, 1535.0)
STORMWIND_BOX = (-9154.0, -7995.0, -14.0, 1722.0)
SIBLING_TOKENS = ("GLOW", "FIRE", "FLAME", "SWIRL")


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
    width = {"f": 4, "f3": 12, "u8": 1, "q": 8, "h": 2}[kind]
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
            elif kind == "h":
                values.append(struct.unpack_from("<h", blob, at)[0] / 32767.0)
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


def array_at(blob, offset):
    if offset + 8 > len(blob):
        return 0, 0
    return struct.unpack_from("<II", blob, offset)


def basename(path):
    return path.replace("/", "\\").rsplit("\\", 1)[-1].upper()


def dxt_rgb(c0, c1, code, four):
    def expand(packed):
        return (
            (packed >> 11) * 255 // 31,
            ((packed >> 5) & 63) * 255 // 63,
            (packed & 31) * 255 // 31,
        )

    r0, g0, b0 = expand(c0)
    r1, g1, b1 = expand(c1)
    if four or c0 > c1:
        return (
            ((r0, g0, b0), (r1, g1, b1),
             ((2 * r0 + r1) // 3, (2 * g0 + g1) // 3, (2 * b0 + b1) // 3),
             ((r0 + 2 * r1) // 3, (g0 + 2 * g1) // 3, (b0 + 2 * b1) // 3))[code]
        )
    if code == 3:
        return (0, 0, 0)
    if code == 2:
        return ((r0 + r1) // 2, (g0 + g1) // 2, (b0 + b1) // 2)
    return ((r0, g0, b0), (r1, g1, b1))[code]


def decode_blp_average(blob):
    if not isinstance(blob, (bytes, bytearray)) or len(blob) < 148 or blob[:4] != b"BLP2":
        return None
    enc, alpha_depth, alpha_kind, _mips = struct.unpack_from("<BBBB", blob, 8)
    width, height = struct.unpack_from("<II", blob, 12)
    mip_off = struct.unpack_from("<I", blob, 20)[0]
    mip_size = struct.unpack_from("<I", blob, 84)[0]
    if width <= 0 or height <= 0 or width > 4096 or height > 4096:
        return None
    if mip_off <= 0 or mip_size <= 0 or mip_off + mip_size > len(blob):
        return None
    raw = blob[mip_off:mip_off + mip_size]
    pixels = []
    if enc == 2:
        block = 16 if alpha_depth >= 4 else 8
        blocks_x = (width + 3) // 4
        blocks_y = (height + 3) // 4
        if len(raw) < blocks_x * blocks_y * block:
            return None
        for by in range(blocks_y):
            for bx in range(blocks_x):
                at = (by * blocks_x + bx) * block
                chunk = raw[at:at + block]
                four = block == 16
                if four:
                    if alpha_kind == 7:
                        a0, a1 = chunk[0], chunk[1]
                        bits = int.from_bytes(chunk[2:8], "little")
                        alphas = [a0, a1]
                        if a0 > a1:
                            for step in range(6):
                                alphas.append(((6 - step) * a0 + (step + 1) * a1) // 7)
                        else:
                            for step in range(4):
                                alphas.append(((4 - step) * a0 + (step + 1) * a1) // 5)
                            alphas.extend((0, 255))
                        table = [alphas[(bits >> (3 * i)) & 7] for i in range(16)]
                    else:
                        bits = int.from_bytes(chunk[:8], "little")
                        table = [((bits >> (4 * i)) & 15) * 17 for i in range(16)]
                    c0, c1, cb = struct.unpack_from("<HHI", chunk, 8)
                else:
                    c0, c1, cb = struct.unpack_from("<HHI", chunk, 0)
                    table = [0 if (not (c0 > c1) and ((cb >> (2 * i)) & 3) == 3) else 255 for i in range(16)]
                for i in range(16):
                    rgb = dxt_rgb(c0, c1, (cb >> (2 * i)) & 3, four)
                    x = bx * 4 + (i % 4)
                    y = by * 4 + (i // 4)
                    if x < width and y < height:
                        pixels.append((rgb[0], rgb[1], rgb[2], table[i]))
    elif enc == 1:
        if 148 + 1024 > len(blob) or len(raw) < width * height:
            return None
        for idx in raw[:width * height]:
            blue, green, red, alpha = struct.unpack_from("<4B", blob, 148 + idx * 4)
            if alpha_depth == 0:
                alpha = 255
            pixels.append((red, green, blue, alpha))
    else:
        return None
    kept = [pixel for pixel in pixels if pixel[3] > 16 and max(pixel[0], pixel[1], pixel[2]) > 40]
    if not kept:
        return None
    count = float(len(kept))
    return tuple(sum(pixel[channel] for pixel in kept) / count / 255.0 for channel in range(3))


def texture_names(blob):
    count, offset = array_at(blob, 0x50)
    names = []
    if count > 256 or offset <= 0 or offset + count * 16 > len(blob):
        return names
    for index in range(count):
        _typ, _flags, length, name_off = struct.unpack_from("<IIII", blob, offset + index * 16)
        if length and 0 < name_off < len(blob):
            names.append(cstring(blob, name_off))
        else:
            names.append("")
    return names


def texture_lookup(blob):
    count, offset = array_at(blob, 0x80)
    if count > 4096 or offset <= 0 or offset + count * 2 > len(blob):
        return []
    return [struct.unpack_from("<H", blob, offset + index * 2)[0] for index in range(count)]


def material_rows(blob):
    count, offset = array_at(blob, 0x70)
    found = []
    if count > 1024 or offset <= 0 or offset + count * 4 > len(blob):
        return found
    for index in range(count):
        found.append(struct.unpack_from("<HH", blob, offset + index * 4))
    return found


def color_tracks(blob, version):
    count, offset = array_at(blob, 0x48)
    tracks = []
    if count > 256 or offset <= 0:
        return tracks
    for index in range(count):
        at = offset + index * 40
        if at + 40 > len(blob):
            break
        rgb = best_color(read_values(blob, version, at, "f3"))
        alphas = [value for value in read_values(blob, version, at + 20, "h") if math.isfinite(value)]
        tracks.append((rgb, max(alphas) if alphas else 1.0))
    return tracks


def skin_bytes(model_path, fetch):
    stem = model_path[:-3] if model_path.endswith(".M2") else model_path
    for suffix in ("00.SKIN", ".SKIN"):
        blob = fetch(stem + suffix)
        if blob and len(blob) >= 4 and blob[:4] == b"SKIN":
            return blob
    return None


def submesh_center(model, skin, submesh):
    vcount, voff = array_at(model, 0x3C)
    scount, soff = array_at(skin, 28)
    lcount, loff = array_at(skin, 4)
    if submesh >= scount or soff <= 0 or soff + (submesh + 1) * 0x30 > len(skin):
        return None
    _ident, _level, start, count = struct.unpack_from("<4H", skin, soff + submesh * 0x30)
    if count == 0 or count > 100000:
        return None
    acc = [0.0, 0.0, 0.0]
    used = 0
    for index in range(start, start + count):
        vertex = index
        if lcount and loff > 0 and index < lcount and loff + (index + 1) * 2 <= len(skin):
            vertex = struct.unpack_from("<H", skin, loff + index * 2)[0]
        if vertex >= vcount or voff <= 0 or voff + (vertex + 1) * 48 > len(model):
            continue
        pos = struct.unpack_from("<3f", model, voff + vertex * 48)
        if not finite3(pos):
            continue
        acc[0] += pos[0]
        acc[1] += pos[1]
        acc[2] += pos[2]
        used += 1
    if used == 0:
        return None
    return (acc[0] / used, acc[1] / used, acc[2] / used)


def near_white(color):
    return color is not None and min(color) >= 0.97


def sibling_basename(name):
    base = basename(name)
    if not base or base == "GLOW32.BLP":
        return False
    return any(token in base for token in SIBLING_TOKENS)


def parse_glow_card(model_path, blob, fetch):
    if not isinstance(blob, (bytes, bytearray)) or len(blob) < 0x130 or blob[:4] != b"MD20":
        return "not an m2"
    version = struct.unpack_from("<I", blob, 4)[0]
    if version < 256 or version > 264:
        return "m2 version %s" % version
    skin = skin_bytes(model_path, fetch)
    if skin is None:
        return "no skin"
    names = texture_names(blob)
    lookup = texture_lookup(blob)
    mats = material_rows(blob)
    bcount, boff = array_at(skin, 36)
    if bcount <= 0 or bcount > 512 or boff <= 0 or boff + bcount * 0x18 > len(skin):
        return "no batches"
    glow_subs = []
    tint_ids = []
    siblings = []
    for index in range(bcount):
        batch = struct.unpack_from("<BBHHHHHHHH", skin, boff + index * 0x18)
        submesh = batch[3]
        color_index = batch[5]
        material = batch[6]
        ntex = batch[8]
        combo = batch[9]
        batch_names = []
        for slot in range(ntex):
            look = combo + slot
            if look >= len(lookup):
                continue
            tex_index = lookup[look]
            if tex_index >= len(names):
                continue
            batch_names.append(names[tex_index])
        if any(basename(name) == "GLOW32.BLP" for name in batch_names):
            if submesh not in glow_subs:
                glow_subs.append(submesh)
            if color_index != 65535:
                tint_ids.append(color_index)
        flags, blend = mats[material] if material < len(mats) else (0, 0)
        if flags & 0x01 and blend in (3, 4):
            for name in batch_names:
                if sibling_basename(name) and name not in siblings:
                    siblings.append(name)
    centers = []
    for submesh in glow_subs:
        center = submesh_center(blob, skin, submesh)
        if center is not None:
            centers.append(center)
    if not centers:
        return "no glow card"
    center = tuple(sum(point[axis] for point in centers) / float(len(centers)) for axis in range(3))
    tracks = color_tracks(blob, version)
    chosen = []
    seen = set()
    for color_index in tint_ids:
        if color_index in seen or color_index >= len(tracks):
            continue
        seen.add(color_index)
        rgb, alpha = tracks[color_index]
        if rgb is None or near_white(rgb) or not math.isfinite(alpha) or alpha <= 0.0:
            continue
        chosen.append((rgb, alpha))
    source = None
    color = None
    if chosen:
        alpha = max(item[1] for item in chosen)
        color = tuple(sum(item[0][axis] for item in chosen) / float(len(chosen)) * alpha for axis in range(3))
        source = "tint"
    else:
        best_peak = -1.0
        best = None
        best_name = None
        for name in siblings:
            sample = decode_blp_average(fetch(name))
            if sample is None:
                continue
            peak = max(sample)
            if peak > best_peak:
                best_peak = peak
                best = sample
                best_name = basename(name)
        if best is not None:
            color = best
            source = "sibling %s" % best_name
        else:
            glow_name = None
            for name in names:
                if basename(name) == "GLOW32.BLP":
                    glow_name = name
                    break
            if glow_name is None:
                return "no glow texture"
            sample = decode_blp_average(fetch(glow_name))
            if sample is None:
                return "glow32 did not decode"
            color = sample
            source = "glow32"
    if color is None or not finite3(color) or max(color) <= 0.0:
        return "empty colour"
    radius = min(runtime_cutoff(color), RADIUS_CAP)
    if not math.isfinite(radius) or radius <= 0.0:
        return "no reach"
    return {"center": center, "color": color, "radius": radius, "source": source}


def resolved_card(model_path, blob, fetch):
    lights = parse_model_lights(blob) if blob else []
    if lights:
        return None, lights
    return parse_glow_card(model_path, blob, fetch), lights


def close3(got, want, tol=0.05):
    return got is not None and len(got) >= 3 and all(abs(got[index] - want[index]) <= tol for index in range(3))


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


def model_axes(rxd, ryd, rzd):
    return ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0))


def mul33(a, b):
    return tuple(tuple(sum(a[row][k] * b[k][col] for k in range(3)) for col in range(3)) for row in range(3))


def axis_turn(axis, angle):
    cosine, sine = math.cos(angle), math.sin(angle)
    i_index = (2, 2, 1)[axis]
    j_index = (1, 0, 0)[axis]
    rows = [[1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0]]
    rows[j_index][j_index] = cosine
    rows[j_index][i_index] = sine
    rows[i_index][j_index] = -sine
    rows[i_index][i_index] = cosine
    return tuple(tuple(row) for row in rows)


def client_card_matrix(rxd, ryd, rzd):
    local = ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (0.0, -1.0, 0.0))
    yaw = axis_turn(1, math.radians(ryd - 90.0))
    pitch = axis_turn(2, math.radians(rxd))
    roll = axis_turn(0, math.radians(-rzd))
    mixed = mul33(mul33(yaw, mul33(pitch, roll)), local)
    return (
        (-mixed[2][0], -mixed[2][1], -mixed[2][2]),
        (-mixed[0][0], -mixed[0][1], -mixed[0][2]),
        (mixed[1][0], mixed[1][1], mixed[1][2]),
    )


def inside_xy(x, y, box):
    return box[0] <= x <= box[1] and box[2] <= y <= box[3]


def pole_origin(placement):
    return (MAP_HALF - placement[5], MAP_HALF - placement[3], placement[4])


def eastern_kingdoms(placement, directories):
    return any(map_id in (0, 4418) for map_id in directories.get(placement[0], ()))


def zone_card(placement, directories):
    origin = pole_origin(placement)
    in_box = inside_xy(origin[0], origin[1], ELWYNN_BOX) or inside_xy(origin[0], origin[1], STORMWIND_BOX)
    return in_box and eastern_kingdoms(placement, directories)


def card_spin(placement, fallback, directories):
    if zone_card(placement, directories):
        return client_card_matrix
    return fallback


def turned_cards_sane(card_placements, directories):
    posts = [item for item in card_placements if item[1] == ELWYNN_LAMP and zone_card(item, directories)]
    if len(posts) < 10:
        return "elwynn posts %d" % len(posts)
    pair = None
    for index, left in enumerate(posts):
        for right in posts[index + 1:index + 40]:
            delta = abs(((left[7] - right[7] + 180.0) % 360.0) - 180.0)
            err = abs(delta - 180.0)
            if pair is None or err < pair[0]:
                pair = (err, left, right)
    if pair is None or pair[0] > 1.0:
        return "no opposite elwynn posts"

    def horiz(item):
        world = place(item, client_card_matrix)
        origin = pole_origin(item)
        return (world[0] - origin[0], world[1] - origin[1], world[2] - origin[2])

    left, right = horiz(pair[1]), horiz(pair[2])
    if left[0] * right[0] + left[1] * right[1] >= 0.0:
        return "opposite posts face the same way"
    for item, offset in ((pair[1], left), (pair[2], right)):
        if abs(offset[2] - item[12] * item[9]) > 0.25:
            return "arm height moved"
    nearest = None
    for item in posts:
        dist = math.dist(pole_origin(item), GOLDSHIRE_POST)
        if nearest is None or dist < nearest[0]:
            nearest = (dist, item)
    if nearest[0] > 1.0:
        return "goldshire pole missing"
    turned = place(nearest[1], client_card_matrix)
    plain = place(nearest[1], model_axes)
    if math.dist(turned[:3], plain[:3]) < 0.3:
        return "goldshire arm did not turn"
    return None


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


def first_file(archives, name):
    if not name:
        return None
    for archive in archives:
        data = archive.extract(name)
        if data:
            return data
    return None


def cached_fetch(archives):
    cache = {}

    def fetch(name):
        key = norm_path(name)
        if key not in cache:
            cache[key] = first_file(archives, name)
        return cache[key]

    return fetch


def expect_card(path, fetch):
    blob = fetch(path)
    card, lights = resolved_card(norm_path(path), blob, fetch)
    if lights:
        raise SystemExit("%s already has %d point lights: %s" % (path, len(lights), card))
    if not isinstance(card, dict):
        raise SystemExit("%s: %s" % (path, card))
    print("%s %s center %s radius %.2f" % (basename(path), card["source"], 
          tuple(round(part, 3) for part in card["center"]), card["radius"]), file=sys.stderr)
    print("  colour %s" % (tuple(round(part, 3) for part in card["color"]),), file=sys.stderr)
    return card


def smoke(archives):
    if len(GLOW_ALLOW) != 40:
        raise SystemExit("glow allow-list has %d paths" % len(GLOW_ALLOW))
    sign = r"WORLD\EXPANSION02\DOODADS\GENERIC\FORSAKEN\FK_SIGNPOST.M2"
    if sign in GLOW_ALLOW:
        raise SystemExit("signpost is on the glow allow-list")
    fetch = cached_fetch(archives)
    campfire = fetch(r"World\AZEROTH\ELWYNN\PASSIVEDOODADS\CAMPFIRE\ElwynnCampfire.m2")
    brazier = fetch(r"World\GENERIC\ORC\PASSIVE DOODADS\BRAZIERS\TallBrazier01.m2")
    fires = parse_model_lights(campfire) if campfire else []
    braziers = parse_model_lights(brazier) if brazier else []
    if len(fires) != 1 or abs(fires[0][0][2] - 0.3672) > 0.01 or abs(fires[0][2] - 1.6666666) > 0.02:
        raise SystemExit("campfire light parse failed: %s" % (fires,))
    if len(braziers) != 1 or abs(braziers[0][0][2] - 1.805) > 0.05:
        raise SystemExit("brazier light parse failed: %s" % (braziers,))
    elwynn = expect_card(ELWYNN_LAMP, fetch)
    if abs(elwynn["center"][2] - 2.86) > 0.15 or not close3(elwynn["color"], (0.87, 0.63, 0.0)) or abs(elwynn["radius"] - 40.0) > 0.01:
        raise SystemExit("elwynn card %s" % (elwynn,))
    dusk = expect_card(r"World\GENERIC\HUMAN\PASSIVE DOODADS\LampPosts\DuskwoodLamppost.m2", fetch)
    if not finite3(dusk["center"]) or dusk["color"][0] <= 0.6 or dusk["color"][1] <= 0.4 or dusk["color"][2] >= 0.25 or abs(dusk["radius"] - 40.0) > 0.01:
        raise SystemExit("duskwood card %s" % (dusk,))
    forsaken = expect_card(r"World\Expansion02\Doodads\Generic\Forsaken\FK_Lamppost.m2", fetch)
    if not close3(forsaken["color"], (0.851, 0.631, 0.243)):
        raise SystemExit("forsaken lamp %s" % (forsaken,))
    orc = expect_card(r"world\GENERIC\Orc\Passive Doodads\lanterns\orc_walllantern_01.m2", fetch)
    if not close3(orc["color"], (0.953, 0.651, 0.0)):
        raise SystemExit("orc lantern %s" % (orc,))
    barrel = expect_card(r"World\Expansion02\Doodads\Generic\Forsaken\FK_PlagueBarrel.m2", fetch)
    if not close3(barrel["color"], (0.0, 0.953, 0.200)):
        raise SystemExit("forsaken barrel %s" % (barrel,))
    scourge = expect_card(r"World\Expansion02\Doodads\Generic\Scourge\SC_PlagueBarrel.M2", fetch)
    if not close3(scourge["color"], (1.0, 0.471, 0.0)):
        raise SystemExit("scourge barrel %s" % (scourge,))
    green = expect_card(r"World\Expansion02\Doodads\Generic\Scourge\SC_PlagueBarrel_02.M2", fetch)
    if not close3(green["color"], (0.329, 1.0, 0.0)):
        raise SystemExit("green barrel %s" % (green,))
    blue = expect_card(r"World\Expansion02\Doodads\Generic\VRYKUL\Torch\VR_Torch_01_Blue.M2", fetch)
    if not (blue["color"][2] > blue["color"][0] and blue["color"][2] > 0.4):
        raise SystemExit("blue torch %s" % (blue,))
    candle = expect_card(r"World\Generic\PassiveDoodads\Lights\Bigcandle.m2", fetch)
    if candle["source"] != "glow32" or not close3(candle["color"], (0.87, 0.63, 0.0)):
        raise SystemExit("big candle %s" % (candle,))
    flood = expect_card(r"world\expansion07\doodads\dungeon\doodads\8DU_MECHAGON_FLOODLIGHTS07.M2", fetch)
    if flood["source"] != "tint" or flood["color"][0] <= 0.85 or not (0.7 < flood["color"][1] < 0.95) or not (0.3 < flood["color"][2] < 0.55):
        raise SystemExit("mechagon flood %s" % (flood,))
    lord = fetch(r"world\AZEROTH\LORDRN\PASSIVEDOODADS\LAMPPOST\LampPost.m2")
    lord_card, lord_lights = resolved_card(norm_path(r"world\AZEROTH\LORDRN\PASSIVEDOODADS\LAMPPOST\LampPost.m2"), lord, fetch)
    if lord_card is not None or len(lord_lights) != 1:
        raise SystemExit("lordaeron lamp %s lights %s" % (lord_card, len(lord_lights)))
    pit = fetch(r"World\GENERIC\ORC\PASSIVE DOODADS\FIREPITS\LargeFirePit01.m2")
    pit_card, pit_lights = resolved_card(norm_path(r"World\GENERIC\ORC\PASSIVE DOODADS\FIREPITS\LargeFirePit01.m2"), pit, fetch)
    if pit_card is not None or len(pit_lights) != 3:
        raise SystemExit("large fire pit %s lights %s" % (pit_card, len(pit_lights)))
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


def retarget_cards(cache_path, source_path, dest_path):
    with open(cache_path, "rb") as handle:
        cache = pickle.load(handle)
    cards = cache["cards"]
    directories = cache["directories"]
    reason = turned_cards_sane(cards, directories)
    if reason:
        print("card spin failed: %s" % reason)
        return 2
    original = open(source_path, "rb").read()
    if len(original) < 16:
        print("short maplights")
        return 2
    magic, version, count, boxes = struct.unpack_from("<4sIII", original, 0)
    body = 16 + count * 48
    if magic != b"VML1" or version != 2 or body + boxes * 32 != len(original):
        print("source is not a version 2 maplights.bin")
        return 2
    records = [struct.unpack_from("<i3f3f3ffI", original, 16 + index * 48) for index in range(count)]
    cells = {}
    for index, rec in enumerate(records):
        key = (rec[0], int(math.floor(rec[1] / 4.0)), int(math.floor(rec[2] / 4.0)))
        cells.setdefault(key, []).append(index)
    claims = {}
    per_map = {}
    max_shift = 0.0
    for placement in cards:
        if not zone_card(placement, directories):
            continue
        plain = place(placement, model_axes)
        turned = place(placement, client_card_matrix)
        shift = math.dist(plain[:3], turned[:3])
        max_shift = max(max_shift, shift)
        if shift > 3.0 or abs(turned[2] - plain[2]) > 0.75:
            print("shift %.2f height %.2f rejected" % (shift, turned[2] - plain[2]))
            return 2
        for map_id in directories.get(placement[0], []):
            if map_id not in (0, 4418):
                continue
            found = None
            base = (int(math.floor(plain[0] / 4.0)), int(math.floor(plain[1] / 4.0)))
            for step_x in (-1, 0, 1):
                for step_y in (-1, 0, 1):
                    for index in cells.get((map_id, base[0] + step_x, base[1] + step_y), ()):
                        dist = math.dist(plain[:3], records[index][1:4])
                        if found is None or dist < found[0]:
                            found = (dist, index)
            nearest = -1.0 if found is None else found[0]
            if found is None or found[0] > 0.05:
                print("unmatched map %d %s nearest %.3f" % (map_id, placement[2], nearest))
                return 2
            rec = records[found[1]]
            colour = max(abs(rec[4] - plain[3]), abs(rec[5] - plain[4]), abs(rec[6] - plain[5]))
            if colour > 0.02 or abs(rec[10] - plain[6]) > 0.05:
                print("record %d does not match the card" % found[1])
                return 2
            if found[1] in claims:
                if math.dist(claims[found[1]][:3], turned[:3]) > 0.01:
                    print("two cards claim record %d" % found[1])
                    return 2
                continue
            claims[found[1]] = turned
            per_map[map_id] = per_map.get(map_id, 0) + 1
    if per_map.get(0, 0) < 110 or per_map.get(4418, 0) < 110:
        print("moved %s" % ", ".join("%d=%d" % item for item in sorted(per_map.items())))
        return 2
    blob = bytearray(original)
    for index, turned in claims.items():
        struct.pack_into("<3f", blob, 16 + index * 48 + 4, turned[0], turned[1], turned[2])
    for index in range(count):
        start = 16 + index * 48
        if index in claims:
            head = blob[start:start + 4] != original[start:start + 4]
            tail = blob[start + 16:start + 48] != original[start + 16:start + 48]
            if head or tail:
                print("record %d changed past its position" % index)
                return 2
        elif blob[start:start + 48] != original[start:start + 48]:
            print("untargeted record %d changed" % index)
            return 2
    if blob[:16] != original[:16] or blob[body:] != original[body:]:
        print("header or rooms changed")
        return 2
    temporary = dest_path + ".tmp"
    with open(temporary, "wb") as handle:
        handle.write(blob)
    os.replace(temporary, dest_path)
    print("zone cards moved: %s" % ", ".join("%d=%d" % item for item in sorted(per_map.items())))
    print("max shift %.3f yards" % max_shift)
    print("wrote %s" % dest_path)
    return 0


MEMBER_TOKENS = ("GLOW", "FLAME", "LANTERN")
CLUSTER_YARDS = 3.0
PASS_YARDS = 0.1
FAIL_YARDS = 2.0
COLD_ROW_YARDS = 5.0
FOG_CHORD = 20.0
LINK_CAP = 48
PARTICLE_STRIDE = 476
BRILL_SQUARE = (2247.0, 289.0)
BRILL_SQUARE_YARDS = 50.0
SEWER_BOWL = (1584.63, 271.27, -27.53)
UNDERCITY_WMO = r"WORLD\WMO\LORDERON\UNDERCITY\UNDERCITY.WMO"
WALK_NAMES = ("LAMP", "TORCH", "LANTERN", "BRAZIER", "CANDLE", "BONFIRE", "FIRE", "CHANDELIER", "WAGON")
COLD_BASES = (
    "LORDAERONBRAZIER01.M2",
    "WESTERNPLAGUELANDSLAMPOSTBROKEN01.M2",
    "WESTERNPLAGUELANDSLAMPOSTBROKEN02.M2",
    "WESTERNPLAGUELANDSLAMPOSTSTRAIGHTOFF.M2",
    "CANDLEOFF01.M2",
    "ORCBONFIREOFF.M2",
)
MUST_INVENT = ("GENERALTORCH01.M2", "TIRISFALLSTREETLAMP01.M2", "WESTERNPLAGUELANDSLAMPOSTSTRAIGHT.M2")
TILE = MAP_HALF / 32.0
REPLACE_YARDS = 15.0
DEDUP_EXISTING = 2.0
DEDUP_NEW = 0.4
TIE_YARDS = 0.05
TORCH_BIT = 2
INTERIOR_BIT = 1
EXPECT_ROOTS = {
    "Tirisfal Glades": 85,
    "Undercity": 1497,
    "Deathknell": 10140,
    "Duskwood": 10,
    "Elwynn Forest": 12,
    "Silverpine Forest": 130,
    "Teldrassil": 141,
    "Darkshore": 148,
    "Shadowglen": 10143,
}
ZONE_BOUNDS = (
    ("AZEROTH", 824.0, 3837.0, -1485.0, 3033.0),
    ("AZEROTH", 1237.0, 1877.0, -86.0, 873.0),
    ("AZEROTH", 1543.8, 2270.8, 1058.3, 2147.9),
    ("AZEROTH", -11516.0, -9716.0, -1866.0, 833.0),
    ("AZEROTH", -10254.0, -7939.0, -1935.0, 1535.0),
    ("AZEROTH", -1133.0, 1666.0, -750.0, 3450.0),
    ("KALIMDOR", 8437.0, 11831.0, -1277.0, 3814.0),
    ("KALIMDOR", 10066.7, 11033.3, 41.7, 1491.7),
    ("KALIMDOR", 3966.0, 8333.0, -3608.0, 2941.0),
)


def member_texture(name):
    base = basename(name)
    if not base:
        return False
    stem = base.rsplit(".", 1)[0]
    return any(token in stem for token in MEMBER_TOKENS)


def mean_point(points):
    used = float(len(points))
    return tuple(sum(point[axis] for point in points) / used for axis in range(3))


def lowest_cluster(points):
    if not points:
        return None
    low = min(point[2] for point in points)
    near = [point for point in points if point[2] <= low + CLUSTER_YARDS]
    return mean_point(near)


def chain_anchor_ok(points):
    anchor = lowest_cluster(points)
    if anchor is None:
        return False
    if len(points) < 2:
        return True
    low = min(point[2] for point in points)
    high = max(point[2] for point in points)
    if high - low <= CLUSTER_YARDS:
        return True
    return abs(anchor[2] - low) <= CLUSTER_YARDS and abs(anchor[2] - high) > abs(anchor[2] - low)


def batch_members(model_path, blob, fetch):
    skin = skin_bytes(model_path, fetch)
    if skin is None or blob is None:
        return []
    names = texture_names(blob)
    lookup = texture_lookup(blob)
    count, offset = array_at(skin, 36)
    if not (0 < count <= 512 and offset > 0 and offset + count * 0x18 <= len(skin)):
        return []
    found = []
    for index in range(count):
        batch = struct.unpack_from("<BBHHHHHHHH", skin, offset + index * 0x18)
        submesh = batch[3]
        color_index = batch[5]
        slots = batch[8]
        combo = batch[9]
        textures = []
        for slot in range(slots):
            look = combo + slot
            if look >= len(lookup):
                continue
            tex_index = lookup[look]
            if tex_index < len(names) and names[tex_index]:
                textures.append(names[tex_index])
        members = [name for name in textures if member_texture(name)]
        if not members:
            continue
        center = submesh_center(blob, skin, submesh)
        if center is None or not finite3(center):
            continue
        found.append((center, color_index, members))
    return found


def particle_members(blob):
    if blob is None or len(blob) < 0x130 or blob[:4] != b"MD20":
        return []
    version = struct.unpack_from("<I", blob, 4)[0]
    count, offset = struct.unpack_from("<II", blob, 0x128)
    if not (0 < count <= 32 and 0 < offset and offset + PARTICLE_STRIDE * count <= len(blob)):
        return []
    names = texture_names(blob)
    found = []
    for index in range(count):
        at = offset + index * PARTICLE_STRIDE
        packed = struct.unpack_from("<H", blob, at + 0x16)[0]
        tex_index = packed & 31
        name = names[tex_index] if tex_index < len(names) else ""
        if not member_texture(name):
            continue
        rates = [value for value in read_values(blob, version, at + 0xB0, "f") if math.isfinite(value)]
        if not rates or max(rates) <= 0.0:
            continue
        pos = struct.unpack_from("<3f", blob, at + 8)
        if not finite3(pos):
            continue
        found.append((pos, name))
    return found


def track_color(tracks, color_index):
    if color_index == 65535 or color_index < 0 or color_index >= len(tracks):
        return None
    rgb, alpha = tracks[color_index]
    if rgb is None or near_white(rgb) or not math.isfinite(alpha) or alpha <= 0.0 or not finite3(rgb):
        return None
    if max(rgb) <= 0.0:
        return None
    return rgb


def measured_color(fetch, name):
    sample = decode_blp_average(fetch(name))
    if sample is None or not finite3(sample) or max(sample) <= 0.0:
        return None
    return sample


def classify_fixture(model_path, blob, fetch):
    if not isinstance(blob, (bytes, bytearray)) or len(blob) < 0x130 or blob[:4] != b"MD20":
        return {"kind": "missing"}
    lights = parse_model_lights(blob)
    if lights:
        return {"kind": "authored", "lights": lights}
    version = struct.unpack_from("<I", blob, 4)[0]
    batches = batch_members(model_path, blob, fetch)
    if batches:
        low = min(item[0][2] for item in batches)
        cluster = [item for item in batches if item[0][2] <= low + CLUSTER_YARDS]
        center = mean_point([item[0] for item in cluster])
        tracks = color_tracks(blob, version)
        color = None
        for _center, color_index, _names in cluster:
            color = track_color(tracks, color_index)
            if color is not None:
                break
        if color is None:
            for _center, _color_index, names in cluster:
                for name in names:
                    color = measured_color(fetch, name)
                    if color is not None:
                        break
                if color is not None:
                    break
        if color is None or not chain_anchor_ok([item[0] for item in batches]):
            return {"kind": "skip", "reason": "no decode"}
        return {
            "kind": "invented",
            "center": center,
            "color": color,
            "where": "batch",
            "points": [item[0] for item in batches],
        }
    particles = particle_members(blob)
    if not particles:
        return {"kind": "skip", "reason": "no member"}
    low = min(item[0][2] for item in particles)
    cluster = [item for item in particles if item[0][2] <= low + CLUSTER_YARDS]
    center = mean_point([item[0] for item in cluster])
    color = None
    for _pos, name in cluster:
        color = measured_color(fetch, name)
        if color is not None:
            break
    if color is None or not chain_anchor_ok([item[0] for item in particles]):
        return {"kind": "skip", "reason": "no decode"}
    return {
        "kind": "invented",
        "center": center,
        "color": color,
        "where": "particle",
        "points": [item[0] for item in particles],
    }


def qnorm(quat):
    length = math.sqrt(sum(part * part for part in quat))
    if length < 0.1 or not math.isfinite(length):
        return (0.0, 0.0, 0.0, 1.0)
    return tuple(part / length for part in quat)


def qrotate(quat, vector):
    x_part, y_part, z_part, w_part = quat
    tx = 2.0 * (y_part * vector[2] - z_part * vector[1])
    ty = 2.0 * (z_part * vector[0] - x_part * vector[2])
    tz = 2.0 * (x_part * vector[1] - y_part * vector[0])
    return (
        vector[0] + w_part * tx + (y_part * tz - z_part * ty),
        vector[1] + w_part * ty + (z_part * tx - x_part * tz),
        vector[2] + w_part * tz + (x_part * ty - y_part * tx),
    )


def wmo_client_matrix(rx_deg, ry_deg, rz_deg):
    file_rot = mul3(
        ry(math.radians(ry_deg - 270.0)),
        mul3(rz(math.radians(-rx_deg)), rx(math.radians(rz_deg - 90.0))),
    )
    axis = mul3(rx(math.radians(90.0)), ry(math.radians(90.0)))
    return mul3(axis, file_rot)


def outdoor_world(px, py, pz, rxd, ryd, rzd, scale, center, authored):
    origin = (MAP_HALF - pz, MAP_HALF - px, py)
    matrix = model_axes(rxd, ryd, rzd) if authored else client_card_matrix(rxd, ryd, rzd)
    spun = apply3(matrix, (center[0] * scale, center[1] * scale, center[2] * scale))
    return tuple(origin[axis] + spun[axis] for axis in range(3))


def wmo_world(origin, matrix, wscale, pos, quat, dscale, center):
    used = dscale if dscale and dscale > 0.0 else 1.0
    offset = qrotate(qnorm(quat), tuple(part * used for part in center))
    local = tuple((pos[axis] + offset[axis]) * wscale for axis in range(3))
    spun = apply3(matrix, local)
    return tuple(origin[axis] + spun[axis] for axis in range(3))


def parse_modf_rows(blob):
    found = chunk_map(blob)
    names_blob = found.get(b"MWMO", b"")
    offsets = found.get(b"MWID", b"")
    modf = found.get(b"MODF", b"")
    if not modf or len(modf) % 64 or len(offsets) % 4:
        return []
    names = []
    for index in range(len(offsets) // 4):
        names.append(norm_path(cstring(names_blob, struct.unpack_from("<I", offsets, index * 4)[0])))
    rows = []
    for index in range(len(modf) // 64):
        base = index * 64
        name_id, _uid, px, py, pz, rx, ry, rz = struct.unpack_from("<II6f", modf, base)
        _flags, doodad_set, _name_set, scale = struct.unpack_from("<4H", modf, base + 56)
        if name_id >= len(names):
            continue
        if not all(math.isfinite(part) for part in (px, py, pz, rx, ry, rz)):
            continue
        rows.append((names[name_id], px, py, pz, rx, ry, rz, doodad_set, scale))
    return rows


def parse_wmo_doodads(blob):
    found = chunk_map(blob)
    modn = found.get(b"MODN", b"")
    modd = found.get(b"MODD", b"")
    mods = found.get(b"MODS", b"")
    sets = []
    if mods and len(mods) % 32 == 0:
        for index in range(len(mods) // 32):
            start, count, _unused = struct.unpack_from("<III", mods, index * 32 + 20)
            sets.append((start, count))
    doodads = []
    if modd and len(modd) % 40 == 0:
        for index in range(len(modd) // 40):
            base = index * 40
            raw = struct.unpack_from("<I", modd, base)[0] & 0x00FFFFFF
            pos = struct.unpack_from("<3f", modd, base + 4)
            quat = struct.unpack_from("<4f", modd, base + 16)
            scale = struct.unpack_from("<f", modd, base + 32)[0]
            name = norm_path(cstring(modn, raw)) if raw < len(modn) else ""
            if name.endswith(".MDX"):
                name = name[:-4] + ".M2"
            if not finite3(pos) or not all(math.isfinite(part) for part in quat):
                continue
            doodads.append((name, pos, quat, scale))
    return sets, doodads


def active_wmo_doodads(sets, doodads, which):
    if not sets:
        return doodads
    if which < 0 or which >= len(sets):
        which = 0
    start, count = sets[which]
    if start < 0 or count < 0 or start + count > len(doodads):
        return doodads
    return doodads[start:start + count]


def load_light_rows(path):
    with open(path, "rb") as handle:
        blob = handle.read()
    if len(blob) < 12:
        raise SystemExit("map lights file is short")
    magic, version, count = struct.unpack_from("<4sII", blob, 0)
    if magic != b"VML1" or version not in (1, 2):
        raise SystemExit("map lights file is not VML1 version 1 or 2")
    offset = 12
    stride = 44
    if version == 2:
        if len(blob) < 16:
            raise SystemExit("map lights file is short")
        offset = 16
        stride = 48
    rows = []
    for index in range(count):
        at = offset + index * stride
        if at + stride > len(blob):
            raise SystemExit("map lights file ended inside a record")
        map_id, x_pos, y_pos, z_pos, red, green, blue, a0, a1, a2, radius = struct.unpack_from("<i10f", blob, at)
        flags = struct.unpack_from("<I", blob, at + 44)[0] if version == 2 else 0
        rows.append({
            "map": map_id,
            "pos": (x_pos, y_pos, z_pos),
            "color": (red, green, blue),
            "atten": (a0, a1, a2),
            "radius": radius,
            "flags": flags,
        })
    return rows


def nearest_row(rows, point, map_id):
    best = None
    best_distance = None
    for row in rows:
        if row["map"] != map_id:
            continue
        delta = tuple(row["pos"][axis] - point[axis] for axis in range(3))
        distance = math.sqrt(delta[0] ** 2 + delta[1] ** 2 + delta[2] ** 2)
        if best_distance is None or distance < best_distance:
            best = row
            best_distance = distance
    return best, best_distance


def distance_band(distance):
    if distance <= PASS_YARDS:
        return "pass"
    if distance >= FAIL_YARDS:
        return "fail"
    return "middle"


def wanted_name(name):
    base = basename(name)
    return any(token in base for token in WALK_NAMES)


def grid_radius(row):
    if row is None:
        return None
    return min(row["radius"], RADIUS_CAP)


def dist3(left, right):
    delta = tuple(left[axis] - right[axis] for axis in range(3))
    return math.sqrt(delta[0] ** 2 + delta[1] ** 2 + delta[2] ** 2)


def tile_of_world(wx, wy):
    tx = int(math.floor((MAP_HALF - wy) / TILE))
    ty = int(math.floor((MAP_HALF - wx) / TILE))
    return tx, ty


def span_tiles(low, high):
    start = int(math.floor((MAP_HALF - max(low, high)) / TILE)) - 1
    stop = int(math.floor((MAP_HALF - min(low, high)) / TILE)) + 1
    return max(0, start), min(63, stop)


def zone_tile_keys():
    keys = []
    seen = set()

    def add(folder, tx, ty):
        if not 0 <= tx <= 63 or not 0 <= ty <= 63:
            return
        key = "WORLD\\MAPS\\%s\\%s_%d_%d.ADT" % (folder, folder, tx, ty)
        if key in seen:
            return
        seen.add(key)
        keys.append(key)

    for folder, x0, x1, y0, y1 in ZONE_BOUNDS:
        tx0, tx1 = span_tiles(y0, y1)
        ty0, ty1 = span_tiles(x0, x1)
        for tx in range(tx0, tx1 + 1):
            for ty in range(ty0, ty1 + 1):
                add(folder, tx, ty)
    for tx in range(30, 33):
        for ty in range(26, 30):
            add("AZEROTH", tx, ty)
    for tx in range(30, 36):
        for ty in range(50, 54):
            add("AZEROTH", tx, ty)
    for key in sorted(GOLDSHIRE_TILES):
        if key not in seen:
            seen.add(key)
            keys.append(key)
    return keys


def folder_of_tile(key):
    parts = norm_path(key).split("\\")
    if len(parts) < 4:
        return ""
    return parts[2]


def mcnk_grid(blob):
    grid = {}
    offset = 0
    while offset + 8 <= len(blob):
        magic = blob[offset:offset + 4][::-1]
        size = struct.unpack_from("<I", blob, offset + 4)[0]
        start = offset + 8
        if size > len(blob) - start:
            break
        if magic == b"MCNK" and size >= 0x38:
            ix, iy = struct.unpack_from("<II", blob, start + 4)
            area = struct.unpack_from("<I", blob, start + 0x34)[0]
            if 0 <= ix <= 15 and 0 <= iy <= 15:
                grid[(ix, iy)] = area
        offset = start + size
    return grid


def chunk_area(wx, wy, grid):
    if not grid:
        return None
    _tx, ty = tile_of_world(wx, wy)
    tx, _ty = tile_of_world(wx, wy)
    local_x = (MAP_HALF - wx) / TILE - ty
    local_y = (MAP_HALF - wy) / TILE - tx
    fx = int(min(15, max(0, math.floor(local_x * 16.0))))
    fy = int(min(15, max(0, math.floor(local_y * 16.0))))
    return grid.get((fy, fx))


def root_id_of(area_id, parent):
    seen = set()
    while area_id and area_id not in seen:
        seen.add(area_id)
        nxt = parent.get(area_id, 0)
        if not nxt or nxt == area_id:
            return area_id
        area_id = nxt
    return area_id


def has_root(area_id, roots, parent):
    seen = set()
    while area_id and area_id not in seen:
        if area_id in roots:
            return True
        seen.add(area_id)
        nxt = parent.get(area_id, 0)
        if not nxt or nxt == area_id:
            return False
        area_id = nxt
    return False


def load_area_roots(blob):
    if not isinstance(blob, (bytes, bytearray)) or len(blob) < 20 or blob[:4] != b"WDBC":
        raise SystemExit("AreaTable.dbc is not WDBC")
    count, fields, rec_size, str_size = struct.unpack_from("<IIII", blob, 4)
    body = 20 + count * rec_size
    if fields < 12 or body + str_size > len(blob):
        raise SystemExit("AreaTable.dbc is short")
    strings = blob[body:body + str_size]
    recs = [struct.unpack_from("<%dI" % fields, blob, 20 + index * rec_size) for index in range(count)]
    name_field = None
    best = -1
    for field in range(fields):
        hits = 0
        for rec in recs:
            text = cstring(strings, rec[field])
            if text in ("Tirisfal", "Tirisfal Glades", "Undercity", "Brill", "Goldshire"):
                hits += 1
        if hits > best:
            best = hits
            name_field = field
    if best < 3 or name_field is None:
        raise SystemExit("area names not found")
    names = {}
    parent = {}
    for rec in recs:
        names[rec[0]] = cstring(strings, rec[name_field])
        parent[rec[0]] = rec[2]
    gold = next(rec for rec in recs if cstring(strings, rec[name_field]) == "Goldshire")
    if gold[2] != 12:
        raise SystemExit("parent field drifted, Goldshire parent %s" % gold[2])
    roots = {}
    for area_id, name in names.items():
        owner = parent.get(area_id, 0)
        if owner not in (0, area_id):
            continue
        if name in EXPECT_ROOTS:
            roots[name] = area_id
    for name, area_id in EXPECT_ROOTS.items():
        if roots.get(name) != area_id:
            raise SystemExit("area root drifted for %s" % name)
    return names, parent, set(roots.values()), roots


def load_directories(blob):
    parsed = parse_map_dbc(blob) if blob else None
    if parsed is None or parsed["count"] != 377 or parsed["fields"] != 66 or parsed["record_size"] != 264:
        raise SystemExit("Map.dbc winner is not the 377-row file")
    directories = {}
    for map_id, directory in parsed["rows"]:
        directories.setdefault(directory.upper(), []).append(map_id)
    for folder in ("AZEROTH", "KALIMDOR"):
        directories[folder] = tuple(sorted(directories.get(folder, ())))
    if directories["AZEROTH"][:2] != (0, 4418) or directories["KALIMDOR"][:1] != (1,):
        raise SystemExit("map directories drifted: %s" % (directories["AZEROTH"], directories["KALIMDOR"]))
    return directories


def authored_reach(color, end_scale, scale):
    reach = end_scale * scale
    cutoff = runtime_cutoff(color)
    radius = min(reach, cutoff, RADIUS_CAP)
    if not math.isfinite(radius) or radius <= 0.0 or not finite3(color):
        return None
    return radius


def fixture_points(info, world_of):
    if info["kind"] == "authored":
        points = []
        for light in info["lights"]:
            world = world_of(light[0])
            radius = None
            if finite3(world):
                points.append((world, light[1], light[2]))
        return points
    if info["kind"] == "invented":
        world = world_of(info["center"])
        if not finite3(world) or not finite3(info["color"]):
            return []
        return [(world, info["color"], None)]
    return []


def gather_zone_fixtures(fetch, directories, names, parent, roots):
    tiles = zone_tile_keys()
    cache = {}
    wmo_cache = {}
    grids = {}
    fixtures = []
    seen_bases = {}

    def kind_of(path):
        key = norm_path(path)
        if key not in cache:
            cache[key] = classify_fixture(key, fetch(key), fetch)
        return cache[key]

    def remember(base, info):
        if base not in seen_bases:
            seen_bases[base] = info["kind"]

    for number, key in enumerate(tiles):
        blob = fetch(key)
        print("adt %d/%d %s" % (number + 1, len(tiles), basename(key)), file=sys.stderr)
        if not blob:
            continue
        folder = folder_of_tile(key)
        map_ids = directories.get(folder)
        if not map_ids:
            continue
        grid = mcnk_grid(blob)
        tx, ty = tile_of_world(0.0, 0.0)
        parts = basename(key).split("_")
        if len(parts) >= 3:
            tx = int(parts[-2])
            ty = int(os.path.splitext(parts[-1])[0])
        grids[(folder, tx, ty)] = grid
        for model, px, py, pz, rxd, ryd, rzd, scale in parse_adt(blob):
            if not wanted_name(model):
                continue
            origin = (MAP_HALF - pz, MAP_HALF - px, py)
            point_tile = tile_of_world(origin[0], origin[1])
            if point_tile == (tx, ty):
                area_grid = grid
            else:
                area_grid = grids.get((folder, point_tile[0], point_tile[1]))
            if not area_grid:
                continue
            area = chunk_area(origin[0], origin[1], area_grid)
            if not has_root(area, roots, parent):
                continue
            info = kind_of(model)
            base = basename(model)
            remember(base, info)
            if info["kind"] == "missing":
                continue
            zone = names.get(root_id_of(area, parent), "")

            def outdoor(center, px=px, py=py, pz=pz, rxd=rxd, ryd=ryd, rzd=rzd, scale=scale, info=info):
                return outdoor_world(px, py, pz, rxd, ryd, rzd, scale, center, info["kind"] == "authored")

            if info["kind"] in ("authored", "invented"):
                raw = fixture_points(info, outdoor)
                points = []
                for world, color, end_scale in raw:
                    if info["kind"] == "authored":
                        radius = authored_reach(color, end_scale, scale)
                        if radius is None:
                            continue
                    else:
                        radius = RADIUS_CAP
                    points.append({"world": world, "color": color, "radius": radius})
                if not points:
                    continue
            else:
                points = [{"world": origin, "color": None, "radius": None}]
            fixtures.append({
                "base": base,
                "kind": info["kind"],
                "where": info.get("where"),
                "primary": map_ids[0],
                "map_ids": map_ids,
                "zone": zone,
                "wmo": "",
                "points": points,
            })
        for name, px, py, pz, rx, ry, rz, doodad_set, scale in parse_modf_rows(blob):
            if not basename(name).endswith(".WMO"):
                continue
            origin = (MAP_HALF - pz, MAP_HALF - px, py)
            point_tile = tile_of_world(origin[0], origin[1])
            if point_tile == (tx, ty):
                area_grid = grid
            else:
                area_grid = grids.get((folder, point_tile[0], point_tile[1]))
            if not area_grid and basename(name) != "UNDERCITY.WMO":
                continue
            area = chunk_area(origin[0], origin[1], area_grid or grid)
            if not has_root(area, roots, parent) and basename(name) != "UNDERCITY.WMO":
                continue
            city = fetch(name)
            if not city:
                continue
            cached = wmo_cache.get(norm_path(name))
            if cached is None:
                cached = parse_wmo_doodads(city)
                wmo_cache[norm_path(name)] = cached
            sets, doodads = cached
            wscale = scale / 1024.0 if scale else 1.0
            matrix = wmo_client_matrix(rx, ry, rz)
            wmo_base = basename(name)
            for model, pos, quat, dscale in active_wmo_doodads(sets, doodads, doodad_set):
                if not wanted_name(model):
                    continue
                info = kind_of(model)
                base = basename(model)
                remember(base, info)
                if info["kind"] == "missing":
                    continue
                zone = names.get(root_id_of(area, parent), "")
                used = dscale if dscale and dscale > 0.0 else 1.0

                def indoor(center, origin=origin, matrix=matrix, wscale=wscale, pos=pos, quat=quat, dscale=dscale):
                    return wmo_world(origin, matrix, wscale, pos, quat, dscale, center)

                if info["kind"] in ("authored", "invented"):
                    raw = fixture_points(info, indoor)
                    points = []
                    for world, color, end_scale in raw:
                        if info["kind"] == "authored":
                            radius = authored_reach(color, end_scale, wscale * used)
                            if radius is None:
                                continue
                        else:
                            radius = RADIUS_CAP
                        points.append({"world": world, "color": color, "radius": radius})
                    if not points:
                        continue
                else:
                    spot = indoor((0.0, 0.0, 0.0))
                    if not finite3(spot):
                        continue
                    points = [{"world": spot, "color": None, "radius": None}]
                fixtures.append({
                    "base": base,
                    "kind": info["kind"],
                    "where": info.get("where"),
                    "primary": map_ids[0],
                    "map_ids": map_ids,
                    "zone": zone,
                    "wmo": wmo_base,
                    "points": points,
                })
    samples = (
        (2247.0, 289.0, "AZEROTH", 85),
        (-9477.8, 51.9, "AZEROTH", 12),
    )
    for wx, wy, folder, expect in samples:
        tx, ty = tile_of_world(wx, wy)
        area = chunk_area(wx, wy, grids.get((folder, tx, ty)))
        if not has_root(area, {expect}, parent):
            raise SystemExit("chunk area drifted at %.1f %.1f -> %s" % (wx, wy, area))
    return {
        "tiles": len(tiles),
        "fixtures": fixtures,
        "seen_bases": seen_bases,
        "models": len(cache),
        "grids": grids,
        "names": names,
        "parent": parent,
        "roots": roots,
    }


def row_in_roots(row, folder, grids, roots, parent):
    tx, ty = tile_of_world(row["pos"][0], row["pos"][1])
    area = chunk_area(row["pos"][0], row["pos"][1], grids.get((folder, tx, ty)))
    return has_root(area, roots, parent)


def index_row_cells(rows):
    cells = {}
    for index, row in enumerate(rows):
        key = (row["map"], math.floor(row["pos"][0] / 64.0), math.floor(row["pos"][1] / 64.0))
        cells.setdefault(key, []).append(index)
    return cells


def cell_hits(cells, map_id, point, radius):
    span = int(math.ceil(radius / 64.0))
    cx = math.floor(point[0] / 64.0)
    cy = math.floor(point[1] / 64.0)
    found = []
    for ox in range(-span, span + 1):
        for oy in range(-span, span + 1):
            found.extend(cells.get((map_id, cx + ox, cy + oy), ()))
    return found


def nearest_limited(rows, cells, map_id, point, radius):
    best = None
    best_distance = None
    for index in cell_hits(cells, map_id, point, radius):
        row = rows[index]
        if row["map"] != map_id or row.get("drop"):
            continue
        distance = dist3(row["pos"], point)
        if distance > radius:
            continue
        if best_distance is None or distance < best_distance:
            best = index
            best_distance = distance
    return best, best_distance


def bind_replays(rows, replays, grids, directories, roots, parent):
    cells = index_row_cells(rows)
    proposals = []
    for replay_index, replay in enumerate(replays):
        folder = ""
        for name, map_ids in directories.items():
            if replay["map"] in map_ids:
                folder = name
                break
        for row_index in cell_hits(cells, replay["map"], replay["world"], REPLACE_YARDS):
            row = rows[row_index]
            if row["map"] != replay["map"] or row.get("drop"):
                continue
            if not row_in_roots(row, folder, grids, roots, parent):
                continue
            distance = dist3(row["pos"], replay["world"])
            if distance <= REPLACE_YARDS:
                proposals.append((distance, replay_index, row_index))
    proposals.sort()
    best = {}
    second = {}
    for distance, replay_index, row_index in proposals:
        if row_index not in best:
            best[row_index] = (distance, replay_index)
        elif row_index not in second:
            second[row_index] = (distance, replay_index)
    tied = set()
    for row_index, (distance, replay_index) in best.items():
        other = second.get(row_index)
        if other is None or other[0] - distance > TIE_YARDS:
            continue
        same_lamp = dist3(replays[replay_index]["world"], replays[other[1]]["world"]) <= 0.5
        if not same_lamp:
            tied.add(row_index)
    assigned_row = {}
    assigned_replay = set()
    for distance, replay_index, row_index in proposals:
        if row_index in tied or row_index in assigned_row or replay_index in assigned_replay:
            continue
        assigned_row[row_index] = replay_index
        assigned_replay.add(replay_index)
    return assigned_row, assigned_replay, tied


def folder_for_map(directories, map_id):
    for name, map_ids in directories.items():
        if map_id in map_ids:
            return name
    return ""


def cold_claims(rows, colds, replays, assigned_row, grids, directories, roots, parent):
    claimed = {}
    cells = index_row_cells(rows)
    replay_by_map = {}
    for replay in replays:
        replay_by_map.setdefault(replay["map"], []).append(replay["world"])
    for cold in colds:
        folder = folder_for_map(directories, cold["map"])
        best = None
        best_distance = None
        for index in cell_hits(cells, cold["map"], cold["world"], COLD_ROW_YARDS):
            row = rows[index]
            if row["map"] != cold["map"] or row.get("drop"):
                continue
            if not row_in_roots(row, folder, grids, roots, parent):
                continue
            distance = dist3(row["pos"], cold["world"])
            if distance > COLD_ROW_YARDS:
                continue
            if best_distance is None or distance < best_distance:
                best = index
                best_distance = distance
        if best is None or best_distance is None:
            continue
        row = rows[best]
        nearest_replay = None
        for world in replay_by_map.get(cold["map"], ()):
            distance = dist3(row["pos"], world)
            if nearest_replay is None or distance < nearest_replay:
                nearest_replay = distance
        if nearest_replay is not None and best_distance >= nearest_replay:
            continue
        previous = claimed.get(best)
        if previous is None or best_distance < previous:
            claimed[best] = best_distance
    drops = set(claimed)
    released = set()
    for row_index in drops:
        replay_index = assigned_row.get(row_index)
        if replay_index is None:
            continue
        if claimed[row_index] < dist3(rows[row_index]["pos"], replays[replay_index]["world"]):
            released.add(replay_index)
    return drops, released


def apply_zone_rebake(rows, bundle, directories):
    grids = bundle["grids"]
    roots = bundle["roots"]
    parent = bundle["parent"]
    replays = []
    colds = []
    for fixture in bundle["fixtures"]:
        for point in fixture["points"]:
            for map_id in fixture["map_ids"]:
                if fixture["kind"] in ("authored", "invented") and point["radius"] and point["color"]:
                    replays.append({
                        "map": map_id,
                        "world": point["world"],
                        "color": point["color"],
                        "radius": point["radius"],
                        "invented": fixture["kind"] == "invented",
                        "base": fixture["base"],
                    })
                elif fixture["kind"] == "skip":
                    colds.append({"map": map_id, "world": point["world"], "base": fixture["base"]})
    assigned_row, assigned_replay, tied = bind_replays(rows, replays, grids, directories, roots, parent)
    drops, released = cold_claims(rows, colds, replays, assigned_row, grids, directories, roots, parent)
    for row_index in drops:
        replay_index = assigned_row.get(row_index)
        if replay_index is not None and replay_index in released:
            assigned_replay.discard(replay_index)
            del assigned_row[row_index]
        elif replay_index is not None:
            continue
        rows[row_index]["drop"] = True
    moved = 0
    for row_index, replay_index in assigned_row.items():
        if rows[row_index].get("drop"):
            continue
        replay = replays[replay_index]
        row = rows[row_index]
        row["pos"] = replay["world"]
        row["color"] = replay["color"]
        row["atten"] = ATTEN
        interior = row["flags"] & INTERIOR_BIT
        if replay["invented"]:
            row["radius"] = RADIUS_CAP
            row["flags"] = interior | TORCH_BIT
        else:
            row["radius"] = min(row["radius"], RADIUS_CAP)
            row["flags"] = interior
        moved += 1
    cells = index_row_cells(rows)
    added = 0
    fresh = []
    for replay_index, replay in enumerate(replays):
        if replay_index in assigned_replay and replay_index not in released:
            continue
        _index, distance = nearest_limited(rows, cells, replay["map"], replay["world"], DEDUP_EXISTING)
        if distance is not None and distance <= DEDUP_EXISTING:
            continue
        if any(dist3(replay["world"], other["pos"]) <= DEDUP_NEW for other in fresh if other["map"] == replay["map"]):
            continue
        interior = 0
        flags = TORCH_BIT if replay["invented"] else 0
        row = {
            "map": replay["map"],
            "pos": replay["world"],
            "color": replay["color"],
            "atten": ATTEN,
            "radius": replay["radius"] if replay["invented"] else min(replay["radius"], RADIUS_CAP),
            "flags": flags | interior,
            "drop": False,
        }
        rows.append(row)
        fresh.append(row)
        added += 1
    kept = [row for row in rows if not row.get("drop")]
    return kept, {
        "replays": len(replays),
        "moved": moved,
        "added": added,
        "dropped": sum(1 for row in rows if row.get("drop")),
        "tied": len(tied),
        "colds": len(colds),
    }


def room_tail(path, count):
    with open(path, "rb") as handle:
        blob = handle.read()
    if len(blob) < 16:
        raise SystemExit("map lights file is short")
    magic, version, file_count, box_count = struct.unpack_from("<4sIII", blob, 0)
    if magic != b"VML1" or version != 2 or file_count != count:
        raise SystemExit("map lights file changed while it was open")
    start = 16 + count * 48
    rooms = blob[start:]
    if len(rooms) != box_count * 32:
        raise SystemExit("room tail does not match the header")
    return rooms


def write_light_file(path, rows, rooms):
    box_count = len(rooms) // 32
    out = bytearray()
    out += struct.pack("<4sIII", b"VML1", 2, len(rows), box_count)
    for row in rows:
        out += struct.pack(
            "<i10fI",
            int(row["map"]),
            float(row["pos"][0]), float(row["pos"][1]), float(row["pos"][2]),
            float(row["color"][0]), float(row["color"][1]), float(row["color"][2]),
            float(row["atten"][0]), float(row["atten"][1]), float(row["atten"][2]),
            float(row["radius"]),
            int(row["flags"]) & 0xFFFFFFFF,
        )
    out += rooms
    temporary = path + ".tmp"
    with open(temporary, "wb") as handle:
        handle.write(out)
        handle.flush()
        os.fsync(handle.fileno())
    os.replace(temporary, path)


def open_archives(data_root):
    archives = []
    for path in archive_order(data_root):
        try:
            archives.append(Archive(path))
        except (OSError, ValueError, struct.error) as exc:
            print("skip %s (%s)" % (path, exc), file=sys.stderr)
    return archives


def load_zone_bundle(data_root):
    archives = open_archives(data_root)
    if not archives:
        raise SystemExit("no archives")
    fetch = cached_fetch(archives)
    try:
        names, parent, roots, _root_names = load_area_roots(fetch(r"DBFilesClient\AreaTable.dbc"))
        directories = load_directories(fetch(r"DBFilesClient\Map.dbc"))
        bundle = gather_zone_fixtures(fetch, directories, names, parent, roots)
    finally:
        for archive in archives:
            archive.close()
    bundle["directories"] = directories
    return bundle


def rebake_map_lights(data_root, bin_path):
    print("gather zones", file=sys.stderr)
    bundle = load_zone_bundle(data_root)
    rows = load_light_rows(bin_path)
    rooms = room_tail(bin_path, len(rows))
    kept, stats = apply_zone_rebake(rows, bundle, bundle["directories"])
    print(
        "rebake replays %d moved %d added %d dropped %d tied %d colds %d records %d"
        % (stats["replays"], stats["moved"], stats["added"], stats["dropped"], stats["tied"], stats["colds"], len(kept))
    )
    temporary = "/tmp/maplights-rebake.bin"
    write_light_file(temporary, kept, rooms)
    print("check %s" % temporary, file=sys.stderr)
    status = check_map_lights(data_root, temporary, bundle)
    if status != 0:
        print("rebake check failed; maplights.bin was not replaced")
        return status
    write_light_file(bin_path, kept, rooms)
    os.chmod(bin_path, 0o644)
    print("wrote %s" % bin_path)
    return 0


def nearest_zone_row(rows, cells, point, map_id, folder, grids, roots, parent):
    best = None
    best_distance = None
    for radius in (1.0, 4.0, 16.0, 64.0, 256.0, 1024.0, 4096.0, 20000.0):
        span = int(radius / 64.0) + 1
        cx = math.floor(point[0] / 64.0)
        cy = math.floor(point[1] / 64.0)
        for ox in range(-span, span + 1):
            for oy in range(-span, span + 1):
                for index in cells.get((map_id, cx + ox, cy + oy), ()):
                    row = rows[index]
                    if row["map"] != map_id:
                        continue
                    if not row_in_roots(row, folder, grids, roots, parent):
                        continue
                    distance = dist3(row["pos"], point)
                    if best_distance is None or distance < best_distance:
                        best = row
                        best_distance = distance
        if best_distance is not None and best_distance <= radius:
            break
    return best, best_distance


def check_map_lights(data_root, bin_path, bundle=None):
    fails = []

    def fail(message):
        fails.append(message)
        print("FAIL %s" % message)

    synthetic = ((0.0, 0.0, 0.0), (0.0, 0.0, 84.0))
    synthetic_anchor = lowest_cluster(synthetic)
    print(
        "chain synthetic anchor z %.2f low 0 high 84"
        % (synthetic_anchor[2] if synthetic_anchor else -1.0)
    )
    if not chain_anchor_ok(synthetic):
        fail("chain tip anchor accepted the high point")
    print("fog chord %s" % ("unset" if FOG_CHORD is None else "%.3f" % FOG_CHORD))
    print("link cap %s" % ("unset" if LINK_CAP is None else str(LINK_CAP)))
    rows = load_light_rows(bin_path)
    torch_bits = sum(1 for row in rows if row["flags"] & 2)
    print("records %d torch bits %d" % (len(rows), torch_bits))
    if bundle is None:
        try:
            bundle = load_zone_bundle(data_root)
        except SystemExit as exc:
            fail(str(exc))
            print("fails %d" % len(fails))
            return 1
    directories = bundle["directories"]
    grids = bundle["grids"]
    roots = bundle["roots"]
    parent = bundle["parent"]
    seen_bases = bundle["seen_bases"]
    brill = []
    wagon = []
    dusk_arm = []
    dusk_turned = []
    cold_hits = {}
    missing_torch = 0
    missed_replay = 0
    invented_grid = None
    authored_grid = None
    zone_counts = {}
    replay_points = {}
    cells = index_row_cells(rows)
    for fixture in bundle["fixtures"]:
        if fixture["kind"] in ("authored", "invented"):
            zone_counts[fixture["zone"]] = zone_counts.get(fixture["zone"], 0) + 1
            for point in fixture["points"]:
                for map_id in fixture["map_ids"]:
                    replay_points.setdefault(map_id, []).append(point["world"])
    print("walked adt placements %d unique models %d" % (len(bundle["fixtures"]), bundle["models"]))
    for zone_name in (
        "Tirisfal Glades", "Undercity", "Deathknell", "Duskwood", "Elwynn Forest",
        "Silverpine Forest", "Teldrassil", "Shadowglen", "Darkshore",
    ):
        print("zone %s fixtures %d" % (zone_name, zone_counts.get(zone_name, 0)))
    if zone_counts.get("Teldrassil", 0) <= 0:
        fail("teldrassil fixtures were not in the walk")
    if zone_counts.get("Darkshore", 0) <= 0:
        fail("darkshore fixtures were not in the walk")
    for fixture in bundle["fixtures"]:
        base = fixture["base"]
        kind = fixture["kind"]
        folder = folder_for_map(directories, fixture["primary"])
        if kind == "skip":
            if base not in COLD_BASES:
                continue
            for point in fixture["points"]:
                for map_id in fixture["map_ids"]:
                    row, distance = nearest_zone_row(
                        rows, cells, point["world"], map_id, folder_for_map(directories, map_id),
                        grids, roots, parent,
                    )
                    if row is None or distance is None or distance > COLD_ROW_YARDS:
                        continue
                    nearest_replay = None
                    for world in replay_points.get(map_id, ()):
                        gap = dist3(row["pos"], world)
                        if nearest_replay is None or gap < nearest_replay:
                            nearest_replay = gap
                    if nearest_replay is None or distance < nearest_replay:
                        cold_hits.setdefault(base, []).append(distance)
            continue
        if kind not in ("authored", "invented"):
            continue
        for point in fixture["points"]:
            world = point["world"]
            primary_band = None
            primary_distance = None
            primary_radius = -1.0
            for map_id in fixture["map_ids"]:
                row, distance = nearest_zone_row(
                    rows, cells, world, map_id, folder_for_map(directories, map_id), grids, roots, parent
                )
                band = "fail" if distance is None else distance_band(distance)
                if distance is None or distance > DEDUP_NEW:
                    missed_replay += 1
                if kind == "invented" and distance is not None and distance <= PASS_YARDS and (row["flags"] & 2) == 0:
                    missing_torch += 1
                if map_id != fixture["primary"]:
                    continue
                primary_band = band
                primary_distance = distance if distance is not None else -1.0
                primary_radius = row["radius"] if row is not None else -1.0
                if kind == "invented" and invented_grid is None and row is not None:
                    invented_grid = grid_radius(row)
                if kind == "authored" and authored_grid is None and row is not None:
                    authored_grid = grid_radius(row)
            if primary_band is None:
                continue
            flat = math.sqrt((world[0] - BRILL_SQUARE[0]) ** 2 + (world[1] - BRILL_SQUARE[1]) ** 2)
            if base == "TIRISFALLSTREETLAMP01.M2" and flat <= BRILL_SQUARE_YARDS:
                brill.append((primary_distance, primary_band, world, primary_radius))
            if base == "STORMWINDGYPSYWAGON01.M2" and fixture["primary"] == 0:
                wagon.append((primary_distance, primary_band, kind, world))
            if base == "DUSKWOODLAMPPOST.M2" and fixture["primary"] == 0:
                bucket = dusk_arm if world[0] < -10254.0 else dusk_turned
                bucket.append((primary_distance, primary_band, world))
    if not brill:
        fail("brill street lamps were not in the walk")
    else:
        moved = [item for item in brill if item[1] != "pass"]
        print("brill street lamps %d pass %d" % (len(brill), len(brill) - len(moved)))
        for distance, band, world, radius in brill:
            print(
                "brill %.2f %.2f %.2f distance %.3f %s radius %.2f"
                % (world[0], world[1], world[2], distance, band, radius)
            )
        if moved:
            fail("brill glass point would move")
    if not wagon:
        fail("goldshire wagon was not in the walk")
    else:
        for distance, band, kind, world in wagon:
            print(
                "wagon %.2f %.2f %.2f distance %.3f %s %s"
                % (world[0], world[1], world[2], distance, band, kind)
            )
            if band != "pass" or kind != "authored":
                fail("wagon point would move")
    if not dusk_arm:
        fail("duskwood arms were not in the walk")
    else:
        bad = [item for item in dusk_arm if item[1] == "fail"]
        print(
            "duskwood arms %d at or beyond %.1f yd, checked %d, turned-box %d"
            % (len(bad), FAIL_YARDS, len(dusk_arm), len(dusk_turned))
        )
        worst = max(dusk_arm, key=lambda item: item[0])
        print("duskwood arm farthest %.3f %s" % (worst[0], worst[1]))
        if bad:
            fail("unrotated duskwood arm still stored")
    if missing_torch:
        fail("invented rows without torch bit %d" % missing_torch)
    if missed_replay:
        fail("replay misses its row %d" % missed_replay)
    print(
        "grid radius invented %s authored %s fog chord %s"
        % (
            "none" if invented_grid is None else "%.2f" % invented_grid,
            "none" if authored_grid is None else "%.2f" % authored_grid,
            "unset" if FOG_CHORD is None else "%.2f" % FOG_CHORD,
        )
    )
    if FOG_CHORD is not None and invented_grid is not None and abs(FOG_CHORD - invented_grid) < 1.0e-3:
        fail("invented fog chord equals the grid radius")
    best = None
    for fixture in bundle["fixtures"]:
        if fixture["wmo"] != "UNDERCITY.WMO" or fixture["kind"] != "invented":
            continue
        for point in fixture["points"]:
            world = point["world"]
            distance = dist3(world, SEWER_BOWL)
            if best is None or distance < best[0]:
                best = (distance, fixture["base"], world, fixture["where"])
    if best is None:
        fail("sewer bowl had no invented replay")
    else:
        band = distance_band(best[0])
        print(
            "sewer %s %s distance %.3f %s at %.2f %.2f %.2f"
            % (best[1], best[3], best[0], band, best[2][0], best[2][1], best[2][2])
        )
        if band != "pass":
            fail("sewer bowl replay misses the stored point")
    for base in COLD_BASES:
        kind = seen_bases.get(base)
        if kind is None:
            print("cold %s not in the walked tiles" % base)
            continue
        if kind == "invented":
            fail("%s classified as invented" % base)
        hits = cold_hits.get(base) or []
        if hits:
            fail("%s has %d file rows within %.1f yd, nearest %.2f" % (base, len(hits), COLD_ROW_YARDS, min(hits)))
        else:
            print("cold %s kind %s no file row within %.1f yd" % (base, kind, COLD_ROW_YARDS))
    for base in MUST_INVENT:
        kind = seen_bases.get(base)
        if kind is None:
            print("required %s not in the walked tiles" % base)
        elif kind != "invented":
            fail("%s classified as %s" % (base, kind))
        else:
            print("required %s invented" % base)
    print("fails %d" % len(fails))
    return 1 if fails else 0


def main(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--data", default="/home/wotw/ProjectDescension/Data")
    parser.add_argument("--manifest", default="/home/wotw/ProjectDescension/MaterialCache/local_light_manifest.json")
    parser.add_argument("--output", default="")
    parser.add_argument("--report", default="/tmp/maplights-report.txt")
    parser.add_argument("--cache", default="/tmp/maplights-placements.pkl")
    parser.add_argument("--retarget", default="")
    parser.add_argument("--smoke-only", action="store_true")
    parser.add_argument("--check", nargs="?", const="__default__", default=None)
    parser.add_argument("--rebake", nargs="?", const="__default__", default=None)
    args = parser.parse_args(argv)
    if args.rebake is not None:
        path = args.rebake
        if path == "__default__":
            here = os.path.dirname(os.path.abspath(__file__))
            path = os.path.normpath(os.path.join(here, "..", "data", "maplights.bin"))
        return rebake_map_lights(args.data, path)
    if args.check is not None:
        path = args.check
        if path == "__default__":
            here = os.path.dirname(os.path.abspath(__file__))
            path = os.path.normpath(os.path.join(here, "..", "data", "maplights.bin"))
        return check_map_lights(args.data, path)
    if args.retarget:
        return retarget_cards(args.cache, args.retarget, args.output or args.retarget)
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
    if args.smoke_only:
        for archive in archives:
            archive.close()
        return 0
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
            model_uses.setdefault(model, []).append((folder, px, py, pz, rxd, ryd, rzd, scale, key))
    print("models referenced %d adt failures %d" % (len(model_uses), adt_fail), file=sys.stderr)
    parsed_models = {}
    model_blobs = {}
    model_fail = 0
    for number, model in enumerate(model_uses):
        if number % 500 == 0:
            print("m2 %d/%d" % (number, len(model_uses)), file=sys.stderr)
        blob = read_indexed(archives, index, model)
        if not blob:
            model_fail += 1
            parsed_models[model] = []
            continue
        if model in GLOW_ALLOW:
            model_blobs[model] = blob
        parsed_models[model] = parse_model_lights(blob)
    placements = []
    contributed = {}
    for model, uses in model_uses.items():
        lights = parsed_models.get(model) or []
        if not lights:
            continue
        base = model.split("\\")[-1].lower()
        for folder, px, py, pz, rxd, ryd, rzd, scale, _tile in uses:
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
    fetch = cached_fetch(archives)
    card_placements = []
    card_errors = []
    card_lines = []
    goldshire_posts = 0
    for model in sorted(GLOW_ALLOW):
        uses = model_uses.get(model) or []
        placed = [use for use in uses if use[0] in directories]
        if model == ELWYNN_LAMP:
            goldshire_posts = sum(1 for use in placed if use[8] in GOLDSHIRE_TILES)
        lights = parsed_models.get(model) or []
        if lights:
            card_lines.append("  point %5d %s lights %d" % (len(placed), model, len(lights)))
            continue
        if not placed:
            card_lines.append("  unplaced %s" % model)
            continue
        blob = model_blobs.get(model)
        card, _point_lights = resolved_card(model, blob, fetch)
        if not isinstance(card, dict):
            card_errors.append("%s: %s" % (model, card))
            card_lines.append("  FAIL %5d %s %s" % (len(placed), model, card))
            continue
        center = card["center"]
        color = card["color"]
        radius = card["radius"]
        offset = math.sqrt(center[0] ** 2 + center[1] ** 2 + center[2] ** 2)
        base = model.split("\\")[-1].lower()
        for folder, px, py, pz, rxd, ryd, rzd, scale, _tile in placed:
            card_placements.append((folder, model, base, px, py, pz, rxd, ryd, rzd, scale, center[0], center[1], center[2], color[0], color[1], color[2], radius, offset))
        card_lines.append("  %5d %-18s %s centre (%.2f %.2f %.2f) colour (%.3f %.3f %.3f) radius %.1f" % (
            len(placed), card["source"], model, center[0], center[1], center[2], color[0], color[1], color[2], radius))
    with open(args.cache, "wb") as handle:
        pickle.dump({"placements": placements, "cards": card_placements, "directories": directories, "contributed": contributed, "map_source": map_source, "order": opened}, handle)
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
    lines.append("glow cards:")
    lines.extend(card_lines)
    lines.append("goldshire elwynn posts on the five tiles: %d" % goldshire_posts)
    gate = chosen is not None and chosen[0] <= 1.0 and chosen[1] >= 10 and chosen[2] == "model axes"
    if gate:
        point_records = []
        for placement in placements:
            world = place(placement, chosen[3])
            for map_id in directories.get(placement[0], []):
                point_records.append((map_id, world[0], world[1], world[2], world[3], world[4], world[5], world[6]))
        lines.append("point records: %d" % len(point_records))
        lines.append("card placements: %d" % len(card_placements))
        if card_errors:
            lines.append("card parse failed; file not written")
            for err in card_errors:
                lines.append("  %s" % err)
        elif len(point_records) != POINT_RECORD_COUNT:
            lines.append("point records %d are not %d; file not written" % (len(point_records), POINT_RECORD_COUNT))
        else:
            records = list(point_records)
            gold_hits = 0
            nearest = None
            sane = turned_cards_sane(card_placements, directories)
            for placement in card_placements:
                world = place(placement, card_spin(placement, chosen[3], directories))
                for map_id in directories.get(placement[0], []):
                    records.append((map_id, world[0], world[1], world[2], world[3], world[4], world[5], world[6]))
                    if map_id == 0 and placement[1] == ELWYNN_LAMP:
                        dist = math.sqrt(
                            (world[0] - GOLDSHIRE_POST[0]) ** 2
                            + (world[1] - GOLDSHIRE_POST[1]) ** 2
                            + (world[2] - GOLDSHIRE_POST[2]) ** 2
                        )
                        if nearest is None or dist < nearest:
                            nearest = dist
                        if dist <= 4.0:
                            gold_hits += 1
            records.sort()
            record_count = len(records)
            lines.append("card records: %d" % (record_count - len(point_records)))
            lines.append("records: %d" % record_count)
            lines.append("goldshire map 0 lights within 4 yd: %d nearest %.2f" % (gold_hits, -1.0 if nearest is None else nearest))
            if sane:
                lines.append("card spin failed; file not written")
                lines.append("  %s" % sane)
            elif gold_hits < 1:
                lines.append("goldshire lamp missing; file not written")
            elif record_count > RECORD_CAP:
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
