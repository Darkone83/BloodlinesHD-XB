"""Build private game files from your own cartridge dump. No network access."""
import argparse
import hashlib
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import sys

from packer import EXTENSIONS, SIZES, pack, read_package, read_rom
from recompiler import generate

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "generated"
GAME = "bloodlines"
PACKAGE = GAME + ".sxp"
PROFILE = json.loads((ROOT / "tools/recompiler/profiles.json").read_text(encoding="utf-8"))[GAME]
UNITS = [f"recomp_{i}.c" for i in range(PROFILE["units"])] + ["recomp_decls.h", "recomp_table.c"]
ART = {"background.rgb": 1280 * 720 * 3, "logo.argb": 640 * 328 * 4}


def plain(path):
    # Follow neither symlinks nor Windows directory junctions when publishing.
    if path.is_symlink() or (path.exists() and getattr(path.stat(), "st_file_attributes", 0) & 0x400):
        raise ValueError(f"Use a regular file or directory instead of a link: {path}")
    return path


def layout(folder, directories, files):
    plain(folder)
    if not folder.exists():
        return
    for path in folder.iterdir():
        plain(path)
        if (path.name in directories and path.is_dir()) or (path.name in files and path.is_file()):
            continue
        raise ValueError(f"Unexpected entry. Move it out of the build folder first: {path}")


def inspect_tree(folder):
    layout(folder, (GAME, "data"), ())
    layout(folder / "data", (), (PACKAGE,))
    layout(folder / GAME, (), UNITS)


def check(folder):
    inspect_tree(folder)
    package = folder / "data" / PACKAGE
    if not package.is_file():
        raise ValueError("The game isn't prepared. Run tools\\Prepare.cmd with your own dump first.")
    read_package(GAME, package)
    digest = hashlib.sha256()
    for name in sorted(UNITS):
        source = folder / GAME / name
        if not source.is_file():
            raise ValueError(f"Missing generated source {name}. Run Prepare again.")
        digest.update(name.encode("ascii") + b"\0" + source.read_bytes() + b"\0")
    if digest.hexdigest() != PROFILE["output_sha256"]:
        raise ValueError("The generated source doesn't match this version. Run Prepare again.")


def input_files(paths):
    for name in paths:
        path = Path(name).resolve(strict=True)
        if path == OUTPUT or OUTPUT in path.parents:
            raise ValueError("Keep your dump outside generated/.")
        if path.is_file():
            yield path
        elif path.is_dir():
            for item in sorted(path.iterdir()):
                if item.is_file() and item.suffix.lower() in EXTENSIONS and item.stat().st_size in (
                    SIZES[GAME], SIZES[GAME] + 512
                ):
                    yield item
        else:
            raise ValueError(f"Expected a file or directory: {path}")


def find_image(paths):
    problems = []
    for path in input_files(paths):
        try:
            return read_rom(path)[1]
        except ValueError as exc:
            problems.append(f"{path.name}: {exc}")
    raise ValueError("\n".join(problems) or "No cartridge dump found.")


def install(source, dest):
    dest.parent.mkdir(parents=True, exist_ok=True)
    if not dest.exists() or dest.read_bytes() != source.read_bytes():
        source.replace(dest)


def prepare(paths):
    inspect_tree(OUTPUT)
    image = find_image(paths)
    with TemporaryDirectory(prefix=".bloodlines-", dir=str(ROOT)) as temp:
        staging = Path(temp) / "generated"
        (staging / "data").mkdir(parents=True)
        print("Translating the game code.", flush=True)
        generate(GAME, image, staging / GAME)
        (staging / "data" / PACKAGE).write_bytes(pack(GAME, image))
        check(staging)
        # Publish only after the translation and the round trip passed.
        for name in UNITS:
            install(staging / GAME / name, OUTPUT / GAME / name)
        install(staging / "data" / PACKAGE, OUTPUT / "data" / PACKAGE)
    check(OUTPUT)


def stage(destination):
    # Restrict writes to the solution's two disposable install trees.
    dest = Path(destination).absolute()
    if dest not in [ROOT / c / "Build" / "BloodlinesHD-XB" for c in ("Debug", "Release")]:
        raise ValueError("Unexpected staging path. Use the solution's default output directory.")
    plain(dest.parent.parent)
    plain(dest.parent)
    layout(dest, ("ui", "data"), ("default.xbe",))
    layout(dest / "ui", (), ART)
    layout(dest / "data", (), (PACKAGE,))
    files = {dest / "data" / PACKAGE: (OUTPUT / "data" / PACKAGE).read_bytes()}
    for name, size in ART.items():
        data = plain(ROOT / "images" / name).read_bytes()
        if len(data) != size:
            raise ValueError(f"Restore images/{name} before building.")
        files[dest / "ui" / name] = data
    for path, data in files.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        with TemporaryDirectory(dir=str(dest.parent)) as temp:
            candidate = Path(temp) / "output"
            candidate.write_bytes(data)
            candidate.replace(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--check", action="store_true", help="verify previously prepared files")
    modes.add_argument("--stage", metavar="DEST", help="copy verified content into the RXDK output")
    parser.add_argument("inputs", nargs="*", help="your cartridge file, or a folder that contains it")
    args = parser.parse_args()
    if args.check or args.stage:
        if args.inputs:
            parser.error("Check and stage take no cartridge inputs.")
        check(OUTPUT)
        if args.stage:
            stage(args.stage)
    else:
        if not args.inputs:
            parser.error('Pass your own game file or folder, for example "D:\\Cartridges". See INSTALL.md.')
        prepare(args.inputs)
    print("Verified private game files: Castlevania Bloodlines")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, RuntimeError) as error:
        sys.exit(f"Bloodlines HD XB: {error}")
