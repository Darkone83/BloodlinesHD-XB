# Prepare your cartridge

[Project home](../README.md) · [Build and install](../INSTALL.md)

Use a private working copy and supply your own cartridge dump. The tool reads only the files or directories you name. After you install the Python dependency, preparation runs offline.

## Supported dump

The identifiers refer to raw cartridge bytes, after the tool removes any copier header or interleaving.

| Game | Region | Bytes | SHA-1 |
| --- | --- | ---: | --- |
| Castlevania: Bloodlines | USA | 1,048,576 | `4809cf80ced70e77bc7479bb652a9d9fe22ce7e6` |

The European and Japanese releases aren't supported. Their code sits at different addresses.

Use an unpacked file. The tool recognizes raw dumps, an optional 512-byte copier header and interleaved SMD banks. Your input file stays unchanged.

Folder input checks the top level for `.bin`, `.gen`, `.md`, `.rom` and `.smd` files that match the cartridge size, and uses the first supported dump it finds.

## Commands

From the solution folder in Command Prompt, install the pinned decoder once.

```bat
py -3 -m pip install -r tools\requirements.txt
```

Prepare your dump, then check the result. You can also drop the file onto `tools\Prepare.cmd`.

```bat
tools\Prepare.cmd "D:\Cartridges\Bloodlines.gen"
tools\Prepare.cmd --check
```

On another platform, run `python3 -B tools/prepare.py` with the same arguments. To build the Xbox executable, you need the Windows toolchain in the [installation guide](../INSTALL.md).

## Check the result

Look for **Verified private game files**. You can now [build for Xbox](../INSTALL.md#3-build-for-xbox).

If preparation fails, extract the file from its archive and check the region. Try passing the file directly instead of a folder. If the verification step fails, run preparation again with the original dump.

Keep the files in `generated/` private. For details on what the tools create, see the [technical notes](../docs/TECHNICAL.md).
