#!/usr/bin/env python3
"""Validate a Japanese Minish Cap 100% BK2 movie and convert it to GBA key masks.

The ROM and movie are supplied by the caller (normally the private assets
checkout in CI). Neither is copied into the public repository or checkpoint
artifact. The output is a compact, two-byte-per-frame input stream.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import struct
import zipfile
from pathlib import Path
from typing import Any

JP_ROM_SHA1 = "6c5404a1effb17f481f352181d0f1c61a2765c5d"

# Published opening-segment BK2s. These are smoke-test inputs, not 100% movies.
TASVIDEOS_OPENING_SEGMENTS = {
    "637852173689250849": {
        "frames": 18653,
        "title": "Minish Cap Glitchless | 6.5 second improvement",
    },
    "637849923224841720": {
        "frames": 19043,
        "title": "Minish Cap Glitchless | First 5 mins",
    },
}
KEY_BITS = {
    "a": 0, "b": 1, "select": 2, "start": 3, "right": 4,
    "left": 5, "up": 6, "down": 7, "r": 8, "l": 9,
}
ALIASES = {
    "buttona": "a", "buttonb": "b", "selectbutton": "select",
    "startbutton": "start", "dpadright": "right", "dpadleft": "left",
    "dpadup": "up", "dpaddown": "down", "rbutton": "r", "lbutton": "l",
}


class MovieError(ValueError):
    """A movie or manifest does not satisfy the collector's input contract."""


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def sha1_file(path: Path) -> str:
    digest = hashlib.sha1()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _parse_kv_text(text: str) -> dict[str, str]:
    values: dict[str, str] = {}
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or line.startswith("["):
            continue
        if ":" in line:
            key, value = line.split(":", 1)
        else:
            parts = line.split(None, 1)
            if len(parts) != 2:
                continue
            key, value = parts
        values[key.strip().casefold()] = value.strip()
    return values


def _normalise_key(label: str) -> str | None:
    text = label.strip().casefold()
    text = re.sub(r"^(?:player\s*1|p1)\s*", "", text)
    text = re.sub(r"\s+", "", text)
    text = text.replace("_", "").replace("-", "")
    text = ALIASES.get(text, text)
    return text if text in KEY_BITS else None


def _input_log_key(text: str) -> list[str]:
    for raw in text.splitlines():
        line = raw.strip()
        if not line.casefold().startswith("logkey"):
            continue
        if ":" not in line:
            raise MovieError("BK2 LogKey line has no ':' separator")
        payload = line.split(":", 1)[1]
        if "|" not in payload:
            raise MovieError("BK2 LogKey does not contain pipe-separated controls")
        labels = [part.strip() for part in payload.split("|")]
        labels = [part for part in labels if part and part != "#"]
        if not labels:
            raise MovieError("BK2 LogKey has no control labels")
        return labels
    raise MovieError("BK2 Input Log.txt is missing its LogKey line")


def _frame_fields(line: str, expected: int) -> list[str]:
    parts = line.rstrip("\r\n").split("|")[1:]
    if parts and parts[-1] == "":
        parts.pop()
    if len(parts) == 1 and len(parts[0]) == expected:
        return list(parts[0])
    if len(parts) != expected:
        raise MovieError(
            "BK2 input row has %d fields, LogKey has %d" % (len(parts), expected)
        )
    if any(len(part) != 1 for part in parts):
        raise MovieError("BK2 GBA input rows must contain one boolean character per control")
    return parts


def parse_movie_inputs(input_log: str) -> tuple[list[int], list[str]]:
    labels = _input_log_key(input_log)
    normalised = [_normalise_key(label) for label in labels]
    masks: list[int] = []
    for line_number, raw in enumerate(input_log.splitlines(), 1):
        if not raw.startswith("|"):
            continue
        values = _frame_fields(raw, len(labels))
        mask = 0
        for label, key, value in zip(labels, normalised, values):
            if value == ".":
                continue
            if key is None:
                raise MovieError(
                    "unsupported active BK2 control %r on input line %d" % (label, line_number)
                )
            mask |= 1 << KEY_BITS[key]
        masks.append(mask)
    if not masks:
        raise MovieError("BK2 movie contains no input frames")
    return masks, labels


def _archive_member(names: list[str], wanted: str) -> str:
    matches = [name for name in names if Path(name).name.casefold() == wanted.casefold()]
    if len(matches) != 1:
        raise MovieError("BK2 must contain exactly one %s member" % wanted)
    return matches[0]


def _validate_manifest_scope(manifest: dict[str, Any]) -> tuple[str, int | None]:
    """Return (scope, expected frame count) without conflating clips with 100% TASes."""
    scope = manifest.get("scope")
    if scope == "full-run":
        if manifest.get("goal") != "100%":
            raise MovieError("full-run TAS manifest goal must be exactly '100%'")
        if manifest.get("verification_status") != "verified":
            raise MovieError("full-run TAS verification_status must be 'verified'")
        return scope, None

    if scope == "opening-segment":
        file_id = str(manifest.get("tasvideos_file_id", ""))
        segment = TASVIDEOS_OPENING_SEGMENTS.get(file_id)
        if segment is None:
            raise MovieError("opening-segment scope requires a supported TASVideos file ID")
        if manifest.get("goal") != "glitchless-opening":
            raise MovieError("opening-segment goal must be exactly 'glitchless-opening'")
        if manifest.get("verification_status") != "published":
            raise MovieError("opening-segment verification_status must be 'published'")
        if manifest.get("expected_frames") != segment["frames"]:
            raise MovieError("opening-segment expected_frames does not match the published movie")
        expected_url = "https://tasvideos.org/UserFiles/Info/" + file_id
        if manifest.get("source_url", "").rstrip("/") != expected_url:
            raise MovieError("opening-segment source_url does not match its TASVideos file ID")
        return scope, segment["frames"]

    raise MovieError("TAS manifest scope must be 'full-run' or 'opening-segment'")


def parse_movie(
    movie_path: Path,
    rom_path: Path,
    manifest_path: Path,
    expected_rom_sha1: str = JP_ROM_SHA1,
) -> tuple[list[int], dict[str, Any]]:
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    if not isinstance(manifest, dict):
        raise MovieError("TAS manifest must be a JSON object")
    if manifest.get("schema_version") != 1:
        raise MovieError("TAS manifest schema_version must be 1")
    scope, expected_frames = _validate_manifest_scope(manifest)
    if manifest.get("region") != "JP":
        raise MovieError("TAS manifest region must be 'JP'")
    if manifest.get("starting_state") != "power_on":
        raise MovieError("TAS must begin from power_on; savestate-anchored movies are not accepted")
    if manifest.get("bios_mode") != "skip":
        raise MovieError("This runner currently requires BIOS mode 'skip'")
    if not manifest.get("author") or not manifest.get("source_url"):
        raise MovieError("TAS manifest must identify author and source_url")

    rom_sha1 = sha1_file(rom_path)
    expected = expected_rom_sha1.lower()
    if rom_sha1 != expected:
        raise MovieError(
            "Japanese ROM SHA-1 mismatch: expected %s, got %s" % (expected, rom_sha1)
        )
    if manifest.get("rom_sha1", "").lower() != expected:
        raise MovieError("TAS manifest rom_sha1 does not match the required Japanese ROM")

    movie_sha256 = sha256_file(movie_path)
    if manifest.get("movie_sha256", "").lower() != movie_sha256:
        raise MovieError("TAS manifest movie_sha256 does not match the supplied BK2")

    try:
        with zipfile.ZipFile(movie_path) as archive:
            names = archive.namelist()
            if any(Path(name).name.casefold() == "corestate" for name in names):
                raise MovieError("savestate-anchored BK2 movies are not supported")
            header_name = _archive_member(names, "Header.txt")
            input_name = _archive_member(names, "Input Log.txt")
            header = _parse_kv_text(archive.read(header_name).decode("utf-8-sig"))
            input_log = archive.read(input_name).decode("utf-8-sig")
            sync_name = next(
                (name for name in names if Path(name).name.casefold() == "syncsettings.json"),
                None,
            )
            sync_sha256 = (
                hashlib.sha256(archive.read(sync_name)).hexdigest()
                if sync_name else None
            )
    except (zipfile.BadZipFile, UnicodeDecodeError, OSError) as error:
        raise MovieError("cannot read BK2 archive: %s" % error) from error

    if header.get("platform", "").casefold() != "gba":
        raise MovieError("BK2 Header Platform must be GBA")
    if header.get("sha1", "").casefold() != expected:
        raise MovieError("BK2 Header SHA1 does not match the Japanese ROM")
    if header.get("startsfromsavestate", "false").casefold() == "true":
        raise MovieError("savestate-anchored BK2 movies are not supported")

    masks, labels = parse_movie_inputs(input_log)
    if expected_frames is not None and len(masks) != expected_frames:
        raise MovieError(
            "opening-segment frame count mismatch: expected %d, got %d"
            % (expected_frames, len(masks))
        )
    packed = b"".join(struct.pack("<H", mask) for mask in masks)
    metadata = {
        "schema_version": 1,
        "scope": scope,
        "goal": manifest["goal"],
        "expected_frames": expected_frames if expected_frames is not None else len(masks),
        "tasvideos_file_id": manifest.get("tasvideos_file_id"),
        "region": "JP",
        "rom_sha1": rom_sha1,
        "rom_size": rom_path.stat().st_size,
        "movie_sha256": movie_sha256,
        "manifest_sha256": sha256_file(manifest_path),
        "input_sha256": hashlib.sha256(packed).hexdigest(),
        "input_frames": len(masks),
        "input_bytes": len(packed),
        "input_key_order": labels,
        "source_core": header.get("core", "unknown"),
        "source_emulator": header.get("emuversion", "unknown"),
        "author": manifest["author"],
        "source_url": manifest["source_url"],
        "sync_settings_sha256": sync_sha256,
        "rom_stats_schema": 2,
        "rom_stats_address_semantics": "one count per actual GBA cartridge data-read start address; instruction fetches excluded; DMA data reads included when routed through GBALoad*.",
    }
    return masks, metadata


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--rom", type=Path, required=True)
    parser.add_argument("--movie", type=Path, required=True)
    parser.add_argument("--tas-manifest", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    args = parser.parse_args()

    masks, metadata = parse_movie(args.movie, args.rom, args.tas_manifest)
    args.output_dir.mkdir(parents=True, exist_ok=True)
    packed = b"".join(struct.pack("<H", mask) for mask in masks)
    (args.output_dir / "inputs.bin").write_bytes(packed)
    (args.output_dir / "input_manifest.json").write_text(
        json.dumps(metadata, indent=2, sort_keys=True) + "\n", encoding="utf-8"
    )
    print(
        "Validated Japanese %s TAS input: %d frames"
        % (metadata["scope"], len(masks))
    )
    print("Movie SHA-256: %s" % metadata["movie_sha256"])
    print("Input SHA-256: %s" % metadata["input_sha256"])
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except MovieError as error:
        raise SystemExit("TAS validation failed: %s" % error)
