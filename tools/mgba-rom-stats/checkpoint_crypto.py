#!/usr/bin/env python3
"""AES-256-GCM packaging for resumable mGBA state/counter checkpoints."""
from __future__ import annotations

import argparse
import os
import re
import tempfile
import zipfile
from pathlib import Path, PurePosixPath

from cryptography.hazmat.primitives.ciphers.aead import AESGCM

MAGIC = b"TMCTAS01"
AAD = b"TMC Minish Cap JP TAS checkpoint v1"
MAX_STATE_BYTES = 128 * 1024 * 1024
MAX_STATS_BYTES = 256 * 1024 * 1024
MAX_MANIFEST_BYTES = 16 * 1024


class CheckpointError(ValueError):
    pass


def key_from_env(name: str = "TAS_CHECKPOINT_KEY") -> bytes:
    value = os.environ.get(name, "")
    if not re.fullmatch(r"[0-9a-fA-F]{64}", value):
        raise CheckpointError("%s must be a 64-character hex-encoded AES-256 key" % name)
    return bytes.fromhex(value)


def parse_manifest(data: bytes) -> dict[str, str]:
    if not data or len(data) > MAX_MANIFEST_BYTES:
        raise CheckpointError("checkpoint manifest is empty or too large")
    values: dict[str, str] = {}
    for line in data.decode("utf-8").splitlines():
        if not line or "=" not in line:
            continue
        key, value = line.split("=", 1)
        if key in values:
            raise CheckpointError("duplicate progress field: %s" % key)
        values[key] = value
    required = {
        "format_version", "next_input_frame", "total_input_frames",
        "core_frame_counter", "complete", "rom_sha1", "movie_sha256",
        "input_sha256", "manifest_sha256", "mgba_commit", "rtc_epoch",
        "stats_schema", "state_file", "stats_file", "state_fnv64", "stats_fnv64",
    }
    missing = required - values.keys()
    if missing:
        raise CheckpointError("checkpoint manifest missing fields: %s" % ", ".join(sorted(missing)))
    if values["format_version"] != "1" or values["stats_schema"] != "1":
        raise CheckpointError("unsupported checkpoint or statistics schema")
    if values["complete"] not in ("0", "1"):
        raise CheckpointError("invalid completion flag")
    for key, expected_length in (
        ("rom_sha1", 40), ("movie_sha256", 64), ("input_sha256", 64),
        ("manifest_sha256", 64), ("mgba_commit", 40),
    ):
        if not re.fullmatch(r"[0-9a-fA-F]{%d}" % expected_length, values[key]):
            raise CheckpointError("invalid %s fingerprint" % key)
    if not values["next_input_frame"].isdigit() or not values["total_input_frames"].isdigit():
        raise CheckpointError("invalid TAS frame cursor")
    if int(values["next_input_frame"]) > int(values["total_input_frames"]):
        raise CheckpointError("TAS frame cursor exceeds input length")
    return values


def safe_payload_name(name: str, prefix: str) -> bool:
    if PurePosixPath(name).name != name:
        return False
    return re.fullmatch(
        re.escape(prefix) + r"\d{12}-[0-9a-f]{16}\.bin", name
    ) is not None


def fnv1a64(data: bytes) -> int:
    value = 14695981039346656037
    for byte in data:
        value ^= byte
        value = (value * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return value


def read_checkpoint_files(directory: Path):
    manifest = (directory / "progress.ini").read_bytes()
    values = parse_manifest(manifest)
    state_name, stats_name = values["state_file"], values["stats_file"]
    if not safe_payload_name(state_name, "state-") or not safe_payload_name(stats_name, "stats-"):
        raise CheckpointError("checkpoint payload filename is unsafe")
    state = (directory / state_name).read_bytes()
    stats = (directory / stats_name).read_bytes()
    if len(state) > MAX_STATE_BYTES or len(stats) > MAX_STATS_BYTES:
        raise CheckpointError("checkpoint state or statistics payload exceeds size limits")
    if fnv1a64(state) != int(values["state_fnv64"], 16):
        raise CheckpointError("mGBA state integrity check failed")
    if fnv1a64(stats) != int(values["stats_fnv64"], 16) or not stats.startswith(b"TMGAST01"):
        raise CheckpointError("statistics integrity check failed")
    return values, manifest, state, stats


def atomic_write(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, temporary = tempfile.mkstemp(prefix=path.name + ".", suffix=".tmp", dir=path.parent)
    try:
        with os.fdopen(fd, "wb") as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary, path)
    except Exception:
        try:
            os.unlink(temporary)
        except FileNotFoundError:
            pass
        raise


def pack_checkpoint(directory: Path, output: Path, key: bytes) -> None:
    values, manifest, state, stats = read_checkpoint_files(directory)
    state_name, stats_name = values["state_file"], values["stats_file"]
    fd, temporary = tempfile.mkstemp(suffix=".zip")
    os.close(fd)
    try:
        with zipfile.ZipFile(temporary, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
            archive.writestr("progress.ini", manifest)
            archive.writestr(state_name, state)
            archive.writestr(stats_name, stats)
        bundle = Path(temporary).read_bytes()
    finally:
        try:
            os.unlink(temporary)
        except FileNotFoundError:
            pass

    import secrets
    nonce = secrets.token_bytes(12)
    atomic_write(output, MAGIC + nonce + AESGCM(key).encrypt(nonce, bundle, AAD))
    print("Encrypted checkpoint: next frame %s/%s, state %d bytes, stats %d bytes" %
          (values["next_input_frame"], values["total_input_frames"], len(state), len(stats)))


def unpack_checkpoint(source: Path, directory: Path, key: bytes) -> None:
    encrypted = source.read_bytes()
    if len(encrypted) < len(MAGIC) + 12 + 16 or not encrypted.startswith(MAGIC):
        raise CheckpointError("encrypted checkpoint magic or length is invalid")
    nonce = encrypted[len(MAGIC):len(MAGIC) + 12]
    try:
        bundle = AESGCM(key).decrypt(nonce, encrypted[len(MAGIC) + 12:], AAD)
    except Exception as error:
        raise CheckpointError("AES-GCM authentication failed (wrong key or corrupt artifact)") from error

    if directory.exists() and any(directory.iterdir()):
        raise CheckpointError("restore directory must be empty")
    directory.mkdir(parents=True, exist_ok=True)
    try:
        from io import BytesIO
        with zipfile.ZipFile(BytesIO(bundle), "r") as archive:
            names = archive.namelist()
            if len(names) != 3 or len(set(names)) != 3 or "progress.ini" not in names:
                raise CheckpointError("checkpoint bundle must contain exactly three unique files")
            if any(PurePosixPath(name).name != name for name in names):
                raise CheckpointError("checkpoint bundle contains an unsafe path")
            manifest = archive.read("progress.ini")
            values = parse_manifest(manifest)
            expected = {"progress.ini", values["state_file"], values["stats_file"]}
            if set(names) != expected:
                raise CheckpointError("checkpoint bundle entries do not match progress.ini")
            state = archive.read(values["state_file"])
            stats = archive.read(values["stats_file"])
    except (zipfile.BadZipFile, KeyError, OSError) as error:
        raise CheckpointError("checkpoint ZIP is malformed: %s" % error) from error

    if len(state) > MAX_STATE_BYTES or len(stats) > MAX_STATS_BYTES:
        raise CheckpointError("checkpoint payload exceeds size limits")
    if fnv1a64(state) != int(values["state_fnv64"], 16):
        raise CheckpointError("mGBA state integrity check failed")
    if fnv1a64(stats) != int(values["stats_fnv64"], 16) or not stats.startswith(b"TMGAST01"):
        raise CheckpointError("statistics integrity check failed")
    atomic_write(directory / values["state_file"], state)
    atomic_write(directory / values["stats_file"], stats)
    atomic_write(directory / "progress.ini", manifest)
    print("Restored checkpoint at TAS input frame %s/%s" %
          (values["next_input_frame"], values["total_input_frames"]))


def main() -> int:
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="command", required=True)
    pack = sub.add_parser("pack")
    pack.add_argument("--checkpoint-dir", type=Path, required=True)
    pack.add_argument("--output", type=Path, required=True)
    unpack = sub.add_parser("unpack")
    unpack.add_argument("--input", type=Path, required=True)
    unpack.add_argument("--output-dir", type=Path, required=True)
    args = parser.parse_args()
    key = key_from_env()
    if args.command == "pack":
        pack_checkpoint(args.checkpoint_dir, args.output, key)
    else:
        unpack_checkpoint(args.input, args.output_dir, key)
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (CheckpointError, OSError, ValueError) as error:
        raise SystemExit("checkpoint crypto error: %s" % error)
