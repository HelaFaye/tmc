from __future__ import annotations

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))
from continue_run import plan_next_job


def metadata(**updates):
    value = {
        "schema_version": 1,
        "source_ref": "wip/fxcg-pak-read-stress-isolation",
        "tas_source": "tasvideos-opening",
        "tas_movie_path": "",
        "tas_manifest_path": "",
        "tasvideos_file_id": "637852173689250849",
        "resume_run_id": "",
        "retry_attempt": 0,
        "max_auto_retries": 5,
        "chunk_frames": "18446744073709551615",
        "checkpoint_every": "1000",
        "rtc_epoch": "946684800",
    }
    value.update(updates)
    return value


def progress(cursor, total=18653, complete="0"):
    return {
        "next_input_frame": str(cursor),
        "total_input_frames": str(total),
        "complete": complete,
    }


class TestContinuationPlanner(unittest.TestCase):
    def test_dispatches_from_new_checkpoint_and_resets_retry_counter(self):
        result = plan_next_job(metadata(retry_attempt=3), progress(5000), progress(4000), "12345")
        self.assertTrue(result["dispatch"])
        self.assertEqual(result["next_input_frame"], 5000)
        self.assertEqual(result["resume_run_id"], "12345")
        self.assertEqual(result["retry_attempt"], 0)
        self.assertEqual(result["inputs"]["tasvideos_file_id"], "637852173689250849")

    def test_falls_back_to_parent_checkpoint_when_interrupted_run_uploaded_none(self):
        result = plan_next_job(
            metadata(resume_run_id="11111"),
            None,
            progress(3000),
            "22222",
        )
        self.assertTrue(result["dispatch"])
        self.assertEqual(result["resume_run_id"], "11111")
        self.assertEqual(result["next_input_frame"], 3000)
        self.assertEqual(result["retry_attempt"], 1)

    def test_fresh_run_without_checkpoint_retries_from_power_on(self):
        result = plan_next_job(metadata(), None, None, "22222")
        self.assertTrue(result["dispatch"])
        self.assertEqual(result["resume_run_id"], "")
        self.assertEqual(result["next_input_frame"], 0)
        self.assertEqual(result["retry_attempt"], 1)

    def test_completed_tas_does_not_dispatch_again(self):
        result = plan_next_job(
            metadata(),
            progress(18653, complete="1"),
            progress(18000),
            "22222",
        )
        self.assertFalse(result["dispatch"])
        self.assertEqual(result["next_input_frame"], 18653)

    def test_parent_checkpoint_already_complete_does_not_dispatch_again(self):
        result = plan_next_job(
            metadata(resume_run_id="11111"),
            None,
            progress(18653, complete="1"),
            "22222",
        )
        self.assertFalse(result["dispatch"])
        self.assertIn("already marks", result["reason"])

    def test_missing_parent_checkpoint_fails_closed(self):
        result = plan_next_job(metadata(resume_run_id="11111"), None, None, "22222")
        self.assertFalse(result["dispatch"])
        self.assertIn("refusing to restart", result["reason"])

    def test_stops_after_maximum_no_progress_retries(self):
        result = plan_next_job(
            metadata(retry_attempt=4, max_auto_retries=5),
            progress(4000),
            progress(4000),
            "22222",
        )
        self.assertFalse(result["dispatch"])
        self.assertIn("maximum", result["reason"])

    def test_private_asset_mode_requires_safe_movie_and_manifest_paths(self):
        with self.assertRaisesRegex(ValueError, "safe relative TAS paths"):
            plan_next_job(
                metadata(tas_source="private-assets", tas_movie_path="movie.bk2"),
                None,
                None,
                "22222",
            )


if __name__ == "__main__":
    unittest.main()
