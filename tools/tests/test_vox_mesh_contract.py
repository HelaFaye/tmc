#!/usr/bin/env python3
"""ROM-free conformance vectors for the shared Picori/Twinrova mesh contract."""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

import numpy as np

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

from vox.mesh import build as build_mesh


class SharedMeshContractTests(unittest.TestCase):
    def test_flat_grid_preserves_world_and_texture_origins(self):
        yb = np.zeros((2, 2), dtype=np.float64)
        rise = np.zeros_like(yb)
        ground = np.ones_like(yb, dtype=bool)

        vertices, faces, uv = build_mesh(
            yb, rise, ground, ox=3, oz=7, px0=11, py0=13
        )

        expected_vertices = np.array([
            [[3, 0, 7], [4, 0, 7], [4, 0, 8], [3, 0, 8]],
            [[4, 0, 7], [5, 0, 7], [5, 0, 8], [4, 0, 8]],
            [[3, 0, 8], [4, 0, 8], [4, 0, 9], [3, 0, 9]],
            [[4, 0, 8], [5, 0, 8], [5, 0, 9], [4, 0, 9]],
        ], dtype=np.float64)
        expected_uv = np.array([
            [11.5, 13.5], [12.5, 13.5],
            [11.5, 14.5], [12.5, 14.5],
        ], dtype=np.float64)

        self.assertEqual(vertices.shape, (16, 3))
        self.assertEqual(faces.shape, (4, 4))
        self.assertEqual(uv.shape, (4, 2))
        np.testing.assert_array_equal(vertices[faces], expected_vertices)
        np.testing.assert_array_equal(uv, expected_uv)

    def test_rise_emits_back_and_floor_closure_faces(self):
        yb = np.zeros((2, 1), dtype=np.float64)
        rise = np.array([[0.0], [1.0]], dtype=np.float64)
        ground = np.ones_like(yb, dtype=bool)

        vertices, faces, uv = build_mesh(yb, rise, ground)

        expected_back = np.array([
            [1, 1, 2], [0, 1, 2], [0, 0, 2], [1, 0, 2],
        ], dtype=np.float64)
        expected_floor = np.array([
            [0, 0, 1], [1, 0, 1], [1, 0, 2], [0, 0, 2],
        ], dtype=np.float64)
        expected_uv = np.array([
            [0.5, 0.5], [0.5, 1.5], [0.5, 1.5], [0.5, 0.5],
        ], dtype=np.float64)

        self.assertEqual(vertices.shape, (16, 3))
        self.assertEqual(faces.shape, (4, 4))
        np.testing.assert_array_equal(vertices[faces[2]], expected_back)
        np.testing.assert_array_equal(vertices[faces[3]], expected_floor)
        np.testing.assert_array_equal(uv, expected_uv)

    def test_open_mask_suppresses_closure_without_changing_base_quads(self):
        yb = np.zeros((2, 1), dtype=np.float64)
        rise = np.array([[0.0], [1.0]], dtype=np.float64)
        ground = np.ones_like(yb, dtype=bool)
        open_mask = np.array([[False], [True]], dtype=bool)

        vertices, faces, uv = build_mesh(
            yb, rise, ground, open_=open_mask
        )

        self.assertEqual(vertices.shape, (8, 3))
        self.assertEqual(faces.shape, (2, 4))
        self.assertEqual(uv.shape, (2, 2))
        np.testing.assert_array_equal(uv, [[0.5, 0.5], [0.5, 1.5]])


if __name__ == "__main__":
    unittest.main(verbosity=2)
