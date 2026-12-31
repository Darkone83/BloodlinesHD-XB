# Bloodlines HD XB

**r0.2.0 · Original Xbox · 64 MB target**

Play **Castlevania: Bloodlines** on the original Xbox with up to 720p output, four save slots and a choice of original or reduced slowdown. The game keeps its original playfield, and you can choose how the pixels look on your display.

![Bloodlines HD XB title screen](images/launcher.png)

## Get started

**This is a source release.** You’ll need your own [USA cartridge dump](tools/README.md), a Windows PC with Visual Studio, RXDK and Python 3.12, and an Xbox that runs homebrew or a configured copy of xemu. The game data and playable build are excluded.

Follow the [setup and installation guide](INSTALL.md) if this is your first build. Once your PC is set up, open Command Prompt in the folder containing the solution and substitute your cartridge path below.

```bat
py -3 -m pip install -r tools\requirements.txt
tools\Prepare.cmd "D:\Cartridges\Bloodlines.gen"
Build-Release.cmd
```

- **Xbox** — Copy the entire `Release\Build\BloodlinesHD-XB` folder to your games directory and launch `default.xbe`.
- **xemu** — Load `Release\XISO\BloodlinesHD-XB.iso` as a disc.

## Playing the game

Press **Y** at the title screen to open Options. For the original picture shape, choose **4:3**. Widescreen stretches the picture. Try **90% Safe** if your TV cuts off the edges.

- **Picture** — Choose HD Edges, Sharp, Smooth or Pixels. The launcher follows the video modes enabled on your Xbox.
- **Speed** — Slowdown is set to **Removed** by default. Choose **Original** for the original timing in busy scenes.
- **Sound** — Enjoy stereo audio and the game’s intro theme in the menus.
- **Saves** — Tap **Back** during play to save or load. Each slot shows the stage, character and time. Options and states stay in the Xbox save area, even when playing from a disc image.

## Controls

| Where | Controls |
| --- | --- |
| Title | The D-pad or left stick selects. A or Start confirms. Y opens Options. |
| In game | The D-pad or left stick moves. A jumps. X or RT attacks. B, Y or LT uses an item. Start pauses the game. |
| Pause menu | Tap Back for Resume, Save State, Load State, Options, Diagnostics or Return to Title. B resumes. |
| Save states | Up and down select a slot. A saves or loads. To replace a state, press A twice. B returns. |
| Options | Up and down select a row. A, left and right change it. B returns. |
| Diagnostics | Left and right switch between Stats and Stalls. Y tests stereo and rumble. B clears timings. Back returns to the pause menu. |
| Dashboard | Hold Back and Start together for about a second. |

These buttons match the game's default layout. If you change the layout in the game's own options, the Xbox buttons follow it.

Returning to the title ends the current game. Save a state first if you want to continue later.

## Help and project details

[Installation troubleshooting](INSTALL.md#troubleshooting) · [Technical notes](docs/TECHNICAL.md) · [Testing and diagnostics](docs/VALIDATION.md)

## Credits

- [Icedomega13 and contributors](https://github.com/Icedomega13/StrikeHDCollection/tree/3ae09922811675ebad07696de2efdb32a31119c8) built StrikeHDCollection, the foundation for the runtime and recompiler.
- [PokeRBXB](https://github.com/Darkone83/PokeRBXB) supplied the design of the save container.
- Strike HD XB supplied the Xbox shell, audio worker and scaler. It draws on [PokeRBXB](https://github.com/Darkone83/PokeRBXB), [DarkDash](https://github.com/Darkone83/DarkDash) and [EOS](https://github.com/Darkone83/EOS). Thanks to [Team Resurgent](https://github.com/Team-Resurgent/RXDK-VS20XX) for RXDK.
- HD Edges uses Andrea Mazzoleni's [Scale2x rules](https://www.scale2x.it/algorithm) on the NV2A.
- The menus use [Inter](licenses/inter-OFL.txt) and [Cinzel](licenses/cinzel-OFL.txt).

## License

The Xbox port is released under [GPL v3](LICENSE). The repository retains the upstream notices for [StrikeHDCollection](licenses/strike-MIT.txt), [Z80](licenses/z80-MIT.txt), [ymfm](licenses/ymfm-BSD.txt) and both fonts. Castlevania belongs to its owner. The source license grants no rights to the game, its name or its assets.

<p align="center"><a href="https://github.com/Darkone83"><img src="images/darkone83.webp" alt="Darkone83" width="280"></a></p>
