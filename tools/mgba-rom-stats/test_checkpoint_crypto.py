from __future__ import annotations

import os
import tempfile
import unittest
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from checkpoint_crypto import (
    CheckpointError, fnv1a64, pack_checkpoint, unpack_checkpoint,
)


class TestCheckpointCrypto(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.source = self.root / "source"
        self.source.mkdir()
        self.restored = self.root / "restored"
        self.encrypted = self.root / "checkpoint.enc"
        self.key = bytes(range(32))
        state = b"test core state payload"
        stats = b"TMGAST01" + b"synthetic aggregate counter payload"
        state_name = "state-000000000123-%016x.bin" % fnv1a64(state)
        stats_name = "stats-000000000123-%016x.bin" % fnv1a64(stats)
        (self.source / state_name).write_bytes(state)
        (self.source / stats_name).write_bytes(stats)
        progress = (
            "format_version=1\n"
            "next_input_frame=123\n"
            "total_input_frames=456\n"
            "core_frame_counter=123\n"
            "complete=0\n"
            "rom_sha1=" + "1" * 40 + "\n"
            "movie_sha256=" + "2" * 64 + "\n"
            "input_sha256=" + "3" * 64 + "\n"
            "manifest_sha256=" + "4" * 64 + "\n"
            "mgba_commit=" + "5" * 40 + "\n"
            "rtc_epoch=946684800\n"
            "stats_schema=1\n"
            "state_file=" + state_name + "\n"
            "stats_file=" + stats_name + "\n"
            "state_fnv64=%016x\n" % fnv1a64(state)
            + "stats_fnv64=%016x\n" % fnv1a64(stats)
        )
        (self.source / "progress.ini").write_text(progress, encoding="utf-8")

    def tearDown(self):
        self.temp.cleanup()

    def test_encrypted_round_trip(self):
        pack_checkpoint(self.source, self.encrypted, self.key)
        unpack_checkpoint(self.encrypted, self.restored, self.key)
        self.assertEqual(
            (self.source / "progress.ini").read_bytes(),
            (self.restored / "progress.ini").read_bytes(),
        )
        for name in ("state_file", "stats_file"):
            value = None
            for line in (self.restored / "progress.ini").read_text().splitlines():
                if line.startswith(name + "="):
                    value = line.split("=", 1)[1]
            self.assertIsNotNone(value)
            self.assertEqual(
                (self.source / value).read_bytes(),
                (self.restored / value).read_bytes(),
            )

    def test_wrong_key_rejected(self):
        pack_checkpoint(self.source, self.encrypted, self.key)
        with self.assertRaisesRegex(CheckpointError, "authentication failed"):
            unpack_checkpoint(self.encrypted, self.restored, bytes(reversed(self.key)))

    def test_tampered_ciphertext_rejected(self):
        pack_checkpoint(self.source, self.encrypted, self.key)
        data = bytearray(self.encrypted.read_bytes())
        data[-1] ^= 0x40
        self.encrypted.write_bytes(data)
        with self.assertRaisesRegex(CheckpointError, "authentication failed"):
            unpack_checkpoint(self.encrypted, self.restored, self.key)

    def test_nonempty_restore_directory_rejected(self):
        pack_checkpoint(self.source, self.encrypted, self.key)
        self.restored.mkdir()
        (self.restored / "unexpected").write_text("x")
        with self.assertRaisesRegex(CheckpointError, "must be empty"):
            unpack_checkpoint(self.encrypted, self.restored, self.key)

    def test_path_traversal_name_rejected_by_pack(self):
        manifest = (self.source / "progress.ini").read_text()
        manifest = manifest.replace("state-000000000123-", "../state-000000000123-")
        (self.source / "progress.ini").write_text(manifest)
        with self.assertRaisesRegex(CheckpointError, "unsafe"):
            pack_checkpoint(self.source, self.encrypted, self.key)


if __name__ == "__main__":
    unittest.main()
