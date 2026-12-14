#!/usr/bin/env python3
"""Compile PNG sprites, parallax backgrounds, and trackside props into static C arrays."""

from __future__ import annotations

import argparse
from pathlib import Path
from PIL import Image

PLAYER_NAMES = [
    "straight_0",
    "straight_1",
    "lean_1",
    "lean_1_b",
    "lean_2",
    "lean_2_b",
    "lean_3",
    "lean_3_b",
    "bump",
    "crash_0",
    "crash_1",
    "crash_2",
]

RIVAL_COUNT = 10

# Key palette for bike+rider sprites:
# 0 = transparent (alpha < 128)
# 1..4 = fixed outline/tire/silver/white
# 5..7 = dynamic livery slots (primary fairing, dark shade, visor/accent)
BIKE_KEY_PALETTE = [
    (1, (0, 0, 0)),
    (2, (73, 73, 73)),
    (3, (182, 182, 182)),
    (4, (255, 255, 255)),
    (5, (255, 36, 36)),
    (6, (182, 0, 0)),
    (7, (0, 219, 255)),
]


def md_rgb(r3: int, g3: int, b3: int) -> tuple[int, int, int]:
    return ((r3 * 255) // 7, (g3 * 255) // 7, (b3 * 255) // 7)


# Static CRAM palette entries from src/core/render.c (excluding dynamic rider livery banks 16..23 & 32..43)
STATIC_CRAM_PALETTE: list[tuple[int, tuple[int, int, int]]] = [
    (0, md_rgb(0, 1, 5)),   # PAL_SKY_TOP
    (1, md_rgb(0, 2, 6)),   # PAL_SKY_MID
    (2, md_rgb(2, 5, 7)),   # PAL_SKY_LOW
    (3, md_rgb(7, 7, 7)),   # PAL_CLOUD
    (4, md_rgb(3, 4, 5)),   # PAL_MTN_FAR
    (5, md_rgb(2, 3, 4)),   # PAL_MTN_NEAR
    (6, md_rgb(1, 1, 2)),   # PAL_CITY_DARK
    (7, md_rgb(7, 5, 1)),   # PAL_CITY_LIT
    (8, md_rgb(1, 4, 1)),   # PAL_GRASS_A
    (9, md_rgb(1, 3, 1)),   # PAL_GRASS_B
    (10, md_rgb(3, 3, 3)),  # PAL_ROAD_A
    (11, md_rgb(2, 2, 3)),  # PAL_ROAD_B
    (12, md_rgb(6, 1, 1)),  # PAL_KERB_RED
    (13, md_rgb(7, 7, 6)),  # PAL_KERB_WHT
    (14, md_rgb(6, 6, 6)),  # PAL_LINE_WHT
    (15, md_rgb(7, 6, 0)),  # PAL_POST_YLW
    (24, md_rgb(7, 7, 7)),  # PAL_SMOKE_L
    (25, md_rgb(5, 5, 5)),  # PAL_SMOKE_D
    (26, md_rgb(7, 7, 1)),  # PAL_SPARK_Y
    (27, md_rgb(7, 3, 0)),  # PAL_SPARK_O
    (28, md_rgb(7, 0, 0)),  # PAL_WARN_RED
    (29, md_rgb(7, 7, 0)),  # PAL_WARN_YLW
    (30, md_rgb(4, 6, 7)),  # PAL_SKY_4
    (31, md_rgb(5, 7, 7)),  # PAL_SKY_5
    (44, md_rgb(7, 7, 6)),  # PAL_SKY_6
    (45, md_rgb(6, 6, 7)),  # PAL_CLOUD_MID
    (46, md_rgb(2, 2, 4)),  # PAL_MTN_DEEP
    (47, md_rgb(2, 4, 3)),  # PAL_MTN_MID_L
    (48, md_rgb(0, 0, 1)),  # PAL_HUD_BG
    (49, md_rgb(4, 4, 5)),  # PAL_HUD_BORDER
    (50, md_rgb(7, 7, 7)),  # PAL_HUD_WHITE
    (51, md_rgb(7, 6, 1)),  # PAL_HUD_GOLD
    (52, md_rgb(1, 7, 7)),  # PAL_HUD_CYAN
    (53, md_rgb(1, 7, 2)),  # PAL_HUD_GREEN
    (54, md_rgb(7, 7, 1)),  # PAL_HUD_YELLOW
    (55, md_rgb(7, 1, 1)),  # PAL_HUD_RED
    (56, md_rgb(2, 2, 2)),  # PAL_HUD_DARK
    (57, md_rgb(6, 5, 3)),  # PAL_GRAVEL_A
    (58, md_rgb(5, 4, 3)),  # PAL_GRAVEL_B
    (59, md_rgb(6, 6, 7)),  # PAL_STAND_ROOF
    (60, md_rgb(3, 3, 4)),  # PAL_STAND_WALL
    (61, md_rgb(7, 7, 6)),  # PAL_KERB_C
    (62, md_rgb(5, 6, 7)),  # PAL_CLOUD_SHADE
    (63, md_rgb(6, 6, 4)),  # PAL_GRAVEL_L
]


def nearest_index(rgb: tuple[int, int, int], palette: list[tuple[int, tuple[int, int, int]]]) -> int:
    r, g, b = rgb
    best_idx = palette[0][0]
    best_dist = 1 << 30
    for idx, (pr, pg, pb) in palette:
        dr = r - pr
        dg = g - pg
        db = b - pb
        dist = dr * dr + dg * dg + db * db
        if dist < best_dist:
            best_dist = dist
            best_idx = idx
            if dist == 0:
                break
    return best_idx


def load_quantized_png(
    path: Path,
    palette: list[tuple[int, tuple[int, int, int]]],
    transparent_idx: int,
    pivot_bottom_offset: int,
) -> tuple[int, int, int, int, list[int]]:
    if not path.exists():
        raise FileNotFoundError(f"Missing sprite asset: {path}")
    img = Image.open(path).convert("RGBA")
    w, h = img.size
    if w <= 0 or h <= 0 or w > 65535 or h > 255:
        raise ValueError(f"Invalid dimensions {w}x{h} for {path} (max height 255)")
    pixels: list[int] = []
    cache: dict[tuple[int, int, int], int] = {}
    for r, g, b, a in img.getdata():
        if a < 128:
            pixels.append(transparent_idx)
        else:
            key = (r, g, b)
            idx = cache.get(key)
            if idx is None:
                idx = nearest_index(key, palette)
                cache[key] = idx
            pixels.append(idx)
    pivot_x = w // 2
    pivot_y = max(0, h - pivot_bottom_offset)
    return w, h, pivot_x, pivot_y, pixels


def format_c_array(name: str, data: list[int]) -> str:
    lines = [f"static const uint8_t {name}[] = {{"]
    for i in range(0, len(data), 16):
        chunk = ", ".join(f"{v:3d}u" for v in data[i : i + 16])
        lines.append(f"    {chunk},")
    lines.append("};")
    return "\n".join(lines)


def main() -> None:
    parser = argparse.ArgumentParser(description="Compile PNG assets to static C tables.")
    parser.add_argument("--assets-dir", type=Path, default=Path("assets"))
    parser.add_argument("--out-dir", type=Path, default=Path("generated"))
    args = parser.parse_args()

    assets_dir: Path = args.assets_dir
    out_dir: Path = args.out_dir
    out_dir.mkdir(parents=True, exist_ok=True)

    c_arrays: list[str] = []
    player_entries: list[str] = []
    rival_entries: list[str] = []

    for i, pname in enumerate(PLAYER_NAMES):
        w, h, px, py, pix = load_quantized_png(
            assets_dir / "sprites/player" / f"{pname}.png",
            BIKE_KEY_PALETTE,
            transparent_idx=0,
            pivot_bottom_offset=2,
        )
        arr_name = f"s_player_px_{i}"
        c_arrays.append(format_c_array(arr_name, pix))
        player_entries.append(f"    {{ {w}u, {h}u, {px}u, {py}u, {arr_name} }},")

    for i in range(RIVAL_COUNT):
        w, h, px, py, pix = load_quantized_png(
            assets_dir / "sprites/rival" / f"lod_{i:02d}.png",
            BIKE_KEY_PALETTE,
            transparent_idx=0,
            pivot_bottom_offset=1,
        )
        arr_name = f"s_rival_px_{i}"
        c_arrays.append(format_c_array(arr_name, pix))
        rival_entries.append(f"    {{ {w}u, {h}u, {px}u, {py}u, {arr_name} }},")

    extras = [
        ("g_static_bg_clouds", assets_dir / "backgrounds/clouds.png", 0),
        ("g_static_bg_horizon", assets_dir / "backgrounds/horizon.png", 0),
        ("g_static_bg_grandstands", assets_dir / "backgrounds/grandstands.png", 0),
        ("g_static_prop_start_gantry", assets_dir / "props/start_gantry.png", 0),
        ("g_static_prop_distance_post", assets_dir / "props/distance_post.png", 0),
    ]
    extra_defs: list[str] = []
    for sym, path, piv_off in extras:
        w, h, px, py, pix = load_quantized_png(
            path,
            STATIC_CRAM_PALETTE,
            transparent_idx=255,
            pivot_bottom_offset=piv_off,
        )
        arr_name = f"s_{sym}_px"
        c_arrays.append(format_c_array(arr_name, pix))
        extra_defs.append(
            f"const RmParallaxLayer {sym} = {{ {w}u, {h}u, {arr_name} }};"
        )

    h_content = """#ifndef RM_GENERATED_STATIC_SPRITES_H
#define RM_GENERATED_STATIC_SPRITES_H

#include <stdint.h>
#include "../src/core/sprites.h"

typedef struct {
    uint16_t width;
    uint16_t height;
    const uint8_t *pixels; /* 255 = transparent, 0..63 = CRAM palette index */
} RmParallaxLayer;

extern const RmSpriteFrame g_static_player_sprites[RM_SPR_PLAYER_COUNT];
extern const RmSpriteFrame g_static_rival_sprites[RM_RIVAL_LOD_COUNT];

extern const RmParallaxLayer g_static_bg_clouds;
extern const RmParallaxLayer g_static_bg_horizon;
extern const RmParallaxLayer g_static_bg_grandstands;
extern const RmParallaxLayer g_static_prop_start_gantry;
extern const RmParallaxLayer g_static_prop_distance_post;

#endif /* RM_GENERATED_STATIC_SPRITES_H */
"""

    c_content = (
        '#include "static_sprites.h"\n\n'
        + "\n\n".join(c_arrays)
        + "\n\nconst RmSpriteFrame g_static_player_sprites[RM_SPR_PLAYER_COUNT] = {\n"
        + "\n".join(player_entries)
        + "\n};\n\nconst RmSpriteFrame g_static_rival_sprites[RM_RIVAL_LOD_COUNT] = {\n"
        + "\n".join(rival_entries)
        + "\n};\n\n"
        + "\n".join(extra_defs)
        + "\n"
    )

    (out_dir / "static_sprites.h").write_text(h_content)
    (out_dir / "static_sprites.c").write_text(c_content)
    print(f"[OK] compiled PNG assets into {out_dir / 'static_sprites.h'} and {out_dir / 'static_sprites.c'}")


if __name__ == "__main__":
    main()
