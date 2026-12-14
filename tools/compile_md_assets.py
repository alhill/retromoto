#!/usr/bin/env python3
"""Compile PNG assets and procedural road tiles into Mega Drive VDP 4bpp C arrays."""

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

# Key palette for bike + rider sprites (indices 0..7 in PAL1/PAL2)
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


# PAL0: Sky, clouds, mountains (0..7) + Road/grass/kerbs (8..15)
PAL0_BG_ROAD = [
    (0, md_rgb(0, 1, 5)),   # Sky top / transparent
    (1, md_rgb(0, 2, 6)),   # Sky mid
    (2, md_rgb(2, 5, 7)),   # Sky low
    (3, md_rgb(7, 7, 7)),   # Cloud bright
    (4, md_rgb(5, 6, 7)),   # Cloud shade
    (5, md_rgb(3, 4, 5)),   # Mountain far
    (6, md_rgb(2, 3, 4)),   # Mountain near
    (7, md_rgb(1, 1, 2)),   # Dark / city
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


def quantize_image(
    img: Image.Image,
    palette: list[tuple[int, tuple[int, int, int]]],
    transparent_idx: int,
) -> list[int]:
    w, h = img.size
    rgba = img.convert("RGBA")
    out: list[int] = [transparent_idx] * (w * h)
    px = rgba.load()
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a < 128:
                out[y * w + x] = transparent_idx
            else:
                out[y * w + x] = nearest_index((r, g, b), palette)
    return out


def encode_tile_4bpp(pixels: list[int], stride: int, tx: int, ty: int) -> tuple[int, ...]:
    """Encode an 8x8 tile at (tx*8, ty*8) into 8 uint32_t words (big-endian 4bpp)."""
    words: list[int] = []
    x0 = tx * 8
    y0 = ty * 8
    for row in range(8):
        w = 0
        base = (y0 + row) * stride + x0
        for col in range(8):
            c = pixels[base + col] & 0x0F
            w = (w << 4) | c
        words.append(w)
    return tuple(words)


def encode_sprite_col_major(pixels: list[int], width: int, height: int) -> list[tuple[int, ...]]:
    """Encode a sprite (dimensions multiple of 8) in Mega Drive column-major tile order."""
    tw = width // 8
    th = height // 8
    tiles: list[tuple[int, ...]] = []
    for tx in range(tw):
        for ty in range(th):
            tiles.append(encode_tile_4bpp(pixels, width, tx, ty))
    return tiles


def crop_or_pad(
    pixels: list[int],
    src_w: int,
    src_h: int,
    dst_w: int,
    dst_h: int,
    transparent_idx: int = 0,
) -> list[int]:
    """Bottom-align and horizontally center source pixels into dst_w x dst_h."""
    out = [transparent_idx] * (dst_w * dst_h)
    ox = (dst_w - src_w) // 2
    oy = dst_h - src_h
    for y in range(dst_h):
        sy = y - oy
        if sy < 0 or sy >= src_h:
            continue
        for x in range(dst_w):
            sx = x - ox
            if sx < 0 or sx >= src_w:
                continue
            out[y * dst_w + x] = pixels[sy * src_w + sx]
    return out


def build_road_tiles_and_maps() -> tuple[list[tuple[int, ...]], list[int], list[int]]:
    """Pre-render 512x112 (64x14 tiles) Stripe A & B perspective road canvases and deduplicate 4bpp tiles."""
    w = 512
    h = 112
    tw = w // 8
    th = h // 8

    tile_dict: dict[tuple[int, ...], int] = {}
    tiles: list[tuple[int, ...]] = []

    def add_tile(t: tuple[int, ...]) -> int:
        if t not in tile_dict:
            tile_dict[t] = len(tiles)
            tiles.append(t)
        return tile_dict[t]

    # Tile 0: solid transparent (0)
    add_tile(tuple([0] * 8))

    def render_canvas(is_b: bool) -> list[int]:
        px = [0] * (w * h)
        grass = 9 if is_b else 8
        road = 11 if is_b else 10
        kerb = 13 if is_b else 12
        for dy in range(h):
            # Smooth 1-pixel perspective width from horizon (dy=0) to bottom (dy=111)
            half_w = 12 + (dy * 136) // (h - 1)
            kerb_w = 2 + (dy * 14) // (h - 1)
            line_w = 1 if dy < 40 else (2 if dy < 80 else 3)
            row_off = dy * w
            for x in range(w):
                dx = abs(x - 256)
                if dx < half_w:
                    if not is_b and dx < line_w:
                        px[row_off + x] = 14
                    else:
                        px[row_off + x] = road
                elif dx < half_w + kerb_w:
                    px[row_off + x] = kerb
                else:
                    px[row_off + x] = grass
        return px

    px_a = render_canvas(False)
    px_b = render_canvas(True)

    # Pre-bake VDP tile base (TILE_USER_INDEX = 16, PAL0, priority=0) so ROM rows can DMA directly
    vdp_road_base = 16
    map_a: list[int] = []
    map_b: list[int] = []
    for ty in range(th):
        for tx in range(tw):
            map_a.append(vdp_road_base + add_tile(encode_tile_4bpp(px_a, w, tx, ty)))
            map_b.append(vdp_road_base + add_tile(encode_tile_4bpp(px_b, w, tx, ty)))

    return tiles, map_a, map_b


def build_bg_tiles_and_maps(assets_dir: Path) -> tuple[list[tuple[int, ...]], list[int], list[int], int, int]:
    """Quantize clouds.png and horizon.png into deduplicated 4bpp tiles + tilemaps."""
    tile_dict: dict[tuple[int, ...], int] = {}
    tiles: list[tuple[int, ...]] = []

    def add_tile(t: tuple[int, ...]) -> int:
        if t not in tile_dict:
            tile_dict[t] = len(tiles)
            tiles.append(t)
        return tile_dict[t]

    # Tile 0 = solid sky top (0)
    add_tile(tuple([0] * 8))

    def process_bg(path: Path, target_h: int) -> tuple[list[int], int]:
        img = Image.open(path)
        w, h = img.size
        px = quantize_image(img, PAL0_BG_ROAD, 0)
        # Pad or crop to target_h (multiple of 8)
        padded = crop_or_pad(px, w, h, w, target_h, 0)
        tw = w // 8
        th = target_h // 8
        tmap: list[int] = []
        for ty in range(th):
            for tx in range(tw):
                t = encode_tile_4bpp(padded, w, tx, ty)
                tmap.append(add_tile(t))
        return tmap, th

    clouds_map, clouds_rows = process_bg(assets_dir / "backgrounds" / "clouds.png", 32)
    horizon_map, horizon_rows = process_bg(assets_dir / "backgrounds" / "horizon.png", 40)
    return tiles, clouds_map, horizon_map, clouds_rows, horizon_rows


def format_tile_array(name: str, tiles: list[tuple[int, ...]]) -> str:
    lines = [f"const uint32_t {name}[{len(tiles)} * 8] = {{"]
    for i, t in enumerate(tiles):
        words = ", ".join(f"0x{w:08X}u" for w in t)
        comma = "," if i + 1 < len(tiles) else ""
        lines.append(f"    {words}{comma}")
    lines.append("};")
    return "\n".join(lines)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--assets-dir", type=Path, default=Path("assets"))
    parser.add_argument("--out-dir", type=Path, default=Path("generated"))
    args = parser.parse_args()

    args.out_dir.mkdir(parents=True, exist_ok=True)

    # 1. Player sprites: 12 frames x 64x64 (4 blocks of 32x32 = 64 tiles per frame)
    player_tiles: list[tuple[int, ...]] = []
    for name in PLAYER_NAMES:
        img = Image.open(args.assets_dir / "sprites" / "player" / f"{name}.png")
        w, h = img.size
        px = quantize_image(img, BIKE_KEY_PALETTE, 0)
        px64 = crop_or_pad(px, w, h, 64, 64, 0)
        # Split into 4 32x32 blocks: TL, BL, TR, BR (column-major per 32x32 HW sprite)
        for bx in (0, 32):
            for by in (0, 32):
                block = [0] * (32 * 32)
                for y in range(32):
                    for x in range(32):
                        block[y * 32 + x] = px64[(by + y) * 64 + (bx + x)]
                player_tiles.extend(encode_sprite_col_major(block, 32, 32))

    # 2. Rival LOD sprites (lod_00..09)
    # Cap each rival LOD at <= 32x32 (1 HW sprite) for lod_00..06, and resize lod_07..09
    # to 32x32 max? Better: keep lod_00..06 as 1 HW sprite (<=32x32) and resize lod_07..09 to 32x32?
    # Wait: 32x32 is already 1 HW sprite, or we can support 2x2 HW sprites for lod_07..09.
    # For clean 60fps VDP sprite budget with 8 rivals, 1 HW sprite per rival (max 32x32)
    # uses at most 8 sprites for rivals + 4 for player = 12 sprites total!
    # Wait: let's keep lod_00..05 at native size rounded to 8, and lod_06..09 scaled cleanly to 32x32
    # or 32x32 (4x4 tiles). Let's check: lod_05 is 26x31, lod_06 is 32x38.
    # Actually, 1 HW sprite of 32x32 for lod_05..09? No, if lod_06..09 are all 32x32 they wouldn't grow!
    # So let's support 1x1..4x4 tiles for lod_00..05, and 1x2 (32x48) or 2x2 (48x48 / 64x64) for lod_06..09
    # by splitting into 32x32-capped HW sprite blocks!
    rival_tiles: list[tuple[int, ...]] = []
    rival_meta: list[tuple[int, int, int, int, int]] = []  # (tile_off, tw, th, px_w, px_h)
    for i in range(RIVAL_COUNT):
        img = Image.open(args.assets_dir / "sprites" / "rival" / f"lod_{i:02d}.png")
        w, h = img.size
        # Cap at 32x32 for single-sprite simplicity if <= 32, else 32x48 or 48x48?
        # Let's check: if we cap at 32x32 for single HW sprite vs 2x2.
        # Single 32x32 max would flatten lod_06..09. Let's round up to multiple of 8, max 64x64:
        tw = min(8, (w + 7) // 8)
        th = min(8, (h + 7) // 8)
        pw = tw * 8
        ph = th * 8
        px = quantize_image(img, BIKE_KEY_PALETTE, 0)
        padded = crop_or_pad(px, w, h, pw, ph, 0)
        off = len(rival_tiles)
        # Store in 32x32-max chunks (left/right, top/bottom) so each HW sprite block is contiguous
        for bx in range(0, tw, 4):
            bw = min(4, tw - bx)
            for by in range(0, th, 4):
                bh = min(4, th - by)
                for tx in range(bx, bx + bw):
                    for ty in range(by, by + bh):
                        rival_tiles.append(encode_tile_4bpp(padded, pw, tx, ty))
        rival_meta.append((off, tw, th, w, h))

    # 3. Road & Parallax BG tiles
    road_tiles, road_map_a, road_map_b = build_road_tiles_and_maps()
    bg_tiles, clouds_map, horizon_map, clouds_rows, horizon_rows = build_bg_tiles_and_maps(args.assets_dir)

    # Write header
    h_content = f"""#ifndef RM_GENERATED_MD_ASSETS_H
#define RM_GENERATED_MD_ASSETS_H

#ifndef RM_HAS_SGDK_TYPES
#include <stdint.h>
#endif

#define MD_PLAYER_FRAME_COUNT {len(PLAYER_NAMES)}
#define MD_PLAYER_TILES_PER_FRAME 64
#define MD_RIVAL_LOD_COUNT {RIVAL_COUNT}
#define MD_RIVAL_TOTAL_TILES {len(rival_tiles)}
#define MD_ROAD_TILE_COUNT {len(road_tiles)}
#define MD_ROAD_MAP_COLS 64
#define MD_ROAD_MAP_ROWS 14
#define MD_BG_TILE_COUNT {len(bg_tiles)}
#define MD_BG_MAP_COLS 32
#define MD_CLOUDS_ROWS {clouds_rows}
#define MD_HORIZON_ROWS {horizon_rows}

typedef struct {{
    uint16_t tile_offset;
    uint8_t tw;
    uint8_t th;
    uint8_t px_w;
    uint8_t px_h;
}} MdRivalLodMeta;

extern const uint32_t g_md_player_tiles[MD_PLAYER_FRAME_COUNT * MD_PLAYER_TILES_PER_FRAME * 8];
extern const uint32_t g_md_rival_tiles[MD_RIVAL_TOTAL_TILES * 8];
extern const MdRivalLodMeta g_md_rival_lods[MD_RIVAL_LOD_COUNT];
extern const uint32_t g_md_road_tiles[MD_ROAD_TILE_COUNT * 8];
extern const uint16_t g_md_road_map_a[MD_ROAD_MAP_COLS * MD_ROAD_MAP_ROWS];
extern const uint16_t g_md_road_map_b[MD_ROAD_MAP_COLS * MD_ROAD_MAP_ROWS];
extern const uint32_t g_md_bg_tiles[MD_BG_TILE_COUNT * 8];
extern const uint16_t g_md_clouds_map[MD_BG_MAP_COLS * MD_CLOUDS_ROWS];
extern const uint16_t g_md_horizon_map[MD_BG_MAP_COLS * MD_HORIZON_ROWS];

#endif /* RM_GENERATED_MD_ASSETS_H */
"""
    (args.out_dir / "md_assets.h").write_text(h_content, encoding="utf-8")

    # Write C source
    meta_lines = []
    for off, tw, th, pw, ph in rival_meta:
        meta_lines.append(f"    {{ {off}u, {tw}u, {th}u, {pw}u, {ph}u }},")

    def format_u16_map(name: str, vals: list[int]) -> str:
        items = ", ".join(f"{v}u" for v in vals)
        return f"const uint16_t {name}[{len(vals)}] = {{ {items} }};"

    c_parts = [
        '#include "md_assets.h"',
        "",
        format_tile_array("g_md_player_tiles", player_tiles),
        "",
        format_tile_array("g_md_rival_tiles", rival_tiles),
        "",
        "const MdRivalLodMeta g_md_rival_lods[MD_RIVAL_LOD_COUNT] = {",
        *meta_lines,
        "};",
        "",
        format_tile_array("g_md_road_tiles", road_tiles),
        "",
        format_u16_map("g_md_road_map_a", road_map_a),
        "",
        format_u16_map("g_md_road_map_b", road_map_b),
        "",
        format_tile_array("g_md_bg_tiles", bg_tiles),
        "",
        format_u16_map("g_md_clouds_map", clouds_map),
        "",
        format_u16_map("g_md_horizon_map", horizon_map),
        "",
    ]
    (args.out_dir / "md_assets.c").write_text("\n".join(c_parts), encoding="utf-8")
    print(
        f"[OK] Generated md_assets: player={len(player_tiles)} tiles, "
        f"rival={len(rival_tiles)} tiles, road={len(road_tiles)} tiles, bg={len(bg_tiles)} tiles"
    )


if __name__ == "__main__":
    main()
