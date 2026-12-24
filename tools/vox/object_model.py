"""Game-neutral stable object presentation and optional relief selection.

This module does not discover objects or generate geometry. Each game adapter
supplies a durable object identity and references to its base/derived meshes.
The scene master switch and object opt-in only select a presentation asset;
they never mutate source geometry or collision.
"""
from __future__ import annotations

from dataclasses import dataclass
import re
from typing import Any, Mapping, Sequence

SCHEMA_VERSION = 1
_ADAPTER_RE = re.compile(r"^[a-z][a-z0-9._-]*$")


def _text(value: Any, field: str) -> str:
    if not isinstance(value, str) or not value or value != value.strip():
        raise ValueError(f"{field} must be a non-empty trimmed string")
    if any(ord(char) < 32 for char in value):
        raise ValueError(f"{field} must not contain control characters")
    return value


def _boolean(value: Any, field: str) -> bool:
    if type(value) is not bool:
        raise ValueError(f"{field} must be a boolean")
    return value


@dataclass(frozen=True, order=True)
class StableObjectIdentity:
    """Adapter-namespaced identity; key must outlive a room/render run."""

    adapter: str
    key: str

    def __post_init__(self) -> None:
        adapter = _text(self.adapter, "identity.adapter")
        if not _ADAPTER_RE.fullmatch(adapter):
            raise ValueError("identity.adapter must be lowercase and namespaced")
        _text(self.key, "identity.key")


@dataclass(frozen=True)
class ObjectPresentation:
    """Presentation references for one adapter-identified object instance."""

    identity: StableObjectIdentity
    base_mesh_ref: str
    relief_mesh_ref: str | None = None
    relief_enabled: bool = False
    relief_profile: str | None = None

    def __post_init__(self) -> None:
        if not isinstance(self.identity, StableObjectIdentity):
            raise ValueError("identity must be StableObjectIdentity")
        _text(self.base_mesh_ref, "base_mesh_ref")
        if self.relief_mesh_ref is not None:
            _text(self.relief_mesh_ref, "relief_mesh_ref")
        _boolean(self.relief_enabled, "relief_enabled")
        if self.relief_profile is not None:
            _text(self.relief_profile, "relief_profile")


@dataclass(frozen=True)
class ScenePresentation:
    """Scene-level master switches. Relief is globally disabled by default."""

    relief_enabled: bool = False

    def __post_init__(self) -> None:
        _boolean(self.relief_enabled, "scene.relief_enabled")


@dataclass(frozen=True)
class MeshSelection:
    """Resolved asset choice, including an explicit unavailable status."""

    mesh_ref: str
    relief_requested: bool
    relief_active: bool
    relief_available: bool


def resolve_mesh(
    obj: ObjectPresentation,
    scene: ScenePresentation = ScenePresentation(),
) -> MeshSelection:
    """Select relief only when both switches are on and a relief asset exists.

    Missing derived relief fails closed to the unchanged base mesh and is
    surfaced through relief_available=False rather than silently claiming it
    was applied.
    """
    if not isinstance(obj, ObjectPresentation):
        raise ValueError("obj must be ObjectPresentation")
    if not isinstance(scene, ScenePresentation):
        raise ValueError("scene must be ScenePresentation")

    requested = scene.relief_enabled and obj.relief_enabled
    if not requested:
        return MeshSelection(obj.base_mesh_ref, False, False, True)
    if obj.relief_mesh_ref is None:
        return MeshSelection(obj.base_mesh_ref, True, False, False)
    return MeshSelection(obj.relief_mesh_ref, True, True, True)


def create_manifest(
    objects: Sequence[ObjectPresentation],
    scene: ScenePresentation = ScenePresentation(),
) -> dict[str, Any]:
    """Create a stable, deterministically ordered JSON-compatible manifest."""
    if not isinstance(scene, ScenePresentation):
        raise ValueError("scene must be ScenePresentation")
    rows = list(objects)
    if any(not isinstance(row, ObjectPresentation) for row in rows):
        raise ValueError("objects must contain only ObjectPresentation values")
    identities = [row.identity for row in rows]
    if len(set(identities)) != len(identities):
        raise ValueError("object identities must be unique within a scene")

    rows.sort(key=lambda row: row.identity)
    return {
        "schema_version": SCHEMA_VERSION,
        "scene": {"relief_enabled": scene.relief_enabled},
        "objects": [
            {
                "identity": {
                    "adapter": row.identity.adapter,
                    "key": row.identity.key,
                },
                "base_mesh_ref": row.base_mesh_ref,
                "relief_mesh_ref": row.relief_mesh_ref,
                "relief_enabled": row.relief_enabled,
                "relief_profile": row.relief_profile,
            }
            for row in rows
        ],
    }


def parse_manifest(value: Mapping[str, Any]) -> tuple[
    ScenePresentation, tuple[ObjectPresentation, ...]
]:
    """Validate schema v1 and return its scene policy and object records."""
    if not isinstance(value, Mapping):
        raise ValueError("manifest must be a mapping")
    version = value.get("schema_version")
    if type(version) is not int or version != SCHEMA_VERSION:
        raise ValueError(f"unsupported object presentation schema: {version!r}")

    scene_data = value.get("scene")
    if not isinstance(scene_data, Mapping):
        raise ValueError("manifest.scene must be a mapping")
    scene = ScenePresentation(
        relief_enabled=_boolean(
            scene_data.get("relief_enabled", False), "scene.relief_enabled"
        )
    )

    object_data = value.get("objects")
    if not isinstance(object_data, list):
        raise ValueError("manifest.objects must be a list")
    objects: list[ObjectPresentation] = []
    for index, row in enumerate(object_data):
        if not isinstance(row, Mapping):
            raise ValueError(f"manifest.objects[{index}] must be a mapping")
        identity_data = row.get("identity")
        if not isinstance(identity_data, Mapping):
            raise ValueError(f"manifest.objects[{index}].identity must be a mapping")
        identity = StableObjectIdentity(
            adapter=identity_data.get("adapter"),
            key=identity_data.get("key"),
        )
        objects.append(
            ObjectPresentation(
                identity=identity,
                base_mesh_ref=row.get("base_mesh_ref"),
                relief_mesh_ref=row.get("relief_mesh_ref"),
                relief_enabled=row.get("relief_enabled", False),
                relief_profile=row.get("relief_profile"),
            )
        )

    manifest = create_manifest(objects, scene)
    if len(manifest["objects"]) != len(object_data):
        raise ValueError("duplicate object identities in manifest")
    return scene, tuple(objects)
