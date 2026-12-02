#!/usr/bin/env python3
"""Choose the next deterministic mGBA TAS job from its last valid checkpoint."""
from __future__ import annotations

import argparse
import json
import re
from pathlib import Path
from typing import Any

from checkpoint_crypto import CheckpointError, parse_manifest

TASVIDEOS_OPENING_IDS = {"637852173689250849", "637849923224841720"}


def _uint(value: Any, name: str, *, minimum: int = 0) -> int:
    try:
        parsed = int(value)
    except (TypeError, ValueError) as error:
        raise ValueError("%s must be an integer" % name) from error
    if parsed < minimum:
        raise ValueError("%s must be >= %d" % (name, minimum))
    return parsed


def validate_metadata(metadata: dict[str, Any]) -> dict[str, Any]:
    if metadata.get("schema_version") != 1:
        raise ValueError("unsupported continuation metadata schema")
    source_ref = str(metadata.get("source_ref", ""))
    if (not source_ref or source_ref.startswith("-") or ".." in source_ref or
            not re.fullmatch(r"[A-Za-z0-9._/-]+", source_ref)):
        raise ValueError("source_ref is missing or unsafe")
    tas_source = metadata.get("tas_source")
    if tas_source == "private-assets":
        for key in ("tas_movie_path", "tas_manifest_path"):
            path = str(metadata.get(key, ""))
            if not path or path.startswith("/") or ".." in Path(path).parts:
                raise ValueError("private-assets continuation needs safe relative TAS paths")
    elif tas_source == "tasvideos-opening":
        file_id = str(metadata.get("tasvideos_file_id", ""))
        if file_id not in TASVIDEOS_OPENING_IDS:
            raise ValueError("unsupported TASVideos opening-segment file ID")
    else:
        raise ValueError("unsupported TAS source mode")

    parent_run_id = str(metadata.get("resume_run_id", ""))
    if parent_run_id and not parent_run_id.isdigit():
        raise ValueError("resume_run_id must be numeric")
    result = dict(metadata)
    result["source_ref"] = source_ref
    result["retry_attempt"] = _uint(metadata.get("retry_attempt", 0), "retry_attempt")
    result["max_auto_retries"] = _uint(metadata.get("max_auto_retries", 5), "max_auto_retries")
    result["chunk_frames"] = str(_uint(metadata.get("chunk_frames"), "chunk_frames", minimum=1))
    result["checkpoint_every"] = str(_uint(metadata.get("checkpoint_every"), "checkpoint_every", minimum=1))
    result["rtc_epoch"] = str(int(metadata.get("rtc_epoch", 946684800)))
    result["resume_run_id"] = parent_run_id
    return result


def plan_next_job(
    metadata: dict[str, Any],
    current_progress: dict[str, str] | None,
    previous_progress: dict[str, str] | None,
    completed_run_id: str,
) -> dict[str, Any]:
    """Return a safe dispatch plan; never silently start over if a parent checkpoint vanished."""
    meta = validate_metadata(metadata)
    if not completed_run_id.isdigit():
        raise ValueError("completed_run_id must be numeric")

    if current_progress and current_progress.get("complete") == "1":
        return {
            "dispatch": False,
            "reason": "TAS input is complete",
            "next_input_frame": int(current_progress["next_input_frame"]),
        }

    if previous_progress and previous_progress.get("complete") == "1":
        return {
            "dispatch": False,
            "reason": "parent checkpoint already marks the TAS complete",
            "next_input_frame": int(previous_progress["next_input_frame"]),
        }

    parent_id = meta["resume_run_id"]
    if current_progress is not None:
        cursor = _uint(current_progress["next_input_frame"], "current next_input_frame")
        if previous_progress is not None:
            previous_cursor = _uint(previous_progress["next_input_frame"], "previous next_input_frame")
            advanced = cursor > previous_cursor
        elif not parent_id:
            advanced = cursor > 0
        else:
            advanced = cursor > 0
        resume_run_id = completed_run_id
        retry_attempt = 0 if advanced else meta["retry_attempt"] + 1
        source = "completed-run-checkpoint"
    elif parent_id:
        if previous_progress is None:
            return {
                "dispatch": False,
                "reason": "parent checkpoint artifact is unavailable; refusing to restart from frame zero",
            }
        cursor = _uint(previous_progress["next_input_frame"], "parent next_input_frame")
        resume_run_id = parent_id
        retry_attempt = meta["retry_attempt"] + 1
        source = "previous-run-checkpoint"
    else:
        cursor = 0
        resume_run_id = ""
        retry_attempt = meta["retry_attempt"] + 1
        source = "fresh-retry"

    if retry_attempt >= meta["max_auto_retries"]:
        return {
            "dispatch": False,
            "reason": "maximum consecutive no-progress retries reached",
            "next_input_frame": cursor,
            "retry_attempt": retry_attempt,
            "resume_source": source,
        }

    return {
        "dispatch": True,
        "reason": "continue from the latest authenticated checkpoint",
        "next_input_frame": cursor,
        "resume_run_id": resume_run_id,
        "retry_attempt": retry_attempt,
        "resume_source": source,
        "inputs": {
            "source_ref": meta["source_ref"],
            "tas_source": meta["tas_source"],
            "tas_movie_path": meta.get("tas_movie_path", ""),
            "tas_manifest_path": meta.get("tas_manifest_path", ""),
            "tasvideos_file_id": meta.get("tasvideos_file_id", ""),
            "resume_run_id": resume_run_id,
            "retry_attempt": str(retry_attempt),
            "max_auto_retries": str(meta["max_auto_retries"]),
            "chunk_frames": meta["chunk_frames"],
            "checkpoint_every": meta["checkpoint_every"],
            "rtc_epoch": meta["rtc_epoch"],
        },
    }


def read_progress(path: str | None) -> dict[str, str] | None:
    if not path:
        return None
    file = Path(path)
    if not file.is_file():
        return None
    return parse_manifest(file.read_bytes())


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--metadata", type=Path, required=True)
    parser.add_argument("--current-progress", default="")
    parser.add_argument("--previous-progress", default="")
    parser.add_argument("--completed-run-id", required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()

    metadata = json.loads(args.metadata.read_text(encoding="utf-8"))
    if not isinstance(metadata, dict):
        raise ValueError("continuation metadata must be a JSON object")
    plan = plan_next_job(
        metadata,
        read_progress(args.current_progress),
        read_progress(args.previous_progress),
        args.completed_run_id,
    )
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(plan, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(json.dumps(plan, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (CheckpointError, OSError, ValueError, json.JSONDecodeError) as error:
        raise SystemExit("TAS continuation planning failed: %s" % error)
