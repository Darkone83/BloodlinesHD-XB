# Build and install Bloodlines HD XB

[Project home](README.md) · [Cartridge preparation](tools/README.md)

Use a local copy of the repository on your PC. Keep your original cartridges and dumps separate from the checkout. Building creates private files that contain game content, so keep the working copy out of any public or shared sync folder.

## What you need

- Windows with Visual Studio and the **Desktop development with C++** workload, including the x86 tools and Windows SDK. The solution supports the v142, v143 and v145 toolsets. **Release | Win32** is the usual configuration.
- A working [RXDK setup](https://github.com/Team-Resurgent/RXDK-VS20XX). Supply your own SDK and tools. Point `RXDK_LIBS` at the directory containing `include`, `lib` and `bin`.
- Python 3.12 with pip and the Python launcher. The tools use Capstone 5.0.6 during preparation. The Xbox needs neither Python nor Capstone.
- A dump of the [supported USA cartridge](tools/README.md#supported-dump).
- For play, an original Xbox set up to launch homebrew or a working xemu installation.

## 1. Check your PC setup

Open Command Prompt in the folder containing `BloodlinesHD-XB.sln`. If you already set `RXDK_LIBS`, check its value with `echo %RXDK_LIBS%`. To set it for the current prompt, substitute your actual RXDK path below.

```bat
set "RXDK_LIBS=C:\RXDK"
py -3 -m pip install -r tools\requirements.txt
```

Check that this directory contains `include\xtl.h`, `lib\xboxkrnl.lib` and the tools `bin\patchSubsystem.exe`, `bin\imagebld.exe`, `bin\bundler.exe` and `bin\xdvdfs.exe`. To use Visual Studio from the Start menu, set the same environment variable in Windows and reopen Visual Studio. A variable set with `set` only applies to that prompt and its child processes.

## 2. Prepare the game

Run the following commands with the path to your own dump. You can also pass the folder that contains it.

```bat
tools\Prepare.cmd "D:\Cartridges\Bloodlines.gen"
tools\Prepare.cmd --check
```

Look for **Verified private game files**. Preparation creates the local sources and the package under `generated\`. The tool never downloads anything. A checkout without verified files stops before compilation.

## 3. Build for Xbox

Run `Build-Release.cmd` for a full rebuild. For incremental builds, open `BloodlinesHD-XB.sln`, choose **Release** and **Win32**, then choose **Build Solution**. The first compile can sit at *Generating Code* while MSVC works through the translated functions.

See [build options](docs/TECHNICAL.md#build-options) for direct MSBuild commands and the 480p limit.

| Output | Use |
| --- | --- |
| `Release\Build\BloodlinesHD-XB\` | Complete HDD install with `default.xbe`, the `ui` artwork and `data\bloodlines.sxp` |
| `Release\XISO\BloodlinesHD-XB.iso` | Xbox disc image for xemu |

Check that the build succeeded before deploying. The Xbox title ID is `0x54520027`. A build includes your game code and data. Keep all outputs private, including the XBE.

## 4. Install and play

### Xbox HDD

1. Copy the **entire** `Release\Build\BloodlinesHD-XB` folder to your dashboard's games directory, for example `E:\Games\BloodlinesHD-XB`.
2. Check that `default.xbe`, `data` and `ui` sit side by side. When updating, use a fresh install folder to avoid mixing old packages with a new executable.
3. Launch `default.xbe` and choose **Start Game**. Choose **Options** to change the display and audio settings.

### Saved data

Options and save states are stored under `E:\UDATA\54520027`, in a save named **Bloodlines HD**. Reinstalling or updating the game folder doesn't affect them. Each option record and state is checked after it's written, and the previous copy stays until the new one is complete.

### xemu

Load `Release\XISO\BloodlinesHD-XB.iso` as the disc in your configured xemu installation. Restart the emulated Xbox if needed. Use the same [controller layout](README.md#controls) as on hardware.

### Display and diagnostics

The launcher tries 720p, 480p and then standard definition as supported by your dashboard and cable. If the TV crops the edges, try **Options → Screen Size → 90% Safe**. **HD Edges** falls back to **Sharp** if the extra render targets or shader are unavailable.

If the game stutters, follow the [diagnostics guide](docs/VALIDATION.md#capturing-a-stall) to record what happened.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| Python or Capstone missing | Run `py -3 --version` and install the pinned requirements with that interpreter. If you only have `python`, substitute `python` for `py -3`. |
| The game isn't prepared, or a generated file is missing | Run Prepare with your own supported dump, then run `tools\Prepare.cmd --check` again. |
| Unsupported dump | Check the [supported revision](tools/README.md#supported-dump). Renaming a file doesn't change its contents. |
| Only an EXE appeared | Read the first failing RXDK post-build step. Check the environment variable, Win32 configuration and all four tools under `bin`. |
| Unexpected entry in the build folder | Move unrelated files out of the named output directory. The build stops if the disc packer would pick up an unrecognized file. |
| Game data missing or invalid on Xbox | Rebuild and deploy the entire matching folder. |

For bug reports, leave out the contents of `generated`, `obj`, `Release` and `Debug`. Never attach a ROM, package, compiled executable or disc image.
