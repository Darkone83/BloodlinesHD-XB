# Bloodlines HD XB technical notes

[Project home](../README.md) · [Build and install](../INSTALL.md) · [Tests and diagnostics](VALIDATION.md)

All paths and commands below start at the repository root. The Xbox title ID is `0x54520027`.

## Runtime and rendering

- **Game loop.** All game logic runs inside the vertical interrupt. The main loop only stirs the random number generator, so the port skips that loop until the next interrupt.
- **Split screens.** The game rewrites its own horizontal interrupt handler in RAM. The port counts CPU cycles to place each video write on its scanline, then replays the writes while it draws.
- **Translation.** The translator covers all code that it can reach from the game's tables. An interpreter runs the handlers in RAM and any code the translator missed.
- **Renderer.** It adds the window plane, shadow and highlight, vertical scrolling in two-cell columns, and sprite table changes in mid-screen.
- **Slowdown.** The default setting doubles the CPU cycles in each frame, so the game keeps up in heavy scenes. **Original** uses the console's budget.

## Changes since r0.1.0

- **Save states.** Four slots hold the complete machine between game ticks, including both CPUs, all memory, the video chip, the FM and PSG chips, and the timing.
- **Options.** They moved from the game folder to the Xbox save area.
- **Menu music.** The menus run only the cartridge's sound driver, with the intro theme.
- **Preparation.** The translator gives the same output on Windows and Linux.
- **Title name.** The Xbox title name is now Bloodlines HD.

The renderer lifts the original per-line sprite limit to reduce flicker. The audio output is 48 kHz stereo.

## What happens during preparation

- `tools/packer.py` identifies the cartridge, encodes SXP1 pages and verifies a complete decode against the input.
- `tools/recompiler/` translates 68000 instructions into local C files, with each instruction's cycle cost. `profiles.json` holds the jump tables, entry points and patches for this game.
- `tools/prepare.py` checks the translated files against their expected fingerprint before it installs them.
- `--check` verifies the package and generated sources without translating again. MSBuild runs this check before compilation. The internal `--stage` step copies the package and artwork to the deployment folder.

## Build options

From a Visual Studio Developer Command Prompt you can also run MSBuild directly.

```bat
msbuild BloodlinesHD-XB.sln /m /t:Build /p:Configuration=Release /p:Platform=Win32
```

The release build enables 720p when the console supports it. Append `/p:BloodlinesAllow720p=0` to that command for an SD or 480p build.

The RXDK tools convert the intermediate `Release\BloodlinesHD-XB.exe` into `Release\BloodlinesHD-XB.xbe`. The build stages the XBE as `default.xbe` with the corresponding package and UI files before creating the disc image.

## Private files

| Path | Contents |
| --- | --- |
| `generated/data/` | Your SXP package |
| `generated/bloodlines/` | Translated source |
| `obj/`, `Debug/`, `Release/` | Local build products, including executables and disc images |

Keep these directories out of commits, releases and issue attachments. The repository's [ignore rules](../.gitignore) list individual public paths because a cartridge can use the same `.md` extension as a README. When you add a public source file, review its contents and add its exact path to that list.

## Optional artwork and font updates

The normal build uses the supplied assets. To replace the launcher artwork, install Pillow and provide the background and transparent logo in that order. This rewrites `images/background.rgb`, `images/logo.argb` and `images/titleimage.png`.

```sh
python3 tools/bake-art.py Background.png Logo.png
```

The Xbox build uses the checked-in [glyph atlas](../src/glyphs.inc). To regenerate it, install `freetype-py` on the PC and supply Inter Bold and Cinzel Bold in that order. The tool rewrites `src/glyphs.inc`.

```sh
python3 tools/bake-fonts.py "Inter-Bold.ttf" "Cinzel-Bold.ttf"
```
