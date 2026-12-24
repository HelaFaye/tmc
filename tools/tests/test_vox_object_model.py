#!/usr/bin/env python3
"""ROM-free conformance tests for the shared object/relief presentation API."""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

from vox.object_model import (  # noqa: E402
    ObjectPresentation,
    ScenePresentation,
    StableObjectIdentity,
    create_manifest,
    parse_manifest,
    resolve_mesh,
)


class SharedObjectPresentationTests(unittest.TestCase):
    def _object(self, key="tree:instance:west", **kwargs):
        return ObjectPresentation(
            identity=StableObjectIdentity("picori.tmc", key),
            base_mesh_ref="base/room.obj",
            **kwargs,
        )

    def test_relief_is_disabled_by_default(self):
        obj = self._object(relief_mesh_ref="derived/room-relief.obj")
        selected = resolve_mesh(obj)
        self.assertEqual(selected.mesh_ref, "base/room.obj")
        self.assertFalse(selected.relief_requested)
        self.assertFalse(selected.relief_active)

    def test_scene_master_off_suppresses_object_opt_in(self):
        obj = self._object(
            relief_mesh_ref="derived/room-relief.obj",
            relief_enabled=True,
        )
        selected = resolve_mesh(obj, ScenePresentation(relief_enabled=False))
        self.assertEqual(selected.mesh_ref, obj.base_mesh_ref)
        self.assertFalse(selected.relief_active)

    def test_object_opt_out_is_respected_when_scene_master_is_on(self):
        obj = self._object(relief_mesh_ref="derived/room-relief.obj")
        selected = resolve_mesh(obj, ScenePresentation(relief_enabled=True))
        self.assertEqual(selected.mesh_ref, obj.base_mesh_ref)
        self.assertFalse(selected.relief_active)

    def test_scene_and_object_opt_in_select_derived_relief_mesh(self):
        obj = self._object(
            relief_mesh_ref="derived/tree-relief.obj",
            relief_enabled=True,
            relief_profile="subtle",
        )
        selected = resolve_mesh(obj, ScenePresentation(relief_enabled=True))
        self.assertEqual(selected.mesh_ref, "derived/tree-relief.obj")
        self.assertTrue(selected.relief_requested)
        self.assertTrue(selected.relief_active)
        self.assertTrue(selected.relief_available)
        self.assertEqual(obj.base_mesh_ref, "base/room.obj")

    def test_missing_relief_asset_fails_closed_to_base_and_reports_unavailable(self):
        obj = self._object(relief_enabled=True)
        selected = resolve_mesh(obj, ScenePresentation(relief_enabled=True))
        self.assertEqual(selected.mesh_ref, obj.base_mesh_ref)
        self.assertTrue(selected.relief_requested)
        self.assertFalse(selected.relief_active)
        self.assertFalse(selected.relief_available)

    def test_identity_rejects_unstable_or_malformed_namespace(self):
        with self.assertRaises(ValueError):
            StableObjectIdentity("Picori/TMC", "tree:instance:west")
        with self.assertRaises(ValueError):
            StableObjectIdentity("picori.tmc", "  ")

    def test_manifest_round_trip_is_deterministic_and_sorted(self):
        objects = [
            self._object("tree:instance:west", relief_enabled=True,
                         relief_mesh_ref="derived/tree.obj"),
            self._object("house:template:slate", relief_profile="soft"),
        ]
        scene = ScenePresentation(relief_enabled=True)
        first = create_manifest(objects, scene)
        second = create_manifest(list(reversed(objects)), scene)
        self.assertEqual(first, second)

        loaded_scene, loaded_objects = parse_manifest(first)
        self.assertEqual(loaded_scene, scene)
        self.assertEqual(
            [item.identity.key for item in loaded_objects],
            ["house:template:slate", "tree:instance:west"],
        )
        self.assertEqual(create_manifest(loaded_objects, loaded_scene), first)

    def test_manifest_rejects_duplicate_stable_identities(self):
        obj = self._object()
        with self.assertRaisesRegex(ValueError, "unique"):
            create_manifest([obj, obj])

    def test_manifest_rejects_unknown_schema_version_and_non_boolean_switch(self):
        with self.assertRaisesRegex(ValueError, "unsupported"):
            parse_manifest({"schema_version": 2, "scene": {}, "objects": []})
        with self.assertRaisesRegex(ValueError, "boolean"):
            ScenePresentation(relief_enabled=1)


if __name__ == "__main__":
    unittest.main(verbosity=2)
