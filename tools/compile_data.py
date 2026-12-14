#!/usr/bin/env python3
"""Validate RetroMoto JSON data and compile into static Q16.16 C tables."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any


FX_SCALE = 65536


def to_fx16(value: float) -> int:
    raw = int(round(value * FX_SCALE))
    if raw > 0x7FFFFFFF:
        return 0x7FFFFFFF
    if raw < -0x80000000:
        return -0x80000000
    return raw


def hex_to_md_cram(hex_str: str) -> int:
    s = hex_str.strip()
    if s.startswith("#"):
        s = s[1:]
    if len(s) != 6:
        raise ValueError(f"Invalid hex color '{hex_str}'")
    r8 = int(s[0:2], 16)
    g8 = int(s[2:4], 16)
    b8 = int(s[4:6], 16)
    r3 = (r8 * 7 + 127) // 255
    g3 = (g8 * 7 + 127) // 255
    b3 = (b8 * 7 + 127) // 255
    return ((b3 & 7) << 9) | ((g3 & 7) << 5) | ((r3 & 7) << 1)


def c_escape(text: str) -> str:
    return (
        text.replace("\\", "\\\\")
        .replace('"', '\\"')
        .replace("\n", "\\n")
        .replace("\r", "")
    )


def validate_bikes(data: dict[str, Any]) -> list[dict[str, Any]]:
    bikes = data.get("bikes")
    if not isinstance(bikes, list) or not (1 <= len(bikes) <= 8):
        raise ValueError("bikes.json must contain 1..8 bikes")

    seen_ids: set[str] = set()
    for i, b in enumerate(bikes):
        if not isinstance(b, dict):
            raise ValueError(f"Bike #{i} is not an object")
        bid = b.get("id")
        name = b.get("name")
        if not isinstance(bid, str) or not bid or len(bid) >= 24:
            raise ValueError(f"Bike #{i} invalid id")
        if bid in seen_ids:
            raise ValueError(f"Duplicate bike id: {bid}")
        seen_ids.add(bid)
        if not isinstance(name, str) or not name or len(name) >= 24:
            raise ValueError(f"Bike '{bid}' invalid name")
        name_free = b.get("name_free")
        if name_free is not None and (not isinstance(name_free, str) or not name_free or len(name_free) >= 24):
            raise ValueError(f"Bike '{bid}' invalid name_free")

        top = float(b["top_speed_kmh"])
        accel = float(b["accel"])
        braking = float(b["braking"])
        grip = float(b["grip"])
        endurance = float(b["endurance"])
        ratios = b.get("gear_ratios")

        if not (100.0 <= top <= 400.0):
            raise ValueError(f"Bike '{bid}' top_speed_kmh out of range: {top}")
        if not (0.2 <= accel <= 3.0) or not (0.2 <= braking <= 3.0):
            raise ValueError(f"Bike '{bid}' accel/braking out of range")
        if not (0.3 <= grip <= 2.5) or not (10.0 <= endurance <= 500.0):
            raise ValueError(f"Bike '{bid}' grip/endurance out of range")
        if not isinstance(ratios, list) or len(ratios) != 6:
            raise ValueError(f"Bike '{bid}' must have exactly 6 gear_ratios")
        prev = 0.0
        for r in ratios:
            rf = float(r)
            if rf <= prev or rf > 1.05:
                raise ValueError(f"Bike '{bid}' gear_ratios must be strictly increasing <= 1.05")
            prev = rf
    return bikes


def validate_pilots(data: dict[str, Any], bike_ids: dict[str, int]) -> list[dict[str, Any]]:
    pilots = data.get("pilots")
    if not isinstance(pilots, list) or not (2 <= len(pilots) <= 24):
        raise ValueError("pilots.json must contain 2..24 pilots")

    seen_ids: set[str] = set()
    player_count = 0
    for i, p in enumerate(pilots):
        if not isinstance(p, dict):
            raise ValueError(f"Pilot #{i} is not an object")
        pid = p.get("id")
        name = p.get("name")
        tag = p.get("tag")
        team = p.get("team", "Indep")
        bike_id = p.get("bike_id")
        if not isinstance(pid, str) or not pid or len(pid) >= 24:
            raise ValueError(f"Pilot #{i} invalid id")
        if pid in seen_ids:
            raise ValueError(f"Duplicate pilot id: {pid}")
        seen_ids.add(pid)
        if not isinstance(name, str) or not name or len(name) >= 24:
            raise ValueError(f"Pilot '{pid}' invalid name")
        if not isinstance(tag, str) or len(tag) != 3:
            raise ValueError(f"Pilot '{pid}' tag must be 3 chars")
        if not isinstance(team, str) or len(team) >= 24:
            raise ValueError(f"Pilot '{pid}' team invalid")
        name_free = p.get("name_free")
        if name_free is not None and (not isinstance(name_free, str) or not name_free or len(name_free) >= 24):
            raise ValueError(f"Pilot '{pid}' invalid name_free")
        tag_free = p.get("tag_free")
        if tag_free is not None and (not isinstance(tag_free, str) or len(tag_free) != 3):
            raise ValueError(f"Pilot '{pid}' tag_free must be 3 chars")
        team_free = p.get("team_free")
        if team_free is not None and (not isinstance(team_free, str) or len(team_free) >= 24):
            raise ValueError(f"Pilot '{pid}' team_free invalid")
        cc = p.get("country_code")
        if cc is not None and (not isinstance(cc, str) or not (2 <= len(cc) <= 3)):
            raise ValueError(f"Pilot '{pid}' country_code invalid")
        if bike_id not in bike_ids:
            raise ValueError(f"Pilot '{pid}' references unknown bike_id '{bike_id}'")

        skill = float(p["skill"])
        aggr = float(p["aggression"])
        livery = int(p["livery_id"])
        is_player = bool(p.get("is_player", False))
        if not (0.0 <= skill <= 1.0) or not (0.0 <= aggr <= 1.0):
            raise ValueError(f"Pilot '{pid}' skill/aggression must be in [0, 1]")
        if not (0 <= livery <= 7):
            raise ValueError(f"Pilot '{pid}' livery_id must be in 0..7")
        colors = p.get("colors", {})
        if colors:
            for k in ("primary", "sec1", "sec2", "sec3"):
                hex_to_md_cram(colors[k])
        if is_player:
            player_count += 1

    if player_count != 1:
        raise ValueError(f"pilots.json must have exactly 1 player pilot, found {player_count}")
    return pilots


def validate_track(data: dict[str, Any]) -> dict[str, Any]:
    tid = data.get("id")
    name = data.get("name")
    gp_name = data.get("gp_name", name)
    cc = data.get("country_code", "ES")
    lap_rec = data.get("lap_record", "1:35.000")
    real_len = int(data.get("real_length_m", 4400))
    surface = data.get("surface", "dry")
    base_grip = float(data.get("base_grip", 1.0))
    laps_default = int(data.get("laps_default", 3))
    segments = data.get("segments")

    if not isinstance(tid, str) or not tid or len(tid) >= 24:
        raise ValueError("Track invalid id")
    if not isinstance(name, str) or not name or len(name) >= 32:
        raise ValueError(f"Track '{tid}' invalid name")
    name_free = data.get("name_free")
    if name_free is not None and (not isinstance(name_free, str) or not name_free or len(name_free) >= 32):
        raise ValueError(f"Track '{tid}' invalid name_free")
    if surface not in ("dry", "wet"):
        raise ValueError(f"Track '{tid}' surface must be 'dry' or 'wet'")
    if not (0.3 <= base_grip <= 1.5):
        raise ValueError(f"Track '{tid}' base_grip out of range")
    if not (1 <= laps_default <= 20):
        raise ValueError(f"Track '{tid}' laps_default out of range")
    if not isinstance(segments, list) or not (1 <= len(segments) <= 32):
        raise ValueError(f"Track '{tid}' must have 1..32 segments")

    total_length = 0.0
    net_elevation = 0.0
    total_fine_segs = 0
    for idx, seg in enumerate(segments):
        if not isinstance(seg, dict):
            raise ValueError(f"Track '{tid}' segment #{idx} is not an object")
        length = float(seg["length"])
        curve = float(seg["curve"])
        slope = float(seg["slope"])
        grip_mod = float(seg.get("grip_mod", 1.0))
        banking = float(seg.get("banking", 0.0))

        if length < 4.0 or length > 2000.0:
            raise ValueError(f"Track '{tid}' segment #{idx} length out of range: {length}")
        if not (-2.0 <= curve <= 2.0):
            raise ValueError(f"Track '{tid}' segment #{idx} curve out of range: {curve}")
        if not (-0.30 <= slope <= 0.30):
            raise ValueError(f"Track '{tid}' segment #{idx} slope out of range: {slope}")
        if not (0.30 <= grip_mod <= 1.50):
            raise ValueError(f"Track '{tid}' segment #{idx} grip_mod out of range: {grip_mod}")
        if not (-0.80 <= banking <= 0.80):
            raise ValueError(f"Track '{tid}' segment #{idx} banking out of range: {banking}")

        total_length += length
        net_elevation += length * slope
        total_fine_segs += max(1, int(round(length / 4.0)))

    if total_fine_segs > 512:
        raise ValueError(f"Track '{tid}' expands to {total_fine_segs} > 512 fine segments")
    if abs(net_elevation) > 0.05:
        raise ValueError(
            f"Track '{tid}' loop elevation does not close: net_delta={net_elevation:.3f}m"
        )

    return {
        "id": tid,
        "name": name,
        "name_free": name_free if name_free is not None else name,
        "gp_name": str(gp_name)[:27],
        "country_code": str(cc)[:3],
        "lap_record": str(lap_rec)[:11],
        "real_length_m": real_len,
        "surface": surface,
        "base_grip": base_grip,
        "laps_default": laps_default,
        "map_start_heading_deg": int(data.get("map_start_heading_deg", 0)),
        "segments": segments,
        "total_length": total_length,
        "net_elevation": net_elevation,
        "total_fine_segs": total_fine_segs,
    }


def emit_static_c(
    out_dir: Path,
    bikes: list[dict[str, Any]],
    pilots: list[dict[str, Any]],
    bike_ids: dict[str, int],
    tracks: list[dict[str, Any]],
    official_names: bool = False,
) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    h_path = out_dir / "static_data.h"
    c_path = out_dir / "static_data.c"

    sec_decls = "\n".join(
        f"extern const RmTrackSection g_rm_static_track_{i}_sections[{len(t['segments'])}];"
        for i, t in enumerate(tracks)
    )

    h_content = f"""#ifndef RM_GENERATED_STATIC_DATA_H
#define RM_GENERATED_STATIC_DATA_H

#include "../src/core/types.h"

#define RM_STATIC_BIKE_COUNT {len(bikes)}
#define RM_STATIC_PILOT_COUNT {len(pilots)}
#define RM_STATIC_TRACK_COUNT {len(tracks)}

extern const RmBikeSpec g_rm_static_bikes[RM_STATIC_BIKE_COUNT];
extern const RmPilotSpec g_rm_static_pilots[RM_STATIC_PILOT_COUNT];
{sec_decls}
extern const RmTrackDef g_rm_static_tracks[RM_STATIC_TRACK_COUNT];

#endif /* RM_GENERATED_STATIC_DATA_H */
"""

    lines: list[str] = [
        '#include "static_data.h"',
        "",
        "const RmBikeSpec g_rm_static_bikes[RM_STATIC_BIKE_COUNT] = {",
    ]
    for idx, b in enumerate(bikes):
        ratios = ", ".join(str(to_fx16(float(r))) for r in b["gear_ratios"])
        bike_name = b["name"] if official_names else b.get("name_free", b["name"])
        lines.append("    {")
        lines.append(f'        .id = "{c_escape(b["id"])}",')
        lines.append(f'        .name = "{c_escape(bike_name)}",')
        lines.append(f'        .top_speed_kmh = {to_fx16(float(b["top_speed_kmh"]))},')
        lines.append(f'        .accel = {to_fx16(float(b["accel"]))},')
        lines.append(f'        .braking = {to_fx16(float(b["braking"]))},')
        lines.append(f'        .grip = {to_fx16(float(b["grip"]))},')
        lines.append(f'        .endurance_max = {to_fx16(float(b["endurance"]))},')
        lines.append(f"        .gear_top_ratio = {{ {ratios} }}")
        lines.append("    }" + ("," if idx + 1 < len(bikes) else ""))
    lines.append("};")
    lines.append("")

    lines.append("const RmPilotSpec g_rm_static_pilots[RM_STATIC_PILOT_COUNT] = {")
    for idx, p in enumerate(pilots):
        cols = p.get("colors", {})
        c_prim = hex_to_md_cram(cols.get("primary", "#CC0000"))
        c_s1 = hex_to_md_cram(cols.get("sec1", "#FFFFFF"))
        c_s2 = hex_to_md_cram(cols.get("sec2", "#1A1A1A"))
        c_s3 = hex_to_md_cram(cols.get("sec3", "#FFCC00"))
        pilot_name = p["name"] if official_names else p.get("name_free", p["name"])
        pilot_tag = p["tag"] if official_names else p.get("tag_free", p["tag"])
        pilot_team = p.get("team", "Indep") if official_names else p.get("team_free", p.get("team", "Indep"))
        lines.append("    {")
        lines.append(f'        .id = "{c_escape(p["id"])}",')
        lines.append(f'        .name = "{c_escape(pilot_name)}",')
        lines.append(f'        .tag = "{c_escape(pilot_tag)}",')
        lines.append(f'        .team_name = "{c_escape(pilot_team)}",')
        lines.append(f'        .country_code = "{c_escape(str(p.get("country_code", "ES")))}",')
        lines.append(f'        .skill = {to_fx16(float(p["skill"]))},')
        lines.append(f'        .aggression = {to_fx16(float(p["aggression"]))},')
        lines.append(f'        .bike_index = {bike_ids[p["bike_id"]]}u,')
        lines.append(f'        .livery_id = {int(p["livery_id"])}u,')
        lines.append(f'        .number = {int(p.get("number", idx + 1))}u,')
        lines.append(f'        .champ_pos = {int(p.get("champ_pos", idx + 1))}u,')
        lines.append(f'        .color_primary = {c_prim}u,')
        lines.append(f'        .color_sec1 = {c_s1}u,')
        lines.append(f'        .color_sec2 = {c_s2}u,')
        lines.append(f'        .color_sec3 = {c_s3}u,')
        lines.append(f'        .livery_pattern = {int(p.get("livery_pattern", 0))}u,')
        lines.append(f'        .is_player = {"true" if p.get("is_player", False) else "false"}')
        lines.append("    }" + ("," if idx + 1 < len(pilots) else ""))
    lines.append("};")
    lines.append("")

    for t_idx, t in enumerate(tracks):
        lines.append(
            f"const RmTrackSection g_rm_static_track_{t_idx}_sections[{len(t['segments'])}] = {{"
        )
        for idx, s in enumerate(t["segments"]):
            lines.append("    {")
            lines.append(f'        .length_m = {to_fx16(float(s["length"]))},')
            lines.append(f'        .curve = {to_fx16(float(s["curve"]))},')
            lines.append(f'        .slope = {to_fx16(float(s["slope"]))},')
            lines.append(f'        .grip_mod = {to_fx16(float(s.get("grip_mod", 1.0)))},')
            lines.append(f'        .banking = {to_fx16(float(s.get("banking", 0.0)))}')
            lines.append("    }" + ("," if idx + 1 < len(t["segments"]) else ""))
        lines.append("};")
        lines.append("")

    lines.append("const RmTrackDef g_rm_static_tracks[RM_STATIC_TRACK_COUNT] = {")
    for t_idx, t in enumerate(tracks):
        surf = "RM_SURFACE_WET" if t["surface"] == "wet" else "RM_SURFACE_DRY"
        track_name = t["name"] if official_names else t.get("name_free", t["name"])
        lines.append("    {")
        lines.append(f'        .id = "{c_escape(t["id"])}",')
        lines.append(f'        .name = "{c_escape(track_name)}",')
        lines.append(f'        .gp_name = "{c_escape(t["gp_name"])}",')
        lines.append(f'        .country_code = "{c_escape(t["country_code"])}",')
        lines.append(f'        .lap_record = "{c_escape(t["lap_record"])}",')
        lines.append(f'        .real_length_m = {int(t["real_length_m"])}u,')
        lines.append(f"        .condition = {surf},")
        lines.append(f'        .base_grip = {to_fx16(float(t["base_grip"]))},')
        lines.append(f'        .laps_default = {int(t["laps_default"])}u,')
        lines.append(f'        .map_start_heading_deg = {int(t["map_start_heading_deg"])},')
        lines.append(f'        .section_count = {len(t["segments"])}u,')
        lines.append(f"        .sections = g_rm_static_track_{t_idx}_sections")
        lines.append("    }" + ("," if t_idx + 1 < len(tracks) else ""))
    lines.append("};")
    lines.append("")

    h_path.write_text(h_content, encoding="utf-8")
    c_path.write_text("\n".join(lines), encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description="Validate & compile RetroMoto JSON data")
    parser.add_argument("--data-dir", default="data", help="Input data directory")
    parser.add_argument("--out-dir", default="generated", help="Output C directory")
    parser.add_argument("--check", action="store_true", help="Validate only, do not write files")
    parser.add_argument(
        "--official-names",
        action="store_true",
        help="Use official names instead of copyright-free parody names",
    )
    args = parser.parse_args()

    data_dir = Path(args.data_dir)
    bikes_raw = json.loads((data_dir / "bikes.json").read_text(encoding="utf-8"))
    pilots_raw = json.loads((data_dir / "pilots.json").read_text(encoding="utf-8"))

    bikes = validate_bikes(bikes_raw)
    bike_ids = {b["id"]: i for i, b in enumerate(bikes)}
    pilots = validate_pilots(pilots_raw, bike_ids)

    track_files = sorted((data_dir / "tracks").glob("*.json"))
    if not track_files:
        raise ValueError("No track JSON files found in data/tracks/")
    tracks = [validate_track(json.loads(tf.read_text(encoding="utf-8"))) for tf in track_files]

    for t in tracks:
        print(
            f"[OK] track '{t['id']}': {len(t['segments'])} secs, "
            f"{t['total_fine_segs']} segs, len={t['total_length']:.0f}m, "
            f"net_elev={t['net_elevation']:.3f}m"
        )
    print(f"[OK] bikes={len(bikes)}, pilots={len(pilots)}")

    if not args.check:
        emit_static_c(
            Path(args.out_dir),
            bikes,
            pilots,
            bike_ids,
            tracks,
            official_names=args.official_names,
        )
        print(f"[OK] generated {args.out_dir}/static_data.h and {args.out_dir}/static_data.c")

    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(f"[ERROR] {exc}", file=sys.stderr)
        sys.exit(1)
