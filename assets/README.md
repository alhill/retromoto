# Guía de edición de sprites y fondos (`assets/`)

Todos los archivos `.png` de esta carpeta se compilan automáticamente a C al ejecutar `make` (mediante `tools/compile_sprites.py`).  
Puedes editarlos con **Aseprite, GIMP, Photoshop, Piskel** o cualquier editor que soporte transparencia (canal alfa).

---

## 1. Moto + Piloto (`assets/sprites/player/` y `assets/sprites/rival/`)

- **Jugador (`assets/sprites/player/`):** 12 frames (`64x68` px por defecto, aunque puedes cambiar el tamaño si lo necesitas; el pivote se centra abajo automáticamente):
  - `straight_0.png`, `straight_1.png` (recta, dos fases de rueda)
  - `lean_1.png`, `lean_1_b.png` (inclinación suave, se espeja a izquierda/derecha)
  - `lean_2.png`, `lean_2_b.png` (inclinación media)
  - `lean_3.png`, `lean_3_b.png` (inclinación máxima / rodilla al suelo)
  - `bump.png` (destello al chocar)
  - `crash_0.png`, `crash_1.png`, `crash_2.png` (animación de caída)
- **Rivales (`assets/sprites/rival/`):** 10 tamaños pre-escalados (`lod_00.png` `6x8` hasta `lod_09.png` `52x58`) para los distintos niveles de distancia.

### Colores clave para mantener las liveries configurables
El compilador mapea cada píxel no transparente al color más cercano de esta paleta de 7 índices:

| Índice | Color de referencia | Qué representa en el juego |
|---|---|---|
| `0` | Transparente (alfa < 128) | Fondo transparente |
| `1` | `#000000` (Negro) | Contorno, interior de rueda, botas |
| `2` | `#494949` (Gris oscuro) | Goma del neumático, sombras |
| `3` | `#B6B6B6` (Plata) | Basculante, escape, horquilla |
| `4` | `#FFFFFF` (Blanco) | Mono, casco, dorsales |
| `5` | `#FF2424` (Rojo vivo) | **Color primario del equipo** (cambia según piloto/livery) |
| `6` | `#B60000` (Rojo oscuro) | **Sombra / franja del carenado** (cambia según piloto/livery) |
| `7` | `#00DBFF` (Cian) | **Visera / cúpula / acento** (cambia según piloto/livery) |

> **Consejo:** Usa los colores `#FF2424`, `#B60000` y `#00DBFF` allí donde quieras que la moto adopte los colores de Ducati, Aprilia, Yamaha, etc.

---

## 2. Fondos Parallax (`assets/backgrounds/`)

Son tiras horizontales que hacen **bucle infinito** (el borde derecho continúa en el izquierdo):

- `clouds.png` (`256x28` px): Capa de nubes con fondo transparente sobre el cielo (modo PC Animated). Se mueve a `scroll / 4` + deriva lenta.
- `horizon.png` (`256x40` px): Línea del horizonte / montañas lejanas y cercanas, apoyada sobre la línea del horizonte. Se mueve a `scroll / 3`.
- `grandstands.png` (`256x24` px): Gradas, público, carteles de sponsor y árboles/vallas al borde de pista. Se mueve a `scroll`.

Puedes hacer estas tiras más anchas (por ejemplo `512` px) o más altas si quieres más variedad antes de que se repitan.

---

## 3. Objetos de pista (`assets/props/`)

- `start_gantry.png` (`96x36` px): Puente/arco de salida y meta con el semáforo.
- `distance_post.png` (`8x20` px): Postes/carteles de referencia de frenada al borde de la pista.

Los píxeles de fondos y props se cuantizan automáticamente al color más cercano de la paleta estática de Mega Drive (64 colores), ignorando los bancos dinámicos de los pilotos para que nunca cambien de color al cambiar de equipo.
