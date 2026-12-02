# FLAPPY BIRD - Retro Qt Edition (v2.7)

Pure **Qt Creator C++17 (Qt Widgets + QPainter + Qt Network + Qt Multimedia)** implementation — no Java or Kotlin source code.

## Project Structure

- `FlappyBird.pro` / `CMakeLists.txt`: Qt Creator project files (Desktop & Qt for Android).
- `src/`: Complete C++17 source code:
  - `main.cpp`: Application entry point & lifecycle.
  - `gamewidget.h` / `gamewidget.cpp`: Core game loop, physics, input, persistence, world & HUD rendering.
  - `gamewidget_screens.cpp`: All menus, shop, stages, stats/trophies, high scores, options, levels map, profile keyboard, tutorials, credits.
  - `gamewidget_lan.cpp`: LAN multiplayer, cinema lobby, host/join/client lobbies, spectating, emotes, rematch system.
  - `lannetwork.h` / `lannetwork.cpp`: Non-blocking TCP JSON transport + UDP room discovery + 4-letter team codes.
  - `stages.h` / `stages.cpp`: Procedural Green Jungle, Neon Night, and Desert Ruins stages.
  - `sprites.h` / `sprites.cpp`: Pixel-art birds, 9 hats, 6 trails, coins, trophies.
  - `weather.h` / `weather.cpp`: Rain, Wind, and Storm + lightning & thunder.
  - `audio.h` / `audio.cpp`: Procedural chiptune SFX & music loop synthesizer.
  - `ui.h` / `ui.cpp`, `pixelfont.h` / `pixelfont.cpp`, `gem.h` / `gem.cpp`: Immediate-mode arcade UI, 5x7 bitmap font, vector gem icon.
  - `gamesettings.h` / `gamesettings.cpp`: Tunable physics/match presets & 10-level definitions.
- `assets/` & `resources.qrc`: Embedded loading splash resource.
- `android/`: Qt for Android packaging metadata (`AndroidManifest.xml`, app icons, `strings.xml`) — zero Java/Kotlin code.

## Build in Qt Creator (Desktop)

1. Open `FlappyBird.pro` or `CMakeLists.txt` in **Qt Creator** (Qt 6 recommended).
2. Select a Desktop kit and click **Run** (or from terminal: `qmake6 FlappyBird.pro && make -j4`).

## Build Android APK in Qt Creator

1. In Qt Creator, select a **Qt 6 for Android** kit (requires Android SDK + NDK + Qt for Android installed via the Qt Maintenance Tool).
2. Build & Run (or build target `apk`), or push to GitHub to build via `.github/workflows/android.yml`.

## Controls (Desktop)

- **Mouse / Touch**: Click/tap to flap, drag lists/carousels to scroll, mouse wheel to scroll.
- **Keyboard**: `Space` / `Up` / `W` to flap, `P` to pause, `Esc` / `Back` to go back, `F11` for fullscreen, `1`–`5` for emotes in LAN matches, direct typing in Profile & Join Team Code screens.
