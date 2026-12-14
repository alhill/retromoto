# RetroMoto GP

Videojuego arcade de carreras de motos en 2D pseudo-3D (inspirado en **Super Hang-On** + **Super Monaco GP** + **GP500**), escrito en C11 con núcleo estrictamente portátil a **Sega Mega Drive / Genesis (SGDK)**.

## Compilación y Pruebas (Fase 1)

```bash
make test    # Valida JSON, pureza freestanding de src/core/, stub Mega Drive y tests unitarios
make         # Compila ./build/retromoto (320x224 @ 60 fps, escalado pixel-perfect)
make run     # Ejecuta el juego en PC
```

## Controles (PC)
- **Arriba / W:** Acelerar
- **Abajo / S:** Frenar
- **Izquierda / Derecha** o **A / D:** Inclinar / Girar
- **Z / Shift / Espacio:** Subir marcha (modo Manual)
- **X / Ctrl:** Bajar marcha (modo Manual)
- **T:** Alternar cambio **Automático / Manual**
- **B:** Alternar fondo **PC Animado / Clásico Mega Drive**
- **Enter / Espacio:** Empezar carrera
- **P:** Pausa | **R:** Reiniciar | **Esc:** Salir
