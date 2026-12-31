# Bloodlines HD XB r0.2.0 validation

[Overview](../README.md) · [Build and install](../INSTALL.md) · [Cartridge preparation](../tools/README.md)

The default tests check the port on a PC. Playback, shell and replay checks require your own prepared game files. Use the [Xbox and xemu checklist](#xbox-and-xemu-checklist) to check a playable build on your target system.

## Running the tests

Run these commands from the repository root on Linux with Bash, Python 3.12 or later, GCC and G++. Install Capstone 5.0.6 in your Python environment first. The default run needs neither an Xbox SDK nor a cartridge dump.

```sh
python3 -m pip install -r tools/requirements.txt
bash tests/run.sh
```

To include the playback, shell and CPU tests, prepare your dump in a private working copy first.

```sh
python3 -B tools/prepare.py "/path/to/your/dump"
bash tests/run.sh --game
```

The script builds in a temporary directory and removes it on exit.

## Host results

These results cover the default run.

| Check | Result |
| --- | --- |
| [Preparation and project layout](../tests/test_tools.py) | Passed, including SXP round trips, cartridge normalization and both Win32 post-build commands. |
| [Cycle costs](../tests/cost_tests.c) | The translator and interpreter agree on 45,595 opcodes. |
| [Renderer](../tests/render_tests.c) | Window, mid-screen changes, sprite table, shadows and tilt passed. |
| [Z80](../tests/z80_tests.c) | Loop, refresh, HALT and interrupt checks passed. |
| [Audio cursor](../tests/audio_advance_tests.cpp) and [handoff](../tests/audio_handoff_tests.cpp) | Passed. All 28 handoffs returned a coherent frame without blocking the reader. |
| [Video](../tests/video_tests.cpp) | Passed 960 mode, scaling and fallback combinations. The edge shader matched the reference rules on 15,482,880 corners. |
| [Save container](../tests/save_tests.cpp) | Options and slots survived a simulated power loss at each step of a save. The tests found each changed byte and left files from newer versions alone. |

### Earlier results with game data

These results were recorded separately using prepared game files. The default test run skips all three checks.

| Check | Result |
| --- | --- |
| [Shell](../tests/shell_tests.cpp) | The real main loop passed scripted runs through menu music, options, save, load, restart and missing data. |
| [Playback](../tests/audio_stream_tests.cpp) | At simulated 50 and 60 Hz, 2,880,000 stereo sample pairs matched sequential output, with no gaps or errors. |
| [Replay](../tests/core_replay.c) | Translated and interpreted code produced the same state in all 78 rooms, for 400 ticks each. The runs cover both characters and both speeds. In each room, play from a saved state matched uninterrupted play in picture, sound and memory for 150 ticks. |

### External comparisons

The following checks ran during development and need tools that aren't in the repository.

| Check | Result |
| --- | --- |
| Intro against Genesis Plus GX | 2,093 frames with no differing pixels |
| Rooms against Genesis Plus GX | 78 rooms, 800 frames each, for both characters. About half have no differing pixels. Observed differences include random number timing, loads that finish a frame apart, and shadow or palette changes within a line. |
| Random input | About 3.4 million frames across all rooms with no fault |
| CPU time with a Pentium III model in QEMU | Median 0.95 to 1.17 ms per game tick, plus 0.53 to 0.62 ms to draw |

The timing figures don't measure frame rate on Xbox. The DirectSound and Direct3D tests use host substitutes, so they can't establish GPU time, audible continuity or a successful RXDK link.

## Capturing a stall

1. Press **Back** and open **Diagnostics**. Press **B** to clear counters, then resume. Start with chip timing off.
2. After a hitch, open Diagnostics again and press **Right** for **Stalls**. Compare the audio interval with the overlapping display frame. A slow present and a slow audio refill can happen at different times.
3. If sound dominates, press **Up** on Stalls to enable chip timing. This resets the capture. Repeat the test to separate the Z80 and bus work from mixing. Detailed timing adds extra clock reads.
4. Press and release **Start** to append a record to `D:\bloodlines-r020.log` on a writable HDD install. On disc, photograph both pages.

Report the stage, hardware or xemu version, output mode, filter and timing readings. Keep cartridge dumps, generated files and build products private.

## Xbox and xemu checklist

- Rebuild **Release | Win32**. Confirm the XBE and XISO are present, then verify **R0.2.0** in Diagnostics.
- Check the title art, both fonts and every Options row at 480i, 480p and 720p.
- Play the intro, a full stage, pause, resume and return to the title. Listen for sound breakup and check motion during scrolling.
- Visit the stages that split the screen: the flooded ruins in stage 2, the leaning tower in stage 3 and the sliced hall in stage 6.
- Compare **Removed** and **Original** slowdown in a busy scene.
- Test 4:3 and 16:9, then compare Sharp and HD Edges, including the screen borders.
- Change an option, restart, and confirm that the setting is still there.
- Listen to the menu music, then start a game and return to the title.
- Save a state in a stage, restart the console and load it from the title. Repeat from a disc image.
