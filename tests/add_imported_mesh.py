#!/usr/bin/env python3
"""Adds a one-triangle glTF file to a project as an imported mesh: add_imported_mesh.py PROJECT ID"""
import base64
import json
import struct
import sys
from pathlib import Path

root, name = Path(sys.argv[1]), sys.argv[2]
points = struct.pack("<9f", -0.5, 0, 0, 0.5, 0, 0, 0, 1, 0)
(root / f"{name}.gltf").write_text(json.dumps({
    "asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
    "meshes": [{"primitives": [{"attributes": {"POSITION": 0}}]}],
    "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3", "min": [-0.5, 0, 0], "max": [0.5, 1, 0]}],
    "bufferViews": [{"buffer": 0, "byteLength": len(points)}],
    "buffers": [{"byteLength": len(points), "uri": "data:application/octet-stream;base64," + base64.b64encode(points).decode()}],
}), encoding="utf-8")
manifest = root / "project.json"
project = json.loads(manifest.read_text(encoding="utf-8"))
project["formatVersion"] = 2
project.setdefault("meshes", []).append({"id": name, "file": f"{name}.gltf"})
manifest.write_text(json.dumps(project, indent=2) + "\n", encoding="utf-8")
