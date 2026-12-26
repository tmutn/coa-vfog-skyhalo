#!/usr/bin/env python3
import argparse
import math
import os
import pickle
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import extract_map_lights as ex

EXTERIOR_BITS = 0x48
UNREACHABLE_BIT = 0x80
ANTIPORTAL_BIT = 0x4000000
GROUP_HEADER = 0x44
MATCH_YARDS = 4.0
STREET_YARDS = 8.0
BOX_NEAR_YARDS = 4.0
CLIP_YARDS = 0.05
MAX_BOX_SPAN = 400.0
MAX_ROOMS = 65536
CELL = 8.0


def chunks(blob):
    found = {}
    offset = 0
    while offset + 8 <= len(blob):
        magic = blob[offset:offset + 4][::-1]
        size = struct.unpack_from("<I", blob, offset + 4)[0]
        start = offset + 8
        if size > len(blob) - start:
            break
        found.setdefault(magic, (start, size))
        offset = start + size
    return found


def payload(blob, found, magic):
    item = found.get(magic)
    if item is None:
        return b""
    start, size = item
    return blob[start:start + size]


def parse_modf(blob):
    found = chunks(blob)
    names_blob = payload(blob, found, b"MWMO")
    offsets = payload(blob, found, b"MWID")
    modf = payload(blob, found, b"MODF")
    if not modf or len(modf) % 64 or len(offsets) % 4:
        return []
    names = []
    for index in range(len(offsets) // 4):
        names.append(ex.norm_path(ex.cstring(names_blob, struct.unpack_from("<I", offsets, index * 4)[0])))
    rows = []
    for index in range(len(modf) // 64):
        base = index * 64
        name_id, _uid, px, py, pz, rx, ry, rz = struct.unpack_from("<II6f", modf, base)
        _bb = struct.unpack_from("<6f", modf, base + 32)
        _flags, doodad_set, _name_set, scale = struct.unpack_from("<4H", modf, base + 56)
        if name_id >= len(names):
            continue
        if not all(math.isfinite(part) for part in (px, py, pz, rx, ry, rz)):
            continue
        rows.append((names[name_id], px, py, pz, rx, ry, rz, doodad_set, scale))
    return rows


def parse_root(blob):
    found = chunks(blob)
    modn = payload(blob, found, b"MODN")
    modd = payload(blob, found, b"MODD")
    mods = payload(blob, found, b"MODS")
    mogi = payload(blob, found, b"MOGI")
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
            name = ex.norm_path(ex.cstring(modn, raw)) if raw < len(modn) else ""
            if name.endswith(".MDX") or name.endswith(".MDL"):
                name = name[:-4] + ".M2"
            if not ex.finite3(pos):
                doodads.append(("", (0.0, 0.0, 0.0), False))
                continue
            doodads.append((ex.basename(name), pos, True))
    boxes = []
    if mogi and len(mogi) % 32 == 0:
        for index in range(len(mogi) // 32):
            minimum = struct.unpack_from("<3f", mogi, index * 32 + 4)
            maximum = struct.unpack_from("<3f", mogi, index * 32 + 16)
            boxes.append((minimum, maximum))
    return sets, doodads, boxes


def active_indices(sets, doodad_count, which):
    if not sets:
        return range(doodad_count)
    if which < 0 or which >= len(sets):
        which = 0
    start, count = sets[which]
    if start < 0 or count < 0 or start + count > doodad_count:
        return range(doodad_count)
    return range(start, start + count)


def parse_group(blob):
    found = chunks(blob)
    mogp = payload(blob, found, b"MOGP")
    if len(mogp) < GROUP_HEADER:
        return None
    flags = struct.unpack_from("<I", mogp, 8)[0]
    refs = []
    offset = GROUP_HEADER
    while offset + 8 <= len(mogp):
        magic = mogp[offset:offset + 4][::-1]
        size = struct.unpack_from("<I", mogp, offset + 4)[0]
        start = offset + 8
        if size > len(mogp) - start:
            break
        if magic == b"MODR" and size >= 2:
            count = size // 2
            refs = list(struct.unpack_from("<%dH" % count, mogp, start))
        offset = start + size
    return flags, refs


def wmo_matrix(rx_deg, ry_deg, rz_deg):
    file_rot = ex.mul3(
        ex.ry(math.radians(ry_deg - 270.0)),
        ex.mul3(ex.rz(math.radians(-rx_deg)), ex.rx(math.radians(rz_deg - 90.0))),
    )
    axis = ex.mul3(ex.rx(math.radians(90.0)), ex.ry(math.radians(90.0)))
    return ex.mul3(axis, file_rot)


def file_to_world(px, py, pz):
    return (ex.MAP_HALF - pz, ex.MAP_HALF - px, py)


def to_world(point, origin, matrix, scale):
    local = tuple(point[axis] * scale for axis in range(3))
    spun = ex.apply3(matrix, local)
    return tuple(origin[axis] + spun[axis] for axis in range(3))


def world_box(minimum, maximum, origin, matrix, scale):
    corners = []
    for x in (minimum[0], maximum[0]):
        for y in (minimum[1], maximum[1]):
            for z in (minimum[2], maximum[2]):
                corners.append(to_world((x, y, z), origin, matrix, scale))
    if not corners or not all(ex.finite3(corner) for corner in corners):
        return None
    low = tuple(min(corner[axis] for corner in corners) for axis in range(3))
    high = tuple(max(corner[axis] for corner in corners) for axis in range(3))
    if max(high[axis] - low[axis] for axis in range(3)) > MAX_BOX_SPAN:
        return None
    return low, high


def holds(box, point, margin):
    low, high = box
    return all(low[axis] - margin <= point[axis] <= high[axis] + margin for axis in range(3))


def group_names(blob, count):
    found = chunks(blob) if blob else {}
    mogi = payload(blob, found, b"MOGI") if blob else b""
    mogn = payload(blob, found, b"MOGN") if blob else b""
    names = []
    for group_index in range(count):
        name = ""
        if len(mogi) >= (group_index + 1) * 32 and mogn:
            offset = struct.unpack_from("<I", mogi, group_index * 32 + 28)[0]
            if offset < len(mogn):
                name = ex.cstring(mogn, offset)
        names.append(name)
    return names


def reachable_room(flags, name):
    if flags & EXTERIOR_BITS:
        return False
    if flags & (UNREACHABLE_BIT | ANTIPORTAL_BIT):
        return False
    return name.lower() != "antiportal"


def clip_boxes(listed, points):
    clipped = []
    deepest = 0.0
    for low, high in listed:
        low = list(low)
        high = list(high)
        collapsed = False
        for point in points:
            if not holds((tuple(low), tuple(high)), point, 0.0):
                continue
            faces = []
            for axis in range(3):
                faces.append((point[axis] - low[axis], axis, 0))
                faces.append((high[axis] - point[axis], axis, 1))
            _depth, axis, side = min(faces)
            if side == 0:
                target = point[axis] + CLIP_YARDS
                deepest = max(deepest, target - low[axis])
                low[axis] = target
            else:
                target = point[axis] - CLIP_YARDS
                deepest = max(deepest, high[axis] - target)
                high[axis] = target
            if low[axis] >= high[axis]:
                collapsed = True
                break
        if not collapsed:
            clipped.append((tuple(low), tuple(high)))
    return clipped, deepest


def inside_any(listed, point, margin):
    return any(holds(box, point, margin) for box in listed)


def cell_of(point):
    return tuple(int(math.floor(point[axis] / CELL)) for axis in range(3))


def dist2(a, b):
    return sum((a[axis] - b[axis]) ** 2 for axis in range(3))


def read_v1(path):
    blob = open(path, "rb").read()
    if len(blob) < 12:
        return None
    magic, version, count = struct.unpack_from("<4sII", blob, 0)
    if magic != b"VML1" or count > ex.RECORD_CAP:
        return None
    rows = []
    if version == 1:
        if 12 + count * 44 != len(blob):
            return None
        for index in range(count):
            raw = blob[12 + index * 44:12 + (index + 1) * 44]
            fields = struct.unpack("<i10f", raw) + (0,)
            rows.append((raw, fields))
        return rows
    if version != 2 or len(blob) < 16 + count * 48:
        return None
    for index in range(count):
        start = 16 + index * 48
        raw = blob[start:start + 44]
        flag = struct.unpack_from("<I", blob, start + 44)[0]
        fields = struct.unpack("<i10f", raw) + (flag,)
        rows.append((raw, fields))
    return rows


def main(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "maplights.bin"))
    parser.add_argument("--index", default="/tmp/harbor-index.pkl")
    parser.add_argument("--output", default="")
    args = parser.parse_args(argv)
    source = os.path.abspath(args.source)
    rows = read_v1(source)
    if rows is None:
        print("source is not a version 1 maplights.bin")
        return 2
    light_maps = {fields[0] for _raw, fields in rows}
    with open(args.index, "rb") as handle:
        packed = pickle.load(handle)
    index = packed["index"]
    order = packed["order"]
    opened = {}

    def fetch(name):
        key = ex.norm_path(name)
        slot = index.get(key)
        if slot is None:
            return None
        if isinstance(slot, list):
            slot = slot[0] if slot else None
        if slot is None:
            return None
        if slot not in opened:
            opened[slot] = ex.Archive(order[slot])
        return opened[slot].extract(key)

    parsed = None
    for path in order:
        archive = ex.Archive(path)
        map_blob = archive.extract(r"DBFILESCLIENT\MAP.DBC")
        archive.close()
        trial = ex.parse_map_dbc(map_blob) if map_blob else None
        if trial is not None and trial["count"] == 377 and trial["fields"] == 66:
            parsed = trial
            break
    if parsed is None:
        print("Map.dbc missing")
        return 2
    directories = {}
    for map_id, directory in parsed["rows"]:
        directories.setdefault(directory.upper(), []).append(map_id)
    folders = set()
    for folder, map_ids in directories.items():
        if any(map_id in light_maps for map_id in map_ids):
            folders.add(folder)
    adt_keys = []
    for key in index:
        match = ex.ADT_NAME.match(key)
        if not match or match.group(1) != match.group(2):
            continue
        if match.group(1) not in folders:
            continue
        adt_keys.append(key)
    print("adts %d folders %d" % (len(adt_keys), len(folders)))
    seen = set()
    placements = []
    for number, key in enumerate(adt_keys):
        if number % 500 == 0:
            print("adt %d/%d" % (number, len(adt_keys)), file=sys.stderr)
        blob = fetch(key)
        if not blob:
            continue
        folder = ex.ADT_NAME.match(key).group(1)
        for item in parse_modf(blob):
            name, px, py, pz, rx, ry, rz, doodad_set, scale = item
            signature = (folder, name, round(px, 2), round(py, 2), round(pz, 2), round(rx, 2), round(ry, 2), round(rz, 2), doodad_set, scale)
            if signature in seen:
                continue
            seen.add(signature)
            placements.append((folder, name, px, py, pz, rx, ry, rz, doodad_set, scale))
    print("wmo placements %d" % len(placements))
    models = {}
    doodads_by_map = {}
    boxes_by_map = {}
    mage_by_map = {}
    skipped_groups = 0
    skipped_unreachable = 0
    for number, placement in enumerate(placements):
        if number % 200 == 0:
            print("wmo %d/%d" % (number, len(placements)), file=sys.stderr)
        folder, name, px, py, pz, rx, ry, rz, doodad_set, scale = placement
        map_ids = [map_id for map_id in directories.get(folder, []) if map_id in light_maps]
        if not map_ids:
            continue
        if name not in models:
            root = fetch(name)
            sets, doodads, boxes = parse_root(root) if root else ([], [], [])
            refs = [[] for _doodad in doodads]
            group_refs = []
            names = group_names(root, len(boxes)) if root else [""] * len(boxes)
            for group_index in range(len(boxes)):
                stem = name[:-4] if name.endswith(".WMO") else name
                group_blob = fetch("%s_%03d.WMO" % (stem, group_index))
                parsed_group = parse_group(group_blob) if group_blob else None
                if parsed_group is None:
                    skipped_groups += 1
                    group_refs.append((False, [], 0, ""))
                    continue
                flags, group_doodads = parsed_group
                interior = (flags & EXTERIOR_BITS) == 0
                kept = []
                for doodad_index in group_doodads:
                    if doodad_index >= len(doodads):
                        continue
                    refs[doodad_index].append(interior)
                    kept.append(doodad_index)
                group_refs.append((interior, kept, flags, names[group_index]))
            interior_doodad = []
            for doodad_index, listed in enumerate(refs):
                interior_doodad.append(bool(listed) and all(listed))
            models[name] = (sets, doodads, boxes, group_refs, interior_doodad)
        sets, doodads, boxes, group_refs, interior_doodad = models[name]
        origin = file_to_world(px, py, pz)
        matrix = wmo_matrix(rx, ry, rz)
        wmo_scale = scale / 1024.0 if scale else 1.0
        placed_boxes = []
        mage_boxes = []
        for group_index, (minimum, maximum) in enumerate(boxes):
            interior, kept, flags, group_name = group_refs[group_index]
            if not interior:
                continue
            if not reachable_room(flags, group_name):
                skipped_unreachable += 1
                continue
            world = world_box(minimum, maximum, origin, matrix, wmo_scale)
            if world is None:
                continue
            placed_boxes.append(world)
            if any("MAGETOWER" in doodads[doodad_index][0] for doodad_index in kept if doodad_index < len(doodads)):
                mage_boxes.append(world)
        for doodad_index in active_indices(sets, len(doodads), doodad_set):
            base, pos, finite = doodads[doodad_index]
            if not finite or not base:
                continue
            world = to_world(pos, origin, matrix, wmo_scale)
            if not ex.finite3(world):
                continue
            record = (world, interior_doodad[doodad_index], base)
            for map_id in map_ids:
                doodads_by_map.setdefault(map_id, []).append(record)
        for map_id in map_ids:
            boxes_by_map.setdefault(map_id, []).extend(placed_boxes)
            mage_by_map.setdefault(map_id, []).extend(mage_boxes)
    for archive in opened.values():
        archive.close()
    print("skipped groups %d" % skipped_groups)
    print("unreachable rooms skipped %d" % skipped_unreachable)
    buckets = {}
    for map_id, listed in doodads_by_map.items():
        bucket = {}
        for record in listed:
            bucket.setdefault((map_id,) + cell_of(record[0]), []).append(record)
        buckets[map_id] = bucket
    flags = []
    unmatched = 0
    interior_rows = 0
    for _raw, fields in rows:
        map_id = fields[0]
        point = (fields[1], fields[2], fields[3])
        bucket = buckets.get(map_id, {})
        center = cell_of(point)
        nearest = None
        second = None
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for record in bucket.get((map_id, center[0] + dx, center[1] + dy, center[2] + dz), []):
                        distance = dist2(point, record[0])
                        if nearest is None or distance < nearest[0]:
                            second = nearest
                            nearest = (distance, record)
                        elif second is None or distance < second[0]:
                            second = (distance, record)
        limit = MATCH_YARDS * MATCH_YARDS
        kept = int(fields[11]) & ~1
        if nearest is None or nearest[0] > limit or (second is not None and abs(second[0] - nearest[0]) <= 1.0e-4):
            unmatched += 1
            flags.append(kept)
            continue
        if nearest[1][1]:
            interior_rows += 1
            flags.append(kept | 1)
        else:
            flags.append(kept)
    street_points = {}
    street_origins = [record for record in doodads_by_map.get(0, []) if record[2] == "STORMWIND_STREETLAMP_02.M2"]
    street_nearest = []
    for world, _interior, _base in street_origins:
        best = None
        for _raw, fields in rows:
            if fields[0] != 0:
                continue
            distance = dist2(world, fields[1:4])
            if best is None or distance < best:
                best = distance
        if best is not None:
            street_nearest.append(math.sqrt(best))
    street_nearest.sort()
    nearest_text = " ".join("%.2f" % item for item in street_nearest[:8])
    print("street lamp doodads %d nearest %s" % (len(street_origins), nearest_text))
    street_rows = set()
    for map_id, listed in doodads_by_map.items():
        claimed = {}
        for world, _interior, base in listed:
            if base != "STORMWIND_STREETLAMP_02.M2":
                continue
            best = None
            for index, (_raw, fields) in enumerate(rows):
                if fields[0] != map_id:
                    continue
                distance = dist2(world, fields[1:4])
                if distance <= STREET_YARDS * STREET_YARDS and (best is None or distance < best[0]):
                    best = (distance, index)
            if best is None:
                continue
            previous = claimed.get(best[1])
            if previous is None or best[0] < previous:
                claimed[best[1]] = best[0]
        if map_id == 0:
            street_rows = set(claimed)
        street_points[map_id] = [rows[index][1][1:4] for index in claimed]
    held_inside = []
    for index, flag in enumerate(flags):
        if flag == 0:
            continue
        map_id = rows[index][1][0]
        point = rows[index][1][1:4]
        if inside_any(boxes_by_map.get(map_id, []), point, 0.0):
            held_inside.append(index)
    deepest = 0.0
    for map_id in list(boxes_by_map):
        clipped, moved = clip_boxes(boxes_by_map[map_id], street_points.get(map_id, []))
        boxes_by_map[map_id] = clipped
        deepest = max(deepest, moved)
    for map_id in list(mage_by_map):
        clipped, _moved = clip_boxes(mage_by_map[map_id], street_points.get(map_id, []))
        mage_by_map[map_id] = clipped
    kept_inside = 0
    for index in held_inside:
        map_id = rows[index][1][0]
        point = rows[index][1][1:4]
        if inside_any(boxes_by_map.get(map_id, []), point, 0.0):
            kept_inside += 1
    room_count = sum(len(listed) for listed in boxes_by_map.values())
    print("interior rows %d" % interior_rows)
    print("boxes %d" % room_count)
    print("unmatched %d" % unmatched)
    print("street face clip %.2f yd" % deepest)
    print("interior rows still inside a room box %d of %d" % (kept_inside, len(held_inside)))
    map0_boxes = boxes_by_map.get(0, [])
    outside_box = 0
    for index, flag in enumerate(flags):
        if (flag & 1) == 0 or rows[index][1][0] != 0:
            continue
        point = rows[index][1][1:4]
        if not inside_any(map0_boxes, point, BOX_NEAR_YARDS):
            outside_box += 1
    print("map 0 interior rows farther than 4 yd from a room box %d" % outside_box)
    street_inside = 0
    street_tagged = 0
    for index in street_rows:
        if flags[index] & 1:
            street_tagged += 1
        point = rows[index][1][1:4]
        if inside_any(map0_boxes, point, 0.0):
            street_inside += 1
    print("street lamp rows %d tagged %d inside a room box %d" % (len(street_rows), street_tagged, street_inside))
    mage_hits = 0
    for index, flag in enumerate(flags):
        if (flag & 1) == 0 or rows[index][1][0] != 0:
            continue
        point = rows[index][1][1:4]
        if inside_any(mage_by_map.get(0, []), point, BOX_NEAR_YARDS):
            mage_hits += 1
    print("mage tower interior rows %d" % mage_hits)
    gates = (
        outside_box == 0
        and len(street_rows) == 15
        and street_tagged == 0
        and street_inside == 0
        and mage_hits >= 1
        and kept_inside == len(held_inside)
        and room_count <= MAX_ROOMS
        and len(flags) == len(rows)
    )
    print("gate %s" % ("pass" if gates else "fail"))
    if not gates or not args.output:
        return 0 if gates else 2
    output = os.path.abspath(args.output)
    temporary = output + ".tmp"
    with open(temporary, "wb") as handle:
        handle.write(struct.pack("<4sIII", b"VML1", 2, len(rows), room_count))
        for index, (raw, _fields) in enumerate(rows):
            handle.write(raw)
            handle.write(struct.pack("<I", flags[index]))
        for map_id, listed in sorted(boxes_by_map.items()):
            for low, high in listed:
                handle.write(struct.pack("<i6fI", map_id, low[0], low[1], low[2], high[0], high[1], high[2], 0))
    os.replace(temporary, output)
    print("wrote %s" % output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
