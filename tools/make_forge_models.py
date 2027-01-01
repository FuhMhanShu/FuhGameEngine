#!/usr/bin/env python3
"""Builds the models of examples/forge from boxes: python3 tools/make_forge_models.py

Own work, no foreign files. The smith is one figure with a clip "Hammer"; the
empty node "hammer-head" is the place where the sparks belong.
"""
import base64
import json
import math
import struct
from pathlib import Path

OUT = Path(__file__).resolve().parents[1] / "examples/forge/assets/models"
SKIN, SHIRT, APRON, TROUSERS, HAIR, WOOD, STEEL, IRON = (.86, .62, .46), (.55, .22, .16), (.36, .25, .17), (.24, .26, .32), (.22, .14, .09), (.48, .32, .18), (.62, .65, .70), (.20, .21, .24)
COLOURS = [SKIN, SHIRT, APRON, TROUSERS, HAIR, WOOD, STEEL, IRON]


class File:
    def __init__(self):
        self.data, self.views, self.accessors, self.meshes, self.nodes = b"", [], [], [], []

    def numbers(self, values, kind, width, lows=False):
        start = len(self.data)
        self.data += struct.pack(f"<{len(values)}{'f' if kind == 5126 else 'H'}", *values)
        self.data += b"\0" * (-len(self.data) % 4)
        self.views.append({"buffer": 0, "byteOffset": start, "byteLength": len(self.data) - start})
        out = {"bufferView": len(self.views) - 1, "componentType": kind, "count": len(values) // width, "type": {1: "SCALAR", 3: "VEC3", 4: "VEC4"}[width]}
        if lows:
            out["min"] = [min(values[i::width]) for i in range(width)]
            out["max"] = [max(values[i::width]) for i in range(width)]
        self.accessors.append(out)
        return len(self.accessors) - 1

    def mesh(self, boxes):
        """boxes: (middle, size, colour[, width factor at the top])"""
        primitives = []
        for middle, size, colour, *top in boxes:
            taper, points, index = (top or [1])[0], [], []
            corner = lambda x, y, z: [middle[0] + x * size[0] / 2 * (taper if y > 0 else 1), middle[1] + y * size[1] / 2, middle[2] + z * size[2] / 2 * (taper if y > 0 else 1)]
            for face in (((-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)), ((1, -1, -1), (-1, -1, -1), (-1, 1, -1), (1, 1, -1)), ((1, -1, 1), (1, -1, -1), (1, 1, -1), (1, 1, 1)),
                         ((-1, -1, -1), (-1, -1, 1), (-1, 1, 1), (-1, 1, -1)), ((-1, 1, 1), (1, 1, 1), (1, 1, -1), (-1, 1, -1)), ((-1, -1, -1), (1, -1, -1), (1, -1, 1), (-1, -1, 1))):
                first = len(points) // 3
                for c in face:
                    points += corner(*c)
                index += [first, first + 1, first + 2, first, first + 2, first + 3]
            primitives.append({"attributes": {"POSITION": self.numbers(points, 5126, 3, True)}, "indices": self.numbers(index, 5123, 1), "material": COLOURS.index(colour)})
        self.meshes.append({"primitives": primitives})
        return len(self.meshes) - 1

    def node(self, name, at=(0, 0, 0), boxes=None, children=()):
        out = {"name": name, "translation": list(at)}
        if boxes:
            out["mesh"] = self.mesh(boxes)
        if children:
            out["children"] = list(children)
        self.nodes.append(out)
        return len(self.nodes) - 1

    def write(self, name, root, clips=()):
        animations = []
        for clip, channels in clips:
            samplers, targets = [], []
            for node, times, angles in channels:
                turns = [v for a in angles for v in (math.sin(math.radians(a) / 2), 0, 0, math.cos(math.radians(a) / 2))]
                samplers.append({"input": self.numbers(times, 5126, 1, True), "output": self.numbers(turns, 5126, 4)})
                targets.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": "rotation"}})
            animations.append({"name": clip, "samplers": samplers, "channels": targets})
        linear = lambda c: [round((v / 12.92) if v <= .04045 else ((v + .055) / 1.055) ** 2.4, 5) for v in c] + [1]
        document = {"asset": {"version": "2.0", "generator": "make_forge_models.py"}, "scene": 0, "scenes": [{"nodes": [root]}], "nodes": self.nodes, "meshes": self.meshes,
                    "materials": [{"pbrMetallicRoughness": {"baseColorFactor": linear(c)}} for c in COLOURS], "accessors": self.accessors, "bufferViews": self.views,
                    "buffers": [{"byteLength": len(self.data), "uri": "data:application/octet-stream;base64," + base64.b64encode(self.data).decode()}]}
        if animations:
            document["animations"] = animations
        OUT.mkdir(parents=True, exist_ok=True)
        (OUT / f"{name}.gltf").write_text(json.dumps(document, separators=(",", ":")) + "\n", encoding="utf-8")


def smith():
    f = File()
    head_of_hammer = f.node("hammer-head", (0, -.02, .62))
    hammer = f.node("hammer", (0, -.34, .02), [((0, 0, .26), (.05, .05, .62), WOOD), ((0, 0, .58), (.14, .24, .14), STEEL)], [head_of_hammer])
    fore = f.node("forearm.r", (0, -.34, 0), [((0, -.16, 0), (.14, .34, .14), SKIN), ((0, -.35, .01), (.13, .11, .13), SKIN)], [hammer])
    arm = f.node("arm.r", (-.33, 1.42, 0), [((0, -.16, 0), (.17, .38, .18), SHIRT)], [fore])
    tongs = f.node("tongs", (0, -.33, .02), [((0, 0, .28), (.04, .04, .60), IRON)])
    left_fore = f.node("forearm.l", (0, -.34, 0), [((0, -.16, 0), (.14, .34, .14), SKIN), ((0, -.35, .01), (.13, .11, .13), SKIN)], [tongs])
    left = f.node("arm.l", (.33, 1.42, 0), [((0, -.16, 0), (.17, .38, .18), SHIRT)], [left_fore])
    head = f.node("head", (0, 1.52, .02), [((0, .17, 0), (.27, .30, .27), SKIN, .92), ((0, .30, -.03), (.30, .12, .31), HAIR, .8), ((0, .07, .11), (.22, .13, .10), HAIR, 1.1), ((0, .17, .14), (.05, .07, .04), SKIN)])
    chest = f.node("chest", (0, 0, 0), [((0, 1.20, 0), (.50, .56, .28), SHIRT, 1.06), ((0, 1.08, .15), (.38, .62, .03), APRON, .8)], [head, arm, left])
    root = f.node("smith", (0, 0, 0), [((-.13, .44, 0), (.19, .88, .21), TROUSERS), ((.13, .44, 0), (.19, .88, .21), TROUSERS), ((-.13, .06, .05), (.20, .12, .33), HAIR), ((.13, .06, .05), (.20, .12, .33), HAIR),
                                         ((0, .74, .14), (.44, .48, .03), APRON)], [chest])
    times = [0, .25, .55, .70, .82, 1.2]  # lift, hold, strike at 0.70 s, bounce
    f.write("smith", root, [("Hammer", [(arm, times, [-38, -118, -128, -14, -30, -38]), (fore, times, [-42, -62, -66, -23, -32, -42]), (chest, times, [6, -3, -4, 14, 10, 6]),
                                        (left, times, [-34] * 6), (left_fore, times, [-36, -36, -36, -34, -36, -36])])])


def anvil():
    f = File()
    f.write("anvil", f.node("anvil", (0, 0, 0), [((0, .25, 0), (.46, .50, .46), WOOD, .92), ((0, .56, 0), (.32, .14, .28), IRON, .7), ((0, .67, 0), (.20, .10, .18), IRON), ((0, .78, 0), (.62, .14, .24), IRON),
                                                 ((.40, .79, 0), (.24, .09, .14), IRON, .6), ((0, .86, 0), (.16, .03, .07), (.55, .22, .16))]))


if __name__ == "__main__":
    smith()
    anvil()
