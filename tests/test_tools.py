"""Host tests for a clean checkout. The cartridge fixtures are synthetic."""
import hashlib
import struct
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import packer
import prepare


class Tests(unittest.TestCase):
    def test_not_prepared(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            with self.assertRaisesRegex(ValueError, "isn't prepared"):
                prepare.check(folder)
            with self.assertRaises(ValueError):
                prepare.stage(folder)
            self.assertEqual(list(folder.iterdir()), [])

    def test_input_filter(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder / "README.md").write_text("Plain Markdown")
            (folder / "small.bin").write_bytes(b"missing bytes")
            bad = folder / "unsupported.bin"
            bad.write_bytes(bytes(packer.SIZES["bloodlines"]))
            self.assertEqual(list(prepare.input_files([folder])), [bad])
            with self.assertRaisesRegex(ValueError, "unsupported.bin"):
                prepare.find_image([folder])

    def test_normalization_and_packaging(self):
        # Only this test process accepts the fake digest. Leave real profiles alone.
        game = "bloodlines"
        image = bytes(range(256)) * (packer.SIZES[game] // 256)
        smd = bytearray(512)
        for offset in range(0, len(image), 16384):
            bank = image[offset:offset+16384]
            smd.extend(bank[1::2] + bank[::2])
        with self.assertRaises(ValueError):
            packer.normalize(image)
        with patch.dict(packer.SHA1, {game: hashlib.sha1(image).hexdigest()}):
            for data in (image, bytes(512) + image, bytes(smd), bytes(smd[512:])):
                self.assertEqual(packer.normalize(data), (game, image))
            encoded = packer.pack(game, image)
            self.assertEqual(packer.unpack(game, encoded), image)
            with self.assertRaises(ValueError):
                packer.unpack("desert", encoded)
            for invalid in (encoded[:-1], encoded + b"!", encoded[:64] + bytes(2) + encoded[66:],
                            encoded[:67] + bytes([encoded[67] ^ 1]) + encoded[68:]):
                with self.assertRaises(ValueError):
                    packer.unpack(game, invalid)

    def test_metadata(self):
        runtime = (ROOT / "src/core/sxp.c").read_text()
        self.assertEqual(prepare.PROFILE["sha1"], packer.SHA1["bloodlines"])
        self.assertIn(prepare.PROFILE["sha1"], runtime)
        self.assertRegex(prepare.PROFILE["output_sha256"], r"^[0-9a-f]{64}$")
        for name, size in prepare.ART.items():
            self.assertEqual((ROOT / "images" / name).stat().st_size, size)

    def test_project(self):
        project = ET.parse(ROOT / "BloodlinesHD-XB.vcxproj")
        ns = {"m": "http://schemas.microsoft.com/developer/msbuild/2003"}
        generated = {ROOT / "generated/bloodlines" / name for name in prepare.UNITS}
        for tag, ext in (("ClCompile", {".c", ".cpp"}), ("ClInclude", {".h", ".ipp"})):
            actual = [ROOT / n.attrib["Include"].replace("\\", "/") for n in
                      project.findall(f".//m:{tag}[@Include]", ns)]
            expected = [p for p in (ROOT / "src").rglob("*") if p.suffix in ext]
            expected.extend(p for p in generated if p.suffix in ext)
            self.assertCountEqual(actual, expected)
        configs = project.findall(".//m:ProjectConfiguration", ns)
        self.assertEqual({i.attrib["Include"] for i in configs}, {"Debug|Win32", "Release|Win32"})
        self.assertEqual(project.find(".//m:BloodlinesAllow720p", ns).text, "1")
        self.assertIn(project.find(".//m:ProjectGuid", ns).text,
                      (ROOT / "BloodlinesHD-XB.sln").read_text())


    def test_xbox_postbuild(self):
        # Exercise each configuration independently. Rebuild must use the
        # C++ PostBuildEvent, including during a normal Visual Studio build.
        project = ET.parse(ROOT / "BloodlinesHD-XB.vcxproj")
        ns = {"m": "http://schemas.microsoft.com/developer/msbuild/2003"}
        for cfg in ("Debug", "Release"):
            with self.subTest(configuration=cfg):
                group = next(g for g in project.findall("m:ItemDefinitionGroup", ns)
                             if f"'{cfg}|Win32'" in g.get("Condition", ""))
                command = group.findtext("m:PostBuildEvent/m:Command", "", ns)
                project_dir = "C:\\Xbox Projects\\BloodlinesHD-XB\\"
                output = project_dir + cfg + "\\"
                for name, value in {"ProjectDir": project_dir, "OutDir": output,
                                    "ProjectName": "BloodlinesHD-XB", "TargetName": "BloodlinesHD-XB",
                                    "TargetFileName": "BloodlinesHD-XB.exe",
                                    "RXDK_LIBS": "C:\\Xbox SDK\\"}.items():
                    command = command.replace("$(" + name + ")", value)
                self.assertNotIn("$(", command)
                exe = output + "BloodlinesHD-XB.exe"
                xbe = output + "BloodlinesHD-XB.xbe"
                folder = output + r"Build\BloodlinesHD-XB"
                staged = folder + r"\default.xbe"
                iso = output + r"XISO\BloodlinesHD-XB.iso"
                steps = [
                    f'patchSubsystem.exe" -i="{exe}" -s=0x000E',
                    f'imagebld.exe" /in:"{exe}" /out:"{xbe}"',
                    f'COPY /Y "{xbe}" "{staged}"',
                    f'xdvdfs.exe" pack "{folder}" "{iso}"',
                ]
                offsets = [command.index(step) for step in steps]
                self.assertEqual(offsets, sorted(offsets))
                for path in (xbe, staged, iso):
                    self.assertIn(f'if not exist "{path}"', command)
                    self.assertIn(f'("{path}") do if %%~zF EQU 0', command)
                self.assertEqual("bundler.exe" in command, cfg == "Release")
                self.assertIn('/testid:"0x54520027"', command)
                self.assertIn('/testname:"Bloodlines HD"', command)
                self.assertIn('call "' + project_dir + 'tools\\Prepare.cmd" --stage "' + folder + '"', command)
                self.assertNotIn("Media\\", command)
                self.assertNotIn("xcopy", command.lower())

    def test_game_and_title(self):
        png = (ROOT / "images/titleimage.png").read_bytes()
        self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(struct.unpack(">IIBB", png[16:26]), (128, 128, 8, 2))
        project = ET.parse(ROOT / "BloodlinesHD-XB.vcxproj")
        ns = {"m": "http://schemas.microsoft.com/developer/msbuild/2003"}
        stage = project.find("m:Target[@Name='CheckGameFiles']", ns)
        self.assertEqual(stage.get("AfterTargets"), "CheckRXDK")
        self.assertIn('tools\\Prepare.cmd" --check', stage.find("m:Exec", ns).get("Command"))
        sources = project.findall(".//m:ClCompile[@Include]", ns)
        names = [Path(n.get("Include").replace("\\", "/")).stem.lower() for n in sources]
        self.assertEqual(len(names), len(set(names)))
        for n in sources:
            if n.get("Include").endswith(".c"):
                self.assertEqual(n.findtext("m:CompileAs", "", ns), "CompileAsC")
                self.assertIn("/std:c11", n.findtext("m:AdditionalOptions", "", ns))

    def test_release_output_checks(self):
        script = (ROOT / "Build-Release.cmd").read_text()
        for path in (r"Release\BloodlinesHD-XB.xbe", r"Release\Build\BloodlinesHD-XB\default.xbe",
                     r"Release\XISO\BloodlinesHD-XB.iso"):
            self.assertIn('"' + path + '"', script)
        self.assertIn("%%~zF EQU 0", script)


if __name__ == "__main__":
    unittest.main()
