# RetroMoto GP — Reglas de paridad PC / Sega Mega Drive

Este proyecto mantiene dos objetivos en paralelo sobre un mismo núcleo de juego (`src/core/`):
- **PC (`make`)**: SDL2 / framebuffer software 320×224 (`render.c`, `menu_render.c`).
- **Sega Mega Drive (`make megadrive`)**: SGDK + VDP nativo (`src/platform/megadrive/`).

## 1. Reglas obligatorias para `src/core/`
- **C11 freestanding puro**: prohibido usar `float`, `double`, `malloc`/`free`, `<stdio.h>`, `<stdlib.h>`, `<string.h>` o `<math.h>`.
- **Sin aritmética de 64 bits en bucles calientes**: evitar `int64_t` / `__muldi3` / `__divdi3` en funciones llamadas por frame o por piloto; en `RM_SGDK_BUILD`, `fx_mul`, `fx_div` y `fx_sqrt` usan rutas de 16/32 bits nativas del 68000.
- **Datos estáticos en ROM**: cualquier nuevo circuito, moto, piloto o sprite debe compilarse también en `generated/` (`tools/compile_data.py`, `tools/compile_md_assets.py`). En Mega Drive (`RM_STATIC_TRACK_ROM`) las definiciones se leen directamente desde ROM sin copiarlas a RAM.
- **No acoplar `src/core/` al renderizador software**: las llamadas a `render.h` / `menu_render.h` deben permanecer protegidas con `#ifndef RM_NO_SOFT_RENDER`.

## 2. Límites reales de Mega Drive (avisar siempre antes de implementar)
Si una nueva funcionalidad o cambio pedido por el usuario choca con alguno de estos límites físicos del hardware, **avisar explícitamente antes de implementarlo o recortarlo**:
- **Work RAM (68000):** 64 KB totales (`data + bss` debe mantenerse por debajo de ~48 KB). Prohibido añadir framebuffers completos o pools grandes en RAM.
- **VRAM (VDP):** 64 KB totales (~1.200 tiles útiles tras planos, Window, HScroll y SAT).
- **Paletas (CRAM):** 4 bancos × 16 colores (9 bits `0x0BGR`, índice 0 transparente).
- **Sprites hardware:** Máximo 80 sprites en pantalla (20 por scanline, máximo 32×32 px por sprite hardware).
- **CPU:** Motorola 68000 a 7,67 MHz (sin FPU ni multiplicación/división de 64 bits por hardware). Usar `DMA_QUEUE` para transferencias al VDP en VBlank y `HInt`/`HScroll`/`VScroll` para efectos por línea.
- **Guardado (SRAM):** No asumir sistema de ficheros ni savegames de PC en Mega Drive salvo que se implemente SRAM explícita de cartucho.

## 3. Puertas de verificación antes de dar por bueno un cambio
Siempre que se modifique lógica de juego, datos o assets, comprobar ambos mundos:
1. `make check-core-purity`
2. `make check-megadrive`
3. `make` (compilación PC sin warnings)
4. `make megadrive` (compilación ROM Mega Drive sin warnings y `m68k-elf-size build/megadrive/rom.out` con `data + bss < 48 KB`)
