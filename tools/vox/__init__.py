"""vox -- Minish Cap tile/object reconstruction and geometry tools.

The current method identifies reusable source tiles and stable object/template
groups, solves whole-object and room geometry from Minish Cap data, and emits
textured surface meshes. The shared object_model module describes durable
adapter-owned object identities and optional relief presentation selection;
it does not discover objects or generate relief geometry.

  tiles.py       stable tileset/layer/metatile catalogue
  objects.py     room-local grouping analysis (labels are not durable IDs)
  assemble.py    object and room geometry assembly
  levels.py      walkable-area level solving
  mesh.py        base-height/rise field to textured quad conversion
  object_model.py stable object presentation manifest and relief selection
"""
