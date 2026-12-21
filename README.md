# Nexus

Juego de exploración 2D top-down. Caminás por un mapa de 400m x 400m con parque, plaza,
edificios y calles, con clima interactivo y ciclo día/noche.

Hecho en **Godot 4.3 (C#)**. Godot usa Vulkan/Metal por debajo según la plataforma — no hace
falta escribir ese código a mano para tener gráficos reales.

## Qué tiene (v1)

- Mapa de 400x400m: parque con árboles, plaza con veredas, edificios, calles de asfalto,
  postes de luz.
- Jugador que camina (WASD o flechas) y choca con los edificios.
- Clima controlable desde la interfaz (☀️ sol / ☁️ nublado / 🌧️ lluvia / ❄️ nieve), con
  partículas, oscurecimiento de pantalla y sonido propio de cada uno.
- Ciclo día/noche: el mapa se oscurece de noche, los postes de luz se prenden, y arriba se
  ve el sol o la luna según la hora.
- Sonido: 3 pisadas distintas según el piso (pasto / vereda / asfalto), viento de fondo,
  lluvia y nieve.

Todos los sonidos son generados por código (`tools/gen_audio.py`), son placeholders —
se pueden reemplazar por sonidos reales más adelante sin tocar el resto del proyecto.

## Probarlo

Abrí la carpeta con **Godot 4.3 (versión .NET/Mono)** y apretá Play. Funciona en PC para
probar antes de empaquetar para iPhone.

## Generar la IPA (sin firmar) para iPhone

El repo tiene un workflow de GitHub Actions (`.github/workflows/build-ios.yml`) que arma
una IPA **sin firmar** en una máquina Mac con Xcode (GitHub la provee gratis).

1. En GitHub: pestaña **Actions** → **Build IPA (iOS, sin firmar)** → **Run workflow**.
2. Cuando termine, descargá el artifact `Nexus-ipa-sin-firmar` (ahí está el `.ipa`).
3. Instalalo en el iPhone con **SideInstaller** (o AltStore/SideStore) — esas apps la
   firman con tu Apple ID al instalarla, por eso no hace falta firmarla acá.

**Nota:** esta es la parte más delicada del proceso (exportar a iOS sin tener un Mac a
mano para probarlo). Es normal que el primer intento tire algún error puntual en los logs
de Actions — se arregla rápido viendo qué dice el log, no significa que esté todo mal.

## Estructura

```
project.godot          configuración del proyecto
Nexus.csproj           proyecto C#
scenes/Main.tscn        escena principal (arma todo)
scripts/                lógica del juego (C#)
assets/audio/           sonidos (generados con tools/gen_audio.py)
export_presets.cfg      configuración de export a iOS
.github/workflows/      validación automática + build de IPA
```
