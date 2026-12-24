#!/usr/bin/env python3
"""ROM-free projection and mesh-coordinate regressions for the voxel pipeline.

These tests exercise the production tools/vox/mesh.py builder and
tools/refcheck.py reference rasterizer with synthetic geometry/art only.
They are not a substitute for reviewing real rooms from turned views.
"""
from __future__ import annotations

import math
from pathlib import Path
import sys
import types
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "tools"
sys.path.insert(0, str(TOOLS))

# refcheck imports room_explore for its CLI, but these tests call only its
# standalone camera/raster functions. Stub that import so no ROM-oriented
# room loader or capture pipeline is initialized by this ROM-free test.
if "room_explore" not in sys.modules:
    sys.modules["room_explore"] = types.ModuleType("room_explore")

import refcheck as RC  # noqa: E402
from vox import mesh as MESH  # noqa: E402


def projected_area(quad: np.ndarray, yaw: float, pitch: float,
                   scale_y: float = 1.0) -> float:
    """Area of a quad in refcheck's orthographic screen coordinates."""
    right, up, _toward = RC.camera(yaw, pitch)
    screen = np.column_stack((quad @ right, -(quad @ up) * scale_y))
    return abs(
        np.dot(screen[:, 0], np.roll(screen[:, 1], -1))
        - np.dot(screen[:, 1], np.roll(screen[:, 0], -1))
    ) * 0.5


class VoxelProjectionTests(unittest.TestCase):
    def test_canonical_camera_is_the_measured_depth_minus_height_projection(self):
        points = np.array([
            [0.0, 0.0, 0.0],
            [3.0, 0.0, 7.0],
            [5.0, 2.0, 11.0],
            [9.0, 6.0, 13.0],
        ])
        right, up, _toward = RC.camera(0.0, 45.0)
        screen_x = points @ right
        screen_row = -(points @ up) * math.sqrt(2.0)

        np.testing.assert_allclose(screen_x, points[:, 0], atol=1e-12)
        np.testing.assert_allclose(
            screen_row, points[:, 2] - points[:, 1], atol=1e-12
        )

    def test_mesh_world_offsets_uvs_and_canonical_pixels(self):
        height, width = 5, 7
        ox, oz = 13, 29
        px0, py0 = 17, 23

        yy, xx = np.mgrid[:height, :width]
        art = np.stack((
            (20 + 31 * xx + 7 * yy) % 256,
            (40 + 11 * xx + 43 * yy) % 256,
            (60 + 53 * xx + 19 * yy) % 256,
        ), axis=-1).astype(np.uint8)

        yb = np.zeros((height, width), dtype=np.float64)
        rise = np.zeros_like(yb)
        ground = np.ones((height, width), dtype=bool)
        vertices, faces, uvs = MESH.build(
            yb, rise, ground, ox=ox, oz=oz, px0=px0, py0=py0
        )

        # mesh.build emits one primary face per source pixel before any
        # closure faces. Its primary world coordinates and texel centers
        # must preserve the pixel's independent x/row identity.
        primary_count = height * width
        expected_uv = np.column_stack((
            xx.ravel() + px0 + 0.5,
            yy.ravel() + py0 + 0.5,
        ))
        np.testing.assert_allclose(uvs[:primary_count], expected_uv, atol=0.0)

        for row in range(height):
            for col in range(width):
                index = row * width + col
                expected = np.array([
                    [ox + col,     0.0, oz + row],
                    [ox + col + 1, 0.0, oz + row],
                    [ox + col + 1, 0.0, oz + row + 1],
                    [ox + col,     0.0, oz + row + 1],
                ])
                np.testing.assert_allclose(
                    vertices[faces[index]], expected, atol=0.0
                )

        colors = np.full((len(vertices), 3), 0.6, dtype=np.float64)
        image = RC.render(
            vertices,
            colors,
            faces,
            RC.camera(0.0, 45.0),
            (ox, ox + width, oz, oz + height),
            scale=(1.0, math.sqrt(2.0)),
            tall=0,
            tex=(art, ox, oz),
            lit=False,
        )
        np.testing.assert_array_equal(np.asarray(image), art)

    def test_turn_views_distinguish_a_top_from_a_vertical_front(self):
        ground = np.ones((1, 1), dtype=bool)
        base = np.zeros((1, 1), dtype=np.float64)

        top_v, top_f, _ = MESH.build(base, base, ground)
        front_v, front_f, _ = MESH.build(
            base, np.ones((1, 1), dtype=np.float64), ground
        )
        top = top_v[top_f[0]]
        front = front_v[front_f[0]]

        # The canonical camera intentionally cannot tell these surfaces
        # apart: both occupy the same 1x1 pixel footprint. That is why a
        # camera match alone cannot establish valid 3D geometry.
        canonical_scale = math.sqrt(2.0)
        self.assertAlmostEqual(
            projected_area(top, 0.0, 45.0, canonical_scale), 1.0, places=12
        )
        self.assertAlmostEqual(
            projected_area(front, 0.0, 45.0, canonical_scale), 1.0, places=12
        )

        # At the same turned viewpoints used by the scene review, their
        # projected areas differ. This verifies that the test fixture and
        # camera basis can detect a wrong surface orientation.
        for yaw in (-35.0, 35.0):
            top_area = projected_area(top, yaw, 35.0)
            front_area = projected_area(front, yaw, 35.0)
            self.assertGreater(top_area, 0.0)
            self.assertGreater(front_area, 0.0)
            self.assertNotAlmostEqual(top_area, front_area, places=8)

        self.assertAlmostEqual(
            projected_area(top, -35.0, 35.0),
            projected_area(top, 35.0, 35.0),
            places=12,
        )
        self.assertAlmostEqual(
            projected_area(front, -35.0, 35.0),
            projected_area(front, 35.0, 35.0),
            places=12,
        )

        # Face orientation is also part of the mesh contract: a level top
        # and an upright front must not collapse to the same world plane.
        top_normal = np.cross(top[1] - top[0], top[2] - top[0])
        front_normal = np.cross(front[1] - front[0], front[2] - front[0])
        np.testing.assert_array_equal(top_normal, [0.0, -1.0, 0.0])
        np.testing.assert_array_equal(front_normal, [0.0, 0.0, -1.0])


if __name__ == "__main__":
    unittest.main(verbosity=2)
