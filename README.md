# Pocket Card Club

Offline, single-player card games for Android, with no ads, accounts, or in-app purchases:

- **Texas Hold'em**: seven computer opponents and an eight-location tour with rising buy-ins
- **Blackjack**, **Baccarat**, **Hearts**, and **Klondike Solitaire** (draw 1 or draw 3)
- One shared bankroll, per-game stats, achievements, and How to Play pages for every game

The whole app is about 0.7 MB. It is written in C as an Android NativeActivity: everything is drawn by a small software renderer and every sound is synthesized, so there is no Java code and the Android SDK is not needed to build it.

> **Disclaimer**
>
> Pocket Card Club was written entirely by Claude Opus 5.5.
> For the purpose of copyright, **metric-ambient is the author** of this software.

## Screenshots

<p align="center">
  <img src="screenshots/cardclub1.png" height="480" alt="Title screen">
  <img src="screenshots/cardclub2.png" height="480" alt="Main menu">
</p>
<p align="center">
  <img src="screenshots/cardclub3.png" width="760" alt="Texas Hold'em table">
</p>
<p align="center">
  <img src="screenshots/cardclub4.png" height="480" alt="Blackjack">
  <img src="screenshots/cardclub5.png" height="480" alt="Stats">
  <img src="screenshots/cardclub6.png" height="480" alt="Achievements">
</p>

## Building

Needs clang and lld (with the aarch64 and x86_64 targets), Python 3 with Pillow and NumPy, and a JDK (for `jarsigner`).

```sh
./build.sh                                                     # unsigned APK
KEYSTORE=/path/to/your.jks KEYSTORE_PASS=yourpassword ./build.sh   # signed APK
```

Each build goes into a new `out-<timestamp>` folder. `KEY_ALIAS` can be set too (default `holdem`). Android only installs an update over an existing copy when it is signed with the same key, so keep your keystore safe and out of the repository.

`data/fontdata.h` and `data/venues_img.h` are generated (by `tools/mkfont.py` and `tools/render_venues.py`) and are included so a normal build does not need the fonts installed. Delete them to regenerate.

## Testing on a PC

`test/host.c` runs every game engine through thousands of automatic hands and renders screenshots of each screen to `/tmp/shots`. Run a build first (it creates `build/gamedata.bin`), then from the repository folder:

```sh
clang -O2 -w -o /tmp/hosttest test/host.c -lm && /tmp/hosttest
```

## Source layout

- `src/main.c`: Android glue (window, touch input, lifecycle). `src/app.c` includes every other module.
- `src/game.c`: poker engine and computer players. `src/save.c`: bankroll, tour progress, stats, and the save file.
- `src/holdem_ui.c`, `src/blackjack.c`, `src/baccarat.c`, `src/hearts.c`, `src/solitaire.c`: the games.
- `src/menus.c`, `src/help.c`, `src/ach.c`: menus, How to Play pages, and achievements.
- `src/gfx.c`: renderer and fonts. `src/ui_core.c`: buttons, cards, and chips. `src/audio.c`: sound synthesis (AAudio).
- `tools/`: font and venue-picture generators, the APK packer (writes the binary manifest and resources by hand), a verifier, and link stubs for the Android libraries.

## License

Fonts: see `licenses/`.
