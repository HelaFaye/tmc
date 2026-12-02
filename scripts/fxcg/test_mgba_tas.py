from __future__ import annotations

import hashlib
import json
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "mgba-rom-stats"))
from parse_bk2 import MovieError, parse_movie, parse_movie_inputs


class TestBk2Parser(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.rom = self.root / "jp.gba"
        self.rom.write_bytes(b"synthetic Japanese test ROM")
        self.rom_sha1 = hashlib.sha1(self.rom.read_bytes()).hexdigest()
        self.movie = self.root / "movie.bk2"
        self.manifest = self.root / "tas.json"
        self.write_movie()

    def tearDown(self):
        self.temp.cleanup()

    def write_movie(self, *, header_extra="", input_log=None, core_state=False,
                    manifest_overrides=None):
        header = (
            "MovieVersion 2\n"
            "Platform GBA\n"
            "Core mGBA\n"
            "SHA1 %s\n" % self.rom_sha1
        ) + header_extra
        log = input_log or (
            "LogKey:#|A|B|Select|Start|Right|Left|Up|Down|R|L|\n"
            "|1|.|.|.|.|.|.|.|.|.|\n"
            "|.|1|.|.|.|.|.|.|.|.|\n"
            "|.|.|.|1|.|.|.|.|.|.|\n"
        )
        with zipfile.ZipFile(self.movie, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            archive.writestr("Header.txt", header)
            archive.writestr("Input Log.txt", log)
            if core_state:
                archive.writestr("CoreState", b"not supported")
        manifest = {
            "schema_version": 1,
            "scope": "full-run",
            "goal": "100%",
            "verification_status": "verified",
            "region": "JP",
            "starting_state": "power_on",
            "bios_mode": "skip",
            "rom_sha1": self.rom_sha1,
            "movie_sha256": hashlib.sha256(self.movie.read_bytes()).hexdigest(),
            "author": "TAS verification fixture",
            "source_url": "https://example.invalid/fixture",
        }
        manifest.update(manifest_overrides or {})
        self.manifest.write_text(json.dumps(manifest), encoding="utf-8")

    def test_maps_gba_buttons_to_mgba_mask(self):
        masks, labels = parse_movie_inputs(
            "LogKey:#|A|B|Select|Start|Right|Left|Up|Down|R|L|\n"
            "|1|.|.|.|.|.|.|.|.|.|\n"
            "|.|1|.|.|.|.|.|.|.|.|\n"
            "|.|.|.|1|.|.|.|.|.|.|\n"
        )
        self.assertEqual(masks, [1 << 0, 1 << 1, 1 << 3])
        self.assertEqual(labels[0], "A")

    def test_accepts_verified_japanese_power_on_movie(self):
        masks, metadata = parse_movie(self.movie, self.rom, self.manifest, self.rom_sha1)
        self.assertEqual(masks, [1, 2, 8])
        self.assertEqual(metadata["input_frames"], 3)
        self.assertEqual(metadata["region"], "JP")
        self.assertEqual(len(metadata["input_sha256"]), 64)

    def test_rejects_wrong_goal(self):
        data = json.loads(self.manifest.read_text())
        data["goal"] = "any%"
        self.manifest.write_text(json.dumps(data))
        with self.assertRaisesRegex(MovieError, "100%"):
            parse_movie(self.movie, self.rom, self.manifest, self.rom_sha1)

    def test_accepts_published_opening_clip_only_with_published_scope(self):
        frame_count = 18653
        input_log = (
            "LogKey:#|A|B|Select|Start|Right|Left|Up|Down|R|L|\n"
            + ("|.|.|.|.|.|.|.|.|.|.|\n" * frame_count)
        )
        self.write_movie(
            input_log=input_log,
            manifest_overrides={
                "scope": "opening-segment",
                "goal": "glitchless-opening",
                "verification_status": "published",
                "tasvideos_file_id": "637852173689250849",
                "expected_frames": frame_count,
                "author": "Technickle",
                "source_url": "https://tasvideos.org/UserFiles/Info/637852173689250849",
            },
        )
        masks, metadata = parse_movie(self.movie, self.rom, self.manifest, self.rom_sha1)
        self.assertEqual(len(masks), frame_count)
        self.assertEqual(metadata["scope"], "opening-segment")
        self.assertEqual(metadata["goal"], "glitchless-opening")
        self.assertEqual(metadata["expected_frames"], frame_count)

    def test_rejects_opening_clip_with_wrong_published_frame_count(self):
        self.write_movie(manifest_overrides={
            "scope": "opening-segment",
            "goal": "glitchless-opening",
            "verification_status": "published",
            "tasvideos_file_id": "637852173689250849",
            "expected_frames": 3,
            "author": "Technickle",
            "source_url": "https://tasvideos.org/UserFiles/Info/637852173689250849",
        })
        with self.assertRaisesRegex(MovieError, "expected_frames"):
            parse_movie(self.movie, self.rom, self.manifest, self.rom_sha1)

    def test_rejects_unknown_opening_segment_id(self):
        self.write_movie(manifest_overrides={
            "scope": "opening-segment",
            "goal": "glitchless-opening",
            "verification_status": "published",
            "tasvideos_file_id": "000000000000000000",
            "expected_frames": 3,
            "author": "Technickle",
            "source_url": "https://tasvideos.org/UserFiles/Info/000000000000000000",
        })
        with self.assertRaisesRegex(MovieError, "supported TASVideos file ID"):
            parse_movie(self.movie, self.rom, self.manifest, self.rom_sha1)

    def test_rejects_wrong_rom_hash(self):
        with self.assertRaisesRegex(MovieError, "SHA-1 mismatch"):
            parse_movie(self.movie, self.rom, self.manifest, "0" * 40)

    def test_rejects_header_rom_mismatch(self):
        self.write_movie(header_extra="SHA1 " + "0" * 40 + "\n")
        with self.assertRaisesRegex(MovieError, "Header SHA1"):
            parse_movie(self.movie, self.rom, self.manifest, self.rom_sha1)

    def test_rejects_savestate_anchored_movie(self):
        self.write_movie(core_state=True)
        with self.assertRaisesRegex(MovieError, "savestate-anchored"):
            parse_movie(self.movie, self.rom, self.manifest, self.rom_sha1)

    def test_rejects_unknown_active_control(self):
        log = "LogKey:#|A|Reset|\n|.|1|\n"
        self.write_movie(input_log=log)
        with self.assertRaisesRegex(MovieError, "unsupported active"):
            parse_movie(self.movie, self.rom, self.manifest, self.rom_sha1)

    def test_rejects_malformed_frame_width(self):
        self.write_movie(input_log="LogKey:#|A|B|\n|1|\n")
        with self.assertRaisesRegex(MovieError, "fields"):
            parse_movie(self.movie, self.rom, self.manifest, self.rom_sha1)


if __name__ == "__main__":
    unittest.main()
