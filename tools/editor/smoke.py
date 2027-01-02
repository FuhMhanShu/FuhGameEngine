"""Hosted Mesa smoke: drive real editor and MCP, encode framebuffer captures."""
import base64
import os
import shutil
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import zlib

editor, project, destination = map(Path, sys.argv[1:])
destination.mkdir(parents=True, exist_ok=True)
transform = {"id": "platform", "translation": [0, 1.4, 2],
             "rotation-degrees": [0, 40, 0], "scale": [1.4, 1.5, 1.1]}
requests = [
    {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {}},
    {"jsonrpc": "2.0", "id": 2, "method": "tools/list"},
    {"jsonrpc": "2.0", "id": 3, "method": "tools/call",
     "params": {"name": "level_set_transform", "arguments": transform}},
    {"jsonrpc": "2.0", "id": 4, "method": "tools/call",
     "params": {"name": "level_inspect", "arguments": {"id": "platform"}}},
    {"jsonrpc": "2.0", "id": 5, "method": "tools/call",
     "params": {"name": "quest_list", "arguments": {}}},
    {"jsonrpc": "2.0", "id": 6, "method": "tools/call",
     "params": {"name": "quest_node_catalog", "arguments": {}}},
]
level = project / "levels/workshop.json"
before = level.read_bytes()
mcp = subprocess.run([str(editor), "--mcp", str(project)], input="\n".join(map(json.dumps, requests))+"\n",
                     text=True, capture_output=True, check=True, timeout=30)
replies = list(map(json.loads, mcp.stdout.splitlines()))
assert len(replies) == 6 and [r["id"] for r in replies] == [1, 2, 3, 4, 5, 6]
assert replies[0]["result"]["serverInfo"]["name"] == "FuhGameEditor"
# QE-02D.1 adds twelve commands; check their names as well as the total
# so a missing tool cannot be hidden by an unrelated or duplicate command.
tools = replies[1]["result"]["tools"]
tool_names = {tool["name"] for tool in tools}
assert len(tools) == len(tool_names) == 147
assert {"quest_list", "quest_node_catalog", "quest_create", "quest_open",
        "quest_inspect", "quest_validate", "quest_replace", "quest_batch",
        "quest_undo", "quest_redo", "quest_save", "quest_close"} <= tool_names
assert {"effect_open", "effect_inspect", "effect_replace", "effect_patch_layer", "effect_set_timeline",
        "effect_undo", "effect_redo", "effect_save", "effect_close", "effect_create",
        "effect_add_layer", "effect_remove_layer", "effect_move_layer",
        "effect_preview_start", "effect_preview_stop", "effect_preview_pause", "effect_preview_step", "effect_preview_state", "effect_preview_seek"} <= {tool["name"] for tool in replies[1]["result"]["tools"]}
add_layer_tool = next(tool for tool in replies[1]["result"]["tools"] if tool["name"] == "effect_add_layer")
assert set(add_layer_tool["inputSchema"]["properties"]["kind"]["enum"]) == {"particles", "light", "trail", "shake", "fire", "haze", "decal", "mesh", "sound"}
assert "asset" in add_layer_tool["inputSchema"]["properties"]
assert {"game_effect_start", "game_effect_move", "game_effect_stop"} <= {tool["name"] for tool in replies[1]["result"]["tools"]}
assert not replies[2]["result"]["isError"]
assert json.loads(replies[3]["result"]["content"][0]["text"])["translation"] == transform["translation"]
assert not replies[4]["result"]["isError"]
assert json.loads(replies[4]["result"]["content"][0]["text"]) == []
assert not replies[5]["result"]["isError"]
quest_nodes = json.loads(replies[5]["result"]["content"][0]["text"])
# QE-04C.1 adds a typed condition guard to the public MCP node catalog.
# Verify the full contract, not just its name, so missing ports cannot pass.
assert len(quest_nodes) == 21
assert {node["kind"] for node in quest_nodes} >= {
    "start", "complete", "fail", "cancel", "branch", "wait-ticks", "objective", "guard", "action"
}
guard = next(node for node in quest_nodes if node["kind"] == "guard")
assert guard["inputs"] == [{"id": "in", "kind": "control", "required": True}]
assert guard["outputs"] == [
    {"id": port, "kind": "control", "required": True}
    for port in ("true", "false", "error")
]
assert guard["fields"] == [{"id": "condition", "kind": "condition-document"}]
action = next(node for node in quest_nodes if node["kind"] == "action")
assert action["inputs"] == [{"id": "in", "kind": "control", "required": True}]
assert action["outputs"] == [
    {"id": port, "kind": "control", "required": True}
    for port in ("applied", "rejected", "error")
]
assert action["fields"] == [{"id": "action", "kind": "action-invocation"}]
actions = {schema["id"]: schema for schema in action["actions"]}
assert len(actions) == 23
assert actions["engine.legacy.item.give"] == {
    "id": "engine.legacy.item.give", "version": 1,
    "parameters": {"id": "string", "value": "integer"}
}
assert level.read_bytes() == before
print("MCP stdio: initialize, discovery, transform, inspection and no implicit save passed")

def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

def capture(name, commands, extra=(), expect=None, folder=None, size=(1120, 720),
            transform_calls=None, expected_transform=None, minimum_slider_travel=None, collider_edits=None, geometry_edits=None, minimum_shades=30):
    ppm = destination / (name + ".ppm")
    args = [str(editor), str(folder or project), "--screenshot", str(ppm),
            "--size", str(size[0]), str(size[1]), *extra]
    for command in commands:
        args += ["--console", command]
    result = subprocess.run(args, check=True, timeout=60, capture_output=True, text=True)
    print(result.stdout, end="")
    for requirement in (() if expect is None else (expect,) if isinstance(expect, str) else expect):
        assert requirement in result.stdout, f"{name}: missing {requirement!r}"
    edits = [json.loads(line.split(": ", 1)[1]) for line in result.stdout.splitlines()
             if line.startswith("OK level_set_transform: ")]
    if collider_edits is not None:
        assert sum(line.startswith("OK body_set_collider: ") for line in result.stdout.splitlines()) == collider_edits, f"{name}: incorrect collider commit count"
    if geometry_edits is not None:
        assert sum(line.startswith("OK joint_set_geometry: ") for line in result.stdout.splitlines()) == geometry_edits, f"{name}: incorrect geometry commit count"
    if transform_calls is not None:
        assert len(edits) == transform_calls, f"{name}: expected {transform_calls} committed edits, found {len(edits)}"
    if expected_transform is not None:
        assert edits and all(edits[-1][key] == value for key, value in expected_transform.items()), f"{name}: {edits}"
    if minimum_slider_travel is not None:
        states = [json.loads(line.split(": ",1)[1]) for line in result.stdout.splitlines()
                  if line.startswith("OK game_step ")]
        assert states and states[-1]["joints"][0]["displacementMeters"] >= minimum_slider_travel, f"{name}: lift did not rise"
    magic, dimensions, maxval, pixels = ppm.read_bytes().split(b"\n", 3)
    w, h = map(int, dimensions.split())
    assert magic == b"P6" and maxval == b"255" and (w, h) == size
    assert len(pixels) == w * h * 3 and len(set(pixels)) > 40
    # Compare actual viewport pixels, not the console/selection text alone.
    scale = min(w / 1120, h / 720)
    extra_width = max(0, w / scale - 1120)
    left_growth, right_growth = min(92, extra_width * .2), min(160, extra_width * .3)
    # The view-only toolbar can be hovered/focused, so omit its first 36 logical
    # rows when comparing the actual rendered scene and projected gizmos.
    left, top = round((278 + left_growth) * scale), round(137 * scale)
    right, bottom = round(w - (310 + right_growth) * scale), round(h - 118 * scale)
    viewport = b"".join(pixels[(y*w+left)*3:(y*w+right)*3] for y in range(top, bottom))
    assert len(set(viewport)) > minimum_shades, "Viewport is not rendered"
    rows = b"".join(b"\0" + pixels[y*w*3:(y+1)*w*3] for y in range(h))
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))
    (destination / (name + ".png")).write_bytes(png)
    print(f"SCREENSHOT {name} sha256={hashlib.sha256(png).hexdigest()} bytes={len(png)}")
    encoded = base64.b64encode(png).decode()
    for i in range(0, len(encoded), 4000):
        print(f"EDITOR_PNG {name} {i//4000:04d} {encoded[i:i+4000]}")
    return viewport

# The two recipes are spawned by the same console route as MCP, in the
# real editor's isolated play session. Compare viewport pixels, not UI text.
vfx_project = project.parent / "vfx_demo"
vfx_level = vfx_project / "levels/workshop.json"
vfx_authored = vfx_level.read_bytes()
vfx_start = ['game_play',
             'game_effect_start {"asset":"embers","position":[-1.6,0.55,-5]}',
             'game_effect_start {"asset":"magic","position":[1.6,0.55,-5]}']
vfx_tick = ['game_step {"ticks":60}', 'game_pause {"paused":true}']
vfx_baseline = capture("vfx-editor-off", ['game_play', *vfx_tick], folder=vfx_project)
vfx_visible = capture("vfx-editor-on", [*vfx_start, *vfx_tick], folder=vfx_project,
                      expect='"effectsActive":2')
assert sum(a != b for a, b in zip(vfx_baseline, vfx_visible)) > 300, "VFX did not change actual viewport pixels"
vfx_stopped = capture("vfx-editor-stop", [*vfx_start, *vfx_tick,
                       'game_effect_stop {"slot":0,"generation":"1"}',
                       'game_effect_stop {"slot":1,"generation":"1"}'], folder=vfx_project)
assert vfx_stopped == vfx_baseline and vfx_level.read_bytes() == vfx_authored, "VFX cleanup or document isolation failed"
print("VFX preview: viewport pixels, stop cleanup and unchanged document passed")

# Quest inspector drives the real mouse/keyboard path on an isolated project.
# A successful screenshot alone is insufficient: verify the exact saved graph
# and ensure draft edits, invalid rewiring and discarded edits never write.
quest_project = destination / "quest-inspector-project"
shutil.rmtree(quest_project, ignore_errors=True)
shutil.copytree(project.parent / "castle_quest", quest_project)
quest_level = quest_project / "levels/courtyard.json"
quest_original_level = quest_level.read_bytes()
quest_page = ["--click", "Quests"]
capture("quest-inspector-create", [], quest_page + [
    "--quest-id", "gui-quest", "--click", "Quest anlegen",
    "--quest-edge", "next", "--click", "+ Warten",
    "--quest-node", "wait-1", "--quest-value", "120", "--click", "Wert übernehmen",
    "--click", "Quest Undo", "--click", "Quest Redo",
    "--click", "Prüfen", "--click", "Quest Save"],
    expect=("OK quest_create", "OK project_save", "OK quest_open", "OK quest_batch",
            "OK quest_undo", "OK quest_redo", "OK quest_validate", "OK quest_save"),
    folder=quest_project, size=(1120, 1000))
quest_path = quest_project / "quests/gui-quest.quest.json"
quest_bytes = quest_path.read_bytes()
quest_doc = json.loads(quest_bytes)
assert next(node for node in quest_doc["nodes"] if node["id"] == "wait-1")["ticks"] == 120
assert len(quest_doc["edges"]) == 2
assert any(asset["id"] == "gui-quest" for asset in json.loads(
    (quest_project / "project.json").read_text(encoding="utf-8"))["assets"])
quest_open = quest_page + ["--quest-asset", "gui-quest", "--click", "Quest öffnen"]
capture("quest-inspector-branch", [], quest_open + [
    "--quest-edge", "next", "--quest-node", "complete", "--click", "Ziel verbinden",
    "--quest-edge", "continuation-1", "--click", "+ Zweig",
    "--click", "Prüfen", "--click", "Quest Save"],
    expect=("ERROR quest_batch", "OK quest_batch", "OK quest_validate", "OK quest_save"),
    folder=quest_project)
quest_doc = json.loads(quest_path.read_bytes())
assert len(quest_doc["nodes"]) == 5 and len(quest_doc["edges"]) == 4
assert any(node["kind"] == "branch" for node in quest_doc["nodes"])
assert any(node["kind"] == "fail" for node in quest_doc["nodes"])
quest_bytes = quest_path.read_bytes()
capture("quest-inspector-discard", [], quest_open + [
    "--quest-edge", "next", "--click", "+ Ziel", "--click", "Verwerfen"],
    expect=("OK quest_open", "OK quest_batch", "OK quest_close"),
    folder=quest_project, size=(800, 480))
assert quest_path.read_bytes() == quest_bytes and quest_level.read_bytes() == quest_original_level
print("Quest inspector create, edit, rejected connection, undo/redo, save/reopen and discard passed")
# Build a nested guard entirely through visible controls, then inspect the
# saved graph and ensure the three control-flow outputs remain connected.
capture("quest-condition-inspector", [], quest_open + [
    "--quest-edge", "next", "--click", "+ Guard",
    "--quest-node", "guard-1", "--click", "Bedingung öffnen",
    "--condition-row", "0", "--click", "UND bilden",
    "--condition-row", "1", "--joint-select", "condition-type", "1",
    "--joint-select", "condition-op", "5",
    "--condition-left", "fact:narrative|integer|game|||||reputation",
    "--condition-right", "5", "--click", "Bedingung übernehmen",
    "--condition-row", "2", "--click", "NICHT",
    "--condition-row", "3", "--click", "Als Status",
    "--condition-left", "fact:narrative|boolean|game|||||ready",
    "--joint-select", "condition-op", "1", "--click", "Bedingung übernehmen",
    "--click", "Bedingung Undo", "--click", "Bedingung Redo",
    "--click", "Guard prüfen", "--click", "Guard speichern"],
    expect=("OK quest_batch", "OK quest_undo", "OK quest_redo", "OK quest_validate", "OK quest_save"),
    folder=quest_project, size=(1120, 1000))
guard_doc = json.loads(quest_path.read_bytes())
guard_node = next(node for node in guard_doc["nodes"] if node["id"] == "guard-1")
guard_root = guard_node["condition"]["root"]
assert guard_root["kind"] == "all" and len(guard_root["children"]) == 2
assert guard_root["children"][0]["type"] == "integer"
assert guard_root["children"][0]["operator"] == "ge"
assert guard_root["children"][0]["left"]["fact"]["subject"] == "reputation"
assert guard_root["children"][0]["right"] == {"literal": 5}
assert guard_root["children"][1]["kind"] == "not"
assert guard_root["children"][1]["children"][0]["expected"] == "unknown"
assert {edge["from"]["port"] for edge in guard_doc["edges"]
        if edge["from"]["node"] == "guard-1"} == {"true", "false", "error"}
assert quest_level.read_bytes() == quest_original_level
print("Condition inspector nested comparison, status, undo/redo and saved guard passed")
# Select the first integer provider (legacy item), fill its subject via the
# address form, and verify that the existing condition was updated on disk.
capture("quest-fact-inspector", [], quest_open + [
    "--quest-node", "guard-1", "--click", "Bedingung öffnen",
    "--condition-row", "1", "--click", "Fakt links", "--fact-choice", "0",
    "--fact-subject", "key", "--click", "Fakt übernehmen",
    "--click", "Bedingung übernehmen", "--click", "Guard speichern",
    "--click", "Fakt links"],
    expect=("OK quest_batch", "OK quest_save"), folder=quest_project, size=(1120, 1000))
fact_doc = json.loads(quest_path.read_bytes())
fact_guard = next(node for node in fact_doc["nodes"] if node["id"] == "guard-1")
fact = fact_guard["condition"]["root"]["children"][0]["left"]["fact"]
assert fact["namespace"] == "legacy" and fact["query"] == "item"
assert fact["subject"] == "key" and fact["scope"]["kind"] == "game"
assert quest_level.read_bytes() == quest_original_level
print("Fact inspector provider selection, typed address and save passed")

# Marks of an animation: a second one added and one removed with real clicks.
forge = destination / "forge-marks"
shutil.copytree(Path(__file__).resolve().parents[2] / "examples/forge", forge, dirs_exist_ok=True)
capture("mesh-marks", [], ["--click", "Meshes", "--click", "Marker", "--click", "+ Marker", "--click", "- Marker", "--click", "+ Marker", "--click", "Speichern"],
        expect="OK mesh_set", folder=forge, size=(1600, 1000))
marks = next(mesh for mesh in json.loads((forge / "project.json").read_text(encoding="utf-8"))["meshes"] if mesh["id"] == "smith")["marks"]
assert len(marks) == 3 and {mark["effect"] for mark in marks} == {"sparks", "swing"}
print("Animation marks added and removed in the editor")

# A file dropped onto an open effect becomes a layer: copied, registered, used,
# saved, and there again. The preview names nothing it could not read.
blip = destination / "Neuer Blip.wav"
samples = b"".join(struct.pack("<h", 9000 if (i // 40) % 2 else -9000) for i in range(8820))
blip.write_bytes(b"RIFF" + struct.pack("<I", 36 + len(samples)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, 44100, 88200, 2, 16)
                 + b"data" + struct.pack("<I", len(samples)) + samples)
capture("vfx-sound-layer", ['effect_open {"asset":"sparks"}'], ["--click", "Effekte", "--click", "Schichten verwalten", "--drop", str(blip),
        "--effect-layer-id", "blip", "--click", "+ Klang", "--effect-layer", "blip", "--click", "Zurück zu Effekten", "--click", "Klang wiederholen: nein",
        "--click", "Effekt speichern", "--click", "Vorschau starten"],
        expect=("OK effect_asset_import", "OK effect_add_layer", "OK effect_patch_layer", "OK effect_save", '"notes":[]'), folder=forge, size=(1400, 1000))
blip_layer = json.loads((forge / "effects/sparks.vfx.json").read_text(encoding="utf-8"))["layers"][-1]
assert blip_layer["id"] == "blip" and blip_layer["asset"] == "neuer-blip" and blip_layer["sound"] == {"loop": True}
assert (forge / "assets/effects/neuer-blip.wav").read_bytes() == blip.read_bytes()
capture("vfx-asset-page", ['effect_open {"asset":"sparks"}', "effect_preview_start", 'effect_preview_seek {"seconds":0.12}'],
        ["--click", "Effekte", "--effect-layer", "sparks", "--click", "Asset wählen", "--click", "Neu laden"],
        expect="OK effect_preview_start", folder=forge, size=(1400, 1000))
capture("vfx-shake-layer", ['effect_open {"asset":"sparks"}'], ["--click", "Effekte", "--click", "Schichten verwalten",
        "--effect-layer-id", "jolt", "--click", "+ Kamera-Ruck", "--effect-layer", "jolt", "--click", "Zurück zu Effekten", "--click", "Effekt speichern"],
        expect=("OK effect_add_layer", "OK effect_save"), folder=forge, size=(1400, 1000))
jolt = json.loads((forge / "effects/sparks.vfx.json").read_text(encoding="utf-8"))["layers"][-1]
assert jolt["id"] == "jolt" and jolt["kind"] == "shake" and jolt["intensity"] == 0.5 and jolt["size"] == 10
capture("vfx-fire-layer", ['effect_open {"asset":"sparks"}'], ["--click", "Effekte", "--click", "Schichten verwalten",
        "--effect-layer-id", "flame", "--click", "+ Feuer", "--effect-layer-id", "air", "--click", "+ Hitzeflimmern", "--effect-layer", "flame",
        "--click", "Zurück zu Effekten", "--click", "Effekt speichern", "--click", "Vorschau starten"],
        expect=("OK effect_add_layer", "OK effect_save"), folder=forge, size=(1400, 1000))
flame, air = json.loads((forge / "effects/sparks.vfx.json").read_text(encoding="utf-8"))["layers"][-2:]
assert (flame["id"], flame["kind"], air["id"], air["kind"], air["size"]) == ("flame", "fire", "air", "haze", 3)
print("Effect files: drop, sound layer, camera shake, fire, save and reload passed")

# QE-12: all quests of a game together, a quest from a template and a global rule.
overview = destination / "quest-overview"
shutil.copytree(Path(__file__).resolve().parents[2] / "examples/ferry_market", overview, dirs_exist_ok=True)
overview_page = ["--click", "Quests", "--click", "Regeln und Übersicht"]
capture("quest-template", [], overview_page + ["--quest-id", "favour", "--click", "Aus Vorlage anlegen"],
        expect=("OK quest_create", "OK project_save", "OK quest_open"), folder=overview, size=(1400, 1000))
assert len(json.loads((overview / "quests/favour.quest.json").read_text(encoding="utf-8"))["nodes"]) == 6
capture("quest-rule", [], overview_page + ["--quest-id", "welcome", "--click", "Regel anlegen"],
        expect=("OK quest_create", "OK project_save", "OK quest_open"), folder=overview, size=(1400, 1000))
assert len(json.loads((overview / "quests/welcome.quest.json").read_text(encoding="utf-8"))["triggers"]) == 1
capture("quest-overview", [], overview_page, folder=overview, size=(1400, 1000), minimum_shades=8)
print("Quest overview, template and rule passed")

# The graph view: a real click on a connection, a node from the palette, its
# form, save and reopen; then the test run, which must not write anything.
ferry = destination / "ferry-graph"
shutil.copytree(Path(__file__).resolve().parents[2] / "examples/ferry_market", ferry, dirs_exist_ok=True)
ferry_quest = next(path for path in ferry.rglob("*.json") if '"greet-next"' in path.read_text(encoding="utf-8"))
ferry_open = ["--click", "Quests", "--quest-asset", "ferry", "--click", "Quest öffnen", "--click", "Graph öffnen"]
capture("quest-graph-insert", [], ferry_open + ["--graph-edge", "greet-next", "--graph-kind", "line", "--click", "Einfügen",
    "--graph-field", "config.text", "--graph-value", "Nimm den Steg.", "--click", "Setzen", "--click", "Quest Save"],
    expect=("OK quest_batch", "OK quest_save"), folder=ferry, size=(1600, 1000))
grown = json.loads(ferry_quest.read_text(encoding="utf-8"))
added = next(node for node in grown["nodes"] if node.get("config", {}).get("text") == "Nimm den Steg.")
targets = {edge["from"]["node"]: edge["to"]["node"] for edge in grown["edges"] if edge["from"]["port"] == "next"}
assert targets["greet"] == added["id"] and targets[added["id"]] == "goal"
ferry_before = {path: path.read_bytes() for path in ferry.rglob("*") if path.is_file()}
capture("quest-graph-test", [], ferry_open + ["--click", "Quest testen", "--click", "+1 Tick",
    "--click", "Ausführen und weiter", "--click", "-1 s", "--click", "Alle Wege prüfen", "--click", "Test beenden"],
    folder=ferry, size=(1600, 1000))
assert ferry_before == {path: path.read_bytes() for path in ferry.rglob("*") if path.is_file()}, "The test run changed the project"
print("Quest graph insertion, form, save and side-effect free test run passed")



# CIN-14: a cutscene from nothing with the mouse and the keyboard: create, template, drag, type, add a figure
# with two places, save, and play the file in the Player. Then the free camera and the undo of a drag.
stage = destination / "scene-editor"
shutil.copytree(Path(__file__).resolve().parents[2] / "examples/cutscene_demo", stage, dirs_exist_ok=True)
capture("scene-new", [], ["--click", "Szenen", "--scene-name", "ankunft", "--click", "Szene anlegen", "--scene-field", "duration", "--scene-value", "12000", "--click", "Setzen",
    "--scene-track", "Vorlage: Gespräch", "--scene-time", "6000", "--click", "Neu hier", "--scene-drag", "captions/line", "500", "--scene-field", "text", "--scene-value", "Guten Abend", "--click", "Setzen",
    "--scene-end", "captions/line", "-700", "--scene-track", "Figuren", "--scene-time", "6000", "--click", "Neu hier", "--scene-time", "8000", "--click", "+ Schlüssel", "--scene-field", "offset/0", "--scene-value", "2,5",
    "--click", "Setzen", "--click", "Szene Save"], expect=("OK cinematic_create", "OK cinematic_save"), folder=stage, size=(1400, 1000))
made = json.loads((stage / "scenes/ankunft.cinematic.json").read_text(encoding="utf-8"))
line, figure = next(c for c in made["captions"] if c["text"] == "Guten Abend"), made["actors"][0]
assert abs(line["start"] - 6900) <= 60 and abs(line["end"] - 10500) <= 60, line # dragged by half a second, its end pulled in
assert [round(key["at"], -2) for key in figure["keys"]] == [0, 2000] and figure["keys"][1]["point"]["offset"][0] == 2.5
scene_before = {path: path.read_bytes() for path in stage.rglob("*") if path.is_file()}
capture("scene-view", [], ["--click", "Szenen", "--scene", "story", "--click", "Szene öffnen", "--scene-time", "2600", "--scene-drag", "shots/around/keys/1", "0", "--click", "Kamera: Szene",
    "--view-orbit", "60", "10", "--click", "Blick übernehmen", "--click", "Szene Undo", "--scene-drag", "cues/hum-1", "600", "--click", "Szene Undo", "--scene-time", "6000"],
    expect=("OK cinematic_edit", "OK cinematic_undo"), folder=stage, size=(1400, 1000))
assert scene_before == {path: path.read_bytes() for path in stage.rglob("*") if path.is_file()}, "Looking at a scene changed the project"
moment = subprocess.run([str(editor), "--mcp", str(stage)], input="\n".join(json.dumps({"jsonrpc": "2.0", "id": i, "method": "tools/call", "params": {"name": name, "arguments": arguments}}) for i, (name, arguments) in enumerate([
    ("cinematic_open", {"asset": "ankunft"}), ("cinematic_edit", {"operations": [{"op": "add", "path": "lights", "at": 6000}, {"op": "set", "path": "lights/light/intensity", "value": 8}]}),
    ("cinematic_at", {"asset": "ankunft", "milliseconds": 7500}), ("cinematic_check", {}), ("cinematic_undo", {}), ("cinematic_close", {"discard": False})])) + "\n",
    text=True, capture_output=True, check=True, timeout=30).stdout.splitlines()
moment = [json.loads(json.loads(reply)["result"]["content"][0]["text"]) for reply in moment]
assert moment[2]["lights"][0]["intensity"] == 8 and len(moment[2]["actors"]) == 1 and ["Lücke" in w["text"] for w in moment[3]["warnings"]] == [True] and not moment[4]["dirty"], moment[2:5]
print("Cutscene editor: create, drag, type, view, undo and the same commands over MCP passed")

# Reborrow the same context-owned systems inside one real editor process.
vfx_reused = capture("vfx-reuse-editor", [*vfx_start, *vfx_tick,
                       'game_effect_stop {"slot":0,"generation":"1"}',
                       'game_effect_stop {"slot":1,"generation":"1"}',
                       *vfx_start[1:], *vfx_tick], folder=vfx_project, expect='"effectsActive":2')
assert sum(a != b for a, b in zip(vfx_baseline, vfx_reused)) > 300, "Reused effects did not render"
assert vfx_level.read_bytes() == vfx_authored

# The Player runs the real preview sink twice before capturing the second run;
# compare against a no-effect image and validate successful reuse diagnostics.
player = editor.parent / "fuhgame_player"
def capture_player(name, extra, folder=None):
    ppm = destination / (name + ".ppm")
    result = subprocess.run([str(player), str(folder or vfx_project), "--screenshot", str(ppm), *extra],
                            check=True, timeout=60, capture_output=True, text=True)
    print(result.stdout, end="")
    magic, dimensions, maxval, pixels = ppm.read_bytes().split(b"\n", 3)
    w, h = map(int, dimensions.split())
    assert magic == b"P6" and maxval == b"255" and len(pixels) == w * h * 3 and len(set(pixels)) > 40
    rows = b"".join(b"\0" + pixels[y*w*3:(y+1)*w*3] for y in range(h))
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))
    (destination / (name + ".png")).write_bytes(png)
    print(f"SCREENSHOT {name} sha256={hashlib.sha256(png).hexdigest()} bytes={len(png)}")
    return pixels, result.stdout

player_off, _ = capture_player("vfx-reuse-player-off", [])
player_reused, player_log = capture_player("vfx-reuse-player",
    ["--effect-replay", "--effect", "embers", "-1.6", "0.55", "-5",
     "--effect", "magic", "1.6", "0.55", "-5"])
assert "VFX pool: 2 allocated, 2 created, 2 reused, 0 idle" in player_log
assert "VFX: 2 particle systems, 2 transient lights, 0 failed systems" in player_log
assert len(player_off) == len(player_reused) and sum(a != b for a, b in zip(player_off, player_reused)) > 300
assert vfx_level.read_bytes() == vfx_authored
print("VFX resource reuse: real Player and Editor captures passed")
_, scene_log = capture_player("scene-made-player", ["--ticks", "1", "--pick", "scene:skip:1,scene:skip:1,scene:ankunft:460"], stage)
assert "Scene ankunft at 7667 ms" in scene_log and "left out" not in scene_log, "The Player does not show the scene made in the editor"

# Exercise authoring through the actual editor console, then the saved recipe
# through the same Player renderer. Only a disposable project is modified.
authoring = destination / "vfx-authoring-demo"
if authoring.exists():
    shutil.rmtree(authoring)
shutil.copytree(vfx_project, authoring)
recipe_file = authoring / "effects/embers.vfx.json"
recipe_before = recipe_file.read_bytes()
manifest_before = (authoring / "project.json").read_bytes()
edited_preview = capture("vfx-author-editor", [
    'effect_open {"asset":"embers"}',
    'effect_patch_layer {"layer":"sparks","changes":{"color":[0.12,1,0.12,0.65],"size":1.75,"emitter":{"rate":150}}}',
    'effect_undo', 'effect_redo',
    'effect_patch_layer {"layer":"glow","changes":{"color":[0.1,1,0.2,1]}}',
    'effect_save', 'effect_close {"discard":false}',
    *vfx_start, *vfx_tick], folder=authoring, expect='"effectsActive":2')
assert recipe_file.read_bytes() != recipe_before
assert (authoring / "project.json").read_bytes() == manifest_before and (authoring / "levels/workshop.json").read_bytes() == vfx_authored
assert sum(a != b for a, b in zip(vfx_visible, edited_preview)) > 300, "Edited recipe did not change editor pixels"
edited_player, edited_log = capture_player("vfx-author-player",
    ["--effect-replay", "--effect", "embers", "-1.6", "0.55", "-5",
     "--effect", "magic", "1.6", "0.55", "-5"], authoring)
assert "VFX: 2 particle systems, 2 transient lights, 0 failed systems" in edited_log
assert len(edited_player) == len(player_reused) and sum(a != b for a, b in zip(edited_player, player_reused)) > 300
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == recipe_before
print("VFX authoring: saved edit changed real Editor and Player framebuffers")

# VFX-B.2.1: use the actual effect tab with mouse selection, text input and
# buttons. The same validated recipe dispatcher still owns every mutation.
gui_project = destination / "vfx-gui-demo"
if gui_project.exists():
    shutil.rmtree(gui_project)
shutil.copytree(vfx_project, gui_project)
gui_recipe = gui_project / "effects/embers.vfx.json"
gui_before = gui_recipe.read_bytes()
gui_manifest = (gui_project / "project.json").read_bytes()
gui_page = ["--click", "Effekte", "--effect-asset", "embers", "--click", "Effekt öffnen",
            "--effect-layer", "sparks"]
capture("vfx-gui-discard", [], gui_page + [
    "--click", "Grün", "--click", "Effekt zurück", "--click", "Effekt wiederholen",
    "--effect-asset", "magic", "--click", "Effekt öffnen",
    "--click", "Entwurf verwerfen"], expect="ERROR effect_open", folder=gui_project)
assert gui_recipe.read_bytes() == gui_before, "Unsaved GUI draft was written to disk"
capture("vfx-gui-editor", [], gui_page + [
    "--effect-value", "size", "0", "--click", "Werte übernehmen",
    "--effect-value", "size", "1.75", "--effect-value", "rate", "150",
    "--click", "Werte übernehmen", "--click", "Grün",
    "--click", "Effekt zurück", "--click", "Effekt wiederholen",
    "--effect-layer", "glow", "--click", "Grün",
    "--click", "Effekt speichern", "--effect-layer", "sparks"],
    expect="ERROR effect_patch_layer", folder=gui_project, size=(1120, 1000))
saved_gui = json.loads(gui_recipe.read_bytes())
before_gui = json.loads(gui_before)
assert [layer["id"] for layer in saved_gui["layers"]] == ["sparks", "glow"]
sparks, glow = saved_gui["layers"]
assert sparks["size"] == 1.75 and sparks["emitter"]["rate"] == 150
assert sparks["color"] == [0.12, 1, 0.12, before_gui["layers"][0]["color"][3]]
assert glow["color"] == [0.12, 1, 0.12, before_gui["layers"][1]["color"][3]]
assert sparks["intensity"] == before_gui["layers"][0]["intensity"]
assert (gui_project / "project.json").read_bytes() == gui_manifest
assert (gui_project / "levels/workshop.json").read_bytes() == vfx_authored
# Reopen the saved asset using the GUI, without generating a new edit.
capture("vfx-gui-reopen", [], gui_page, expect="OK effect_open", folder=gui_project)
assert json.loads(gui_recipe.read_bytes()) == saved_gui
gui_player, gui_log = capture_player("vfx-gui-player",
    ["--effect-replay", "--effect", "embers", "-1.6", "0.55", "-5",
     "--effect", "magic", "1.6", "0.55", "-5"], gui_project)
assert "VFX: 2 particle systems, 2 transient lights, 0 failed systems" in gui_log
assert len(gui_player) == len(player_reused) and sum(a != b for a,b in zip(gui_player,player_reused)) > 300
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == gui_before
print("VFX GUI: real controls, validation, discard, undo/redo, save/reopen and rendered Player pixels passed")

# VFX-B.2.2: create two independent templates using the actual GUI, persist
# their registrations and reopen them. No original project files are edited.
template_project = destination / "vfx-template-demo"
if template_project.exists():
    shutil.rmtree(template_project)
shutil.copytree(vfx_project, template_project)
template_level = (template_project / "levels/workshop.json").read_bytes()
template_original = (template_project / "effects/embers.vfx.json").read_bytes()
template_page = ["--click", "Effekte", "--click", "Neue Vorlage"]
capture("vfx-template-editor", [], template_page + ["--click", "Feuer"],
        folder=template_project, size=(1120, 1000))
capture("vfx-template-created", [], template_page + [
    "--click", "Feuer", "--click", "Anlegen und speichern",
    "--click", "Neue Vorlage", "--click", "Funken", "--click", "Anlegen und speichern"],
    folder=template_project, size=(1120, 1000), expect="OK effect_create")
new_manifest = json.loads((template_project / "project.json").read_bytes())
new_assets = {asset["id"]: asset["path"] for asset in new_manifest["assets"]}
assert new_assets["feuer-1"] == "effects/feuer-1.vfx.json"
assert new_assets["funken-1"] == "effects/funken-1.vfx.json"
fire_recipe = json.loads((template_project / new_assets["feuer-1"]).read_bytes())
spark_recipe = json.loads((template_project / new_assets["funken-1"]).read_bytes())
assert fire_recipe["loop"] and fire_recipe["layers"][0]["emitter"]["flame"]
assert not spark_recipe.get("loop", False) and spark_recipe["layers"][0]["emitter"]["streak"] > 0
assert [layer["id"] for layer in fire_recipe["layers"]] == ["flame", "glow"]
assert [layer["id"] for layer in spark_recipe["layers"]] == ["sparks", "glow"]
assert (template_project / "levels/workshop.json").read_bytes() == template_level
assert (template_project / "effects/embers.vfx.json").read_bytes() == template_original
assert not (vfx_project / "effects/feuer-1.vfx.json").exists()
template_pixels, template_log = capture_player("vfx-template-player",
    ["--effect-replay", "--effect", "feuer-1", "-1.6", "0.55", "-5",
     "--effect", "funken-1", "1.6", "0.55", "-5"], template_project)
assert "VFX: 2 particle systems, 2 transient lights, 0 failed systems" in template_log
assert len(template_pixels) == len(player_off) and sum(a != b for a,b in zip(template_pixels,player_off)) > 300
print("VFX templates: actual GUI creation, two independent saved recipes and Player pixels passed")

# VFX-B.2.3: author a freely named layer using real GUI input, reorder,
# remove another layer, undo/redo, save and render the resulting recipe.
structure_project = destination / "vfx-structure-demo"
if structure_project.exists():
    shutil.rmtree(structure_project)
shutil.copytree(vfx_project, structure_project)
structure_recipe = structure_project / "effects/embers.vfx.json"
structure_original = structure_recipe.read_bytes()
structure_manifest = (structure_project / "project.json").read_bytes()
structure_page = gui_page + ["--click", "Schichten verwalten"]
capture("vfx-structure-editor", [], structure_page + [
    "--effect-layer-id", "sparks", "--click", "+ Partikel",
    "--effect-layer-id", "extra-sparks", "--click", "+ Partikel",
    "--effect-layer", "extra-sparks", "--click", "Nach oben", "--click", "Nach oben",
    "--effect-layer-id", "extra-light", "--click", "+ Licht",
    "--effect-layer", "extra-light", "--click", "Schicht entfernen",
    "--click", "Effekt zurück", "--click", "Effekt wiederholen",
    "--click", "Effekt speichern", "--effect-layer", "extra-sparks"],
    folder=structure_project, size=(1120, 1000), expect="ERROR effect_add_layer")
structure_saved = json.loads(structure_recipe.read_bytes())
assert [layer["id"] for layer in structure_saved["layers"]] == ["extra-sparks", "sparks", "glow"]
assert structure_saved["layers"][0]["kind"] == "particles"
assert structure_saved["layers"][1:] == json.loads(structure_original)["layers"]
assert (structure_project / "project.json").read_bytes() == structure_manifest
assert (structure_project / "levels/workshop.json").read_bytes() == vfx_authored
capture("vfx-structure-reopen", [], structure_page + ["--effect-layer", "extra-sparks",
    "--click", "Zurück zu Effekten"], folder=structure_project, size=(1120, 1000))
assert json.loads(structure_recipe.read_bytes()) == structure_saved
structure_pixels, structure_log = capture_player("vfx-structure-player",
    ["--effect-replay", "--effect", "embers", "-1.6", "0.55", "-5",
     "--effect", "magic", "1.6", "0.55", "-5"], structure_project)
assert "VFX: 3 particle systems, 2 transient lights, 0 failed systems" in structure_log
assert len(structure_pixels) == len(player_reused) and sum(a != b for a,b in zip(structure_pixels,player_reused)) > 300
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == structure_original
print("VFX structure: GUI add/move/remove, duplicate rejection, undo/redo, save/reopen and rendered Player pixels passed")

# B.3: preview the *unsaved* recipe on a neutral stage, then save separately.
preview_project = destination / "vfx-preview-demo"
if preview_project.exists():
    shutil.rmtree(preview_project)
shutil.copytree(vfx_project, preview_project)
preview_recipe = preview_project / "effects/embers.vfx.json"
preview_original = preview_recipe.read_bytes()
preview_manifest = (preview_project / "project.json").read_bytes()
preview_start = ['effect_open {"asset":"embers"}', 'effect_preview_start',
                 'effect_preview_pause {"paused":true}']
preview_step = ['effect_preview_step {"ticks":45}']
preview_edits = ['effect_patch_layer {"layer":"sparks","changes":{"color":[0.12,1,0.12,0.65]}}',
                 'effect_patch_layer {"layer":"glow","changes":{"color":[0.1,1,0.2,1]}}']
preview_page = ["--click", "Effekte"]
preview_normal = capture("vfx-preview-original", [*preview_start, *preview_step],
    preview_page, folder=preview_project, size=(1120,1000), expect='"paused":true')
preview_changed = capture("vfx-preview-draft", [*preview_start, *preview_edits, *preview_step],
    preview_page, folder=preview_project, size=(1120,1000), expect='"paused":true')
assert len(preview_normal) == len(preview_changed)
assert sum(a != b for a,b in zip(preview_normal,preview_changed)) > 300, "Unsaved change did not affect 3D pixels"
assert preview_recipe.read_bytes() == preview_original
assert (preview_project / "project.json").read_bytes() == preview_manifest
assert (preview_project / "levels/workshop.json").read_bytes() == vfx_authored
capture("vfx-preview-controls", ['effect_open {"asset":"embers"}'],
    preview_page + ["--click", "Vorschau starten", "--click", "Vorschau Pause",
                    "--click", "Vorschau Weiter", "--click", "Vorschau Stopp"],
    folder=preview_project,size=(1120,1000),expect="OK effect_preview_stop")
capture("vfx-preview-save", [*preview_start,*preview_edits,*preview_step,"effect_save"],
    preview_page,folder=preview_project,size=(1120,1000))
preview_saved, preview_log = capture_player("vfx-preview-player",
    ["--effect-replay","--effect","embers","-1.6","0.55","-5",
     "--effect","magic","1.6","0.55","-5"],preview_project)
assert "VFX: 2 particle systems, 2 transient lights, 0 failed systems" in preview_log
assert len(preview_saved) == len(player_reused) and sum(a != b for a,b in zip(preview_saved,player_reused)) > 300
assert (preview_project / "project.json").read_bytes() == preview_manifest
assert (preview_project / "levels/workshop.json").read_bytes() == vfx_authored
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == preview_original
print("VFX preview: unsaved stage pixels, GUI controls, isolation and saved Player pixels passed")

# C.1: time windows, global duration and loop via real GUI widgets. No
# clipping of other layers, no writes until Save, and two visibly distinct
# phases through the existing preview/Player renderer.
timeline_project = destination / "vfx-timeline-demo"
if timeline_project.exists():
    shutil.rmtree(timeline_project)
shutil.copytree(vfx_project, timeline_project)
timeline_recipe = timeline_project / "effects/embers.vfx.json"
timeline_original = timeline_recipe.read_bytes()
timeline_manifest = (timeline_project / "project.json").read_bytes()
timeline_page = gui_page + ["--click", "Zeitachse"]
timeline_edits = [
    "--effect-time", "duration", "4", "--click", "Dauer übernehmen",
    "--effect-time", "duration", "10", "--click", "Wiederholen", "--click", "Dauer übernehmen",
    "--effect-time", "start", "0.25", "--effect-time", "end", "2", "--click", "Zeitfenster übernehmen",
    "--effect-layer", "glow", "--effect-time", "start", "2.5", "--effect-time", "end", "4",
    "--click", "Zeitfenster übernehmen", "--click", "Effekt zurück", "--click", "Effekt wiederholen"]
capture("vfx-timeline-draft", [], timeline_page + timeline_edits,
        expect="ERROR effect_set_timeline", folder=timeline_project, size=(1120,1000))
assert timeline_recipe.read_bytes() == timeline_original
capture("vfx-timeline-save", [], timeline_page + timeline_edits + ["--click","Effekt speichern"],
        expect="OK effect_save", folder=timeline_project, size=(1120,1000))
timed = json.loads(timeline_recipe.read_bytes())
expected_timing = json.loads(timeline_original)
expected_timing["duration"] = 10
expected_timing.pop("loop", None)
expected_timing["layers"][0].update(start=.25, end=2)
expected_timing["layers"][1].update(start=2.5, end=4)
assert timed == expected_timing, "Timing edit changed unrelated fields"
phase_start = ['effect_open {"asset":"embers"}', 'effect_preview_start', 'effect_preview_pause {"paused":true}']
phase_page = ["--click","Effekte","--click","Zeitachse"]
particles_phase = capture("vfx-timeline-editor", phase_start + ['effect_preview_step {"ticks":45}'],
        phase_page + ["--effect-layer","sparks"], folder=timeline_project, size=(1120,1000))
light_phase = capture("vfx-timeline-light", phase_start + ['effect_preview_step {"ticks":180}'],
        phase_page + ["--effect-layer","glow"], folder=timeline_project, size=(1120,1000))
assert len(particles_phase) == len(light_phase) and sum(a != b for a,b in zip(particles_phase,light_phase)) > 300
timing_pixels, timing_log = capture_player("vfx-timeline-player",
    ["--effect-replay","--effect","embers","-1.6","0.55","-5","--effect","magic","1.6","0.55","-5"],timeline_project)
assert "VFX: 2 particle systems, 1 transient lights, 0 failed systems" in timing_log
assert len(timing_pixels) == len(player_reused) and sum(a != b for a,b in zip(timing_pixels,player_reused)) > 300
assert (timeline_project / "project.json").read_bytes() == timeline_manifest
assert (timeline_project / "levels/workshop.json").read_bytes() == vfx_authored
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == timeline_original
print("VFX timeline: real widgets, rejected shortening, undo/redo, separate phases and Player pixels passed")

# C.2: real text entry and seek button, including a backwards seek. The
# scripted renderer waits for bounded replay frames before capturing.
timing_saved = timeline_recipe.read_bytes()
seek_sparks = capture("vfx-seek-sparks", phase_start,
    phase_page + ["--effect-time","seek","0.75","--click","Springen (s)"],
    expect="OK effect_preview_seek", folder=timeline_project, size=(1120,1000))
seek_light = capture("vfx-seek-light", phase_start,
    phase_page + ["--effect-time","seek","3","--click","Springen (s)"],
    expect="OK effect_preview_seek", folder=timeline_project, size=(1120,1000))
seek_back = capture("vfx-seek-back", phase_start + ['effect_preview_step {"ticks":180}'],
    phase_page + ["--effect-time","seek","0.75","--click","Springen (s)"],
    expect="OK effect_preview_seek", folder=timeline_project, size=(1120,1000))
assert seek_sparks == seek_back, "Backward seek did not reproduce the same framebuffer"
assert sum(a != b for a,b in zip(seek_sparks,seek_light)) > 300, "Seek phases not rendered"
assert timeline_recipe.read_bytes() == timing_saved
assert (timeline_project / "project.json").read_bytes() == timeline_manifest
assert (timeline_project / "levels/workshop.json").read_bytes() == vfx_authored
print("VFX seek: actual GUI, backward deterministic replay, separate phases and no file writes passed")

# C.3.1: light-only preview removes particles from the unsaved draft so
# the viewport difference measures the shared time-dependent light bridge.
curve_project = destination / "vfx-curve-demo"
if curve_project.exists():
    shutil.rmtree(curve_project)
shutil.copytree(vfx_project, curve_project)
curve_recipe = curve_project / "effects/embers.vfx.json"
curve_original = curve_recipe.read_bytes()
curve_manifest = (curve_project / "project.json").read_bytes()
curve_patch = 'effect_patch_layer {"layer":"glow","changes":{"intensityCurve":[[0,0],[0.25,0],[0.5,1],[1,0]]}}'
curve_preview = ['effect_open {"asset":"embers"}', curve_patch,
                 'effect_remove_layer {"layer":"sparks"}', 'effect_preview_start',
                 'effect_preview_pause {"paused":true}']
# The light is off here on purpose: only the grey floor grid is left, with fewer shades than a lit scene.
curve_dark = capture("vfx-curve-dark", curve_preview + ['effect_preview_step {"ticks":60}'],
    phase_page + ["--effect-layer","glow"], expect="OK effect_patch_layer", folder=curve_project, size=(1120,1000), minimum_shades=8)
curve_peak = capture("vfx-curve-peak", curve_preview + ['effect_preview_step {"ticks":240}'],
    phase_page + ["--effect-layer","glow"], expect="OK effect_patch_layer", folder=curve_project, size=(1120,1000))
assert len(curve_dark) == len(curve_peak) and sum(a != b for a,b in zip(curve_dark,curve_peak)) > 300
assert curve_recipe.read_bytes() == curve_original
capture("vfx-curve-save", ['effect_open {"asset":"embers"}', curve_patch, 'effect_save'],
    phase_page, expect="OK effect_save", folder=curve_project, size=(1120,1000))
expected_curve = json.loads(curve_original)
expected_curve["layers"][1]["intensityCurve"] = [[0,0],[0.25,0],[0.5,1],[1,0]]
assert json.loads(curve_recipe.read_bytes()) == expected_curve
curve_pixels, curve_log = capture_player("vfx-curve-player",
    ["--effect-replay","--effect","embers","-1.6","0.55","-5","--effect","magic","1.6","0.55","-5"],curve_project)
assert "VFX: 2 particle systems, 2 transient lights, 0 failed systems" in curve_log
assert len(curve_pixels) == len(player_reused) and sum(a != b for a,b in zip(curve_pixels,player_reused)) > 300
assert (curve_project / "project.json").read_bytes() == curve_manifest
assert (curve_project / "levels/workshop.json").read_bytes() == vfx_authored
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == curve_original
print("VFX light curve: dark/peak viewport, unsaved isolation and saved Player pixels passed")

# C.3.3: isolate particle births on the neutral preview stage. A zero
# factor changes the birth rate, not the layer lifetime or the light system.
emission_project = destination / "vfx-emission-demo"
if emission_project.exists():
    shutil.rmtree(emission_project)
shutil.copytree(vfx_project, emission_project)
emission_recipe = emission_project / "effects/embers.vfx.json"
emission_original = emission_recipe.read_bytes()
emission_manifest = (emission_project / "project.json").read_bytes()
emission_patch = 'effect_patch_layer {"layer":"sparks","changes":{"emissionCurve":[[0,0],[0.25,0],[0.5,1],[1,1]]}}'
emission_preview = ['effect_open {"asset":"embers"}', emission_patch,
                    'effect_remove_layer {"layer":"glow"}', 'effect_preview_start',
                    'effect_preview_pause {"paused":true}']
emission_quiet = capture("vfx-emission-quiet", emission_preview + ['effect_preview_step {"ticks":60}'],
    phase_page + ["--effect-layer","sparks"], expect="OK effect_patch_layer", folder=emission_project, size=(1120,1000), minimum_shades=8)
emission_peak = capture("vfx-emission-peak", emission_preview + ['effect_preview_step {"ticks":240}'],
    phase_page + ["--effect-layer","sparks"], expect="OK effect_patch_layer", folder=emission_project, size=(1120,1000))
assert len(emission_quiet) == len(emission_peak) and sum(a != b for a,b in zip(emission_quiet,emission_peak)) > 300
assert emission_recipe.read_bytes() == emission_original
capture("vfx-emission-save", ['effect_open {"asset":"embers"}', emission_patch, 'effect_undo', 'effect_redo', 'effect_save'],
    phase_page, expect="OK effect_save", folder=emission_project, size=(1120,1000))
expected_emission = json.loads(emission_original)
expected_emission["layers"][0]["emissionCurve"] = [[0,0],[0.25,0],[0.5,1],[1,1]]
assert json.loads(emission_recipe.read_bytes()) == expected_emission
emission_pixels, emission_log = capture_player("vfx-emission-player",
    ["--effect-replay","--effect","embers","-1.6","0.55","-5","--effect","magic","1.6","0.55","-5"],emission_project)
assert "VFX: 2 particle systems, 2 transient lights, 0 failed systems" in emission_log
assert len(emission_pixels) == len(player_reused) and sum(a != b for a,b in zip(emission_pixels,player_reused)) > 300
assert (emission_project / "project.json").read_bytes() == emission_manifest
assert (emission_project / "levels/workshop.json").read_bytes() == vfx_authored
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == emission_original
print("VFX emission curve: quiet/active viewport, draft isolation, Undo/Redo and stored Player pixels passed")

# C.3.2: operate the actual curve page, including its preset, interior keys,
# rejected order, Undo/Redo, and preview seek. The console only isolates the
# light for the first two captures; the curve edits all use native UI events.
curve_ui_project = destination / "vfx-curve-ui-demo"
if curve_ui_project.exists():
    shutil.rmtree(curve_ui_project)
shutil.copytree(vfx_project, curve_ui_project)
curve_ui_recipe = curve_ui_project / "effects/embers.vfx.json"
curve_ui_original = curve_ui_recipe.read_bytes()
curve_ui_manifest = (curve_ui_project / "project.json").read_bytes()
curve_ui_page = ["--click", "Effekte", "--effect-layer", "glow", "--click", "Lichtkurve"]
curve_ui_edits = [
    "--click", "Lichtpuls", "--click", "Konstant", "--click", "Effekt zurück",
    "--click", "Nächster Punkt", "--click", "Punkt hinzufügen",
    "--effect-curve", "progress", "0.25", "--click", "Punkt übernehmen",
    "--effect-curve", "progress", "0.75", "--effect-curve", "factor", "0.25",
    "--click", "Punkt übernehmen", "--click", "Punkt entfernen",
    "--click", "Effekt zurück", "--click", "Effekt wiederholen", "--click", "Effekt zurück",
    "--click", "Nächster Punkt"]
curve_ui_preview = ["--click", "Vorschau starten", "--click", "Vorschau Pause",
                    "--effect-curve", "seek"]
curve_ui_light_only = ['effect_open {"asset":"embers"}', 'effect_remove_layer {"layer":"sparks"}']
curve_ui_dark = capture("vfx-curve-ui-dark", curve_ui_light_only,
    curve_ui_page + curve_ui_edits + curve_ui_preview + ["0", "--click", "Springen (s)"],
    expect="ERROR effect_patch_layer", folder=curve_ui_project, size=(1120,1000), minimum_shades=8)
assert curve_ui_recipe.read_bytes() == curve_ui_original
curve_ui_peak = capture("vfx-curve-ui-peak", curve_ui_light_only,
    curve_ui_page + curve_ui_edits + curve_ui_preview + ["4", "--click", "Springen (s)"],
    expect="OK effect_preview_seek", folder=curve_ui_project, size=(1120,1000))
assert len(curve_ui_dark) == len(curve_ui_peak) and sum(a != b for a,b in zip(curve_ui_dark,curve_ui_peak)) > 300
assert curve_ui_recipe.read_bytes() == curve_ui_original
capture("vfx-curve-ui-save", ['effect_open {"asset":"embers"}'],
    curve_ui_page + curve_ui_edits + ["--click", "Effekt speichern"],
    expect="OK effect_save", folder=curve_ui_project, size=(1120,1000))
expected_curve_ui = json.loads(curve_ui_original)
expected_curve_ui["layers"][1]["intensityCurve"] = [[0,0],[0.5,1],[0.75,0.25],[1,0]]
assert json.loads(curve_ui_recipe.read_bytes()) == expected_curve_ui, "Curve page changed unrelated fields or point order"
capture("vfx-curve-ui-reopen", ['effect_open {"asset":"embers"}'], curve_ui_page,
    folder=curve_ui_project, size=(1120,1000))
assert json.loads(curve_ui_recipe.read_bytes()) == expected_curve_ui
curve_ui_pixels, curve_ui_log = capture_player("vfx-curve-ui-player",
    ["--effect-replay","--effect","embers","-1.6","0.55","-5","--effect","magic","1.6","0.55","-5"],curve_ui_project)
assert "VFX: 2 particle systems, 2 transient lights, 0 failed systems" in curve_ui_log
assert len(curve_ui_pixels) == len(player_reused) and sum(a != b for a,b in zip(curve_ui_pixels,player_reused)) > 300
assert (curve_ui_project / "project.json").read_bytes() == curve_ui_manifest
assert (curve_ui_project / "levels/workshop.json").read_bytes() == vfx_authored
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == curve_ui_original
print("VFX curve page: real point controls, rejection, undo/redo, seek pixels and stored Player passed")

# C.3.4: operate the same native curve controls on a particle layer.
# Only the preview isolation uses the console; all curve edits, invalid
# ordering, history, scrubbing and save are exercised through the GUI.
emission_ui_project = destination / "vfx-emission-ui-demo"
if emission_ui_project.exists():
    shutil.rmtree(emission_ui_project)
shutil.copytree(vfx_project, emission_ui_project)
emission_ui_recipe = emission_ui_project / "effects/embers.vfx.json"
emission_ui_original = emission_ui_recipe.read_bytes()
emission_ui_manifest = (emission_ui_project / "project.json").read_bytes()
emission_ui_page = ["--click", "Effekte", "--effect-layer", "sparks", "--click", "Emissionskurve"]
emission_ui_edits = [
    "--click", "Ansteigen", "--click", "Konstant", "--click", "Effekt zurück",
    "--click", "Nächster Punkt", "--click", "Punkt hinzufügen",
    "--effect-curve", "progress", "0.125", "--click", "Punkt übernehmen",
    "--effect-curve", "progress", "0.375", "--effect-curve", "factor", "0.25",
    "--click", "Punkt übernehmen", "--click", "Punkt entfernen",
    "--click", "Effekt zurück", "--click", "Effekt wiederholen", "--click", "Effekt zurück",
    "--click", "Nächster Punkt"]
emission_ui_particle_only = ['effect_open {"asset":"embers"}', 'effect_remove_layer {"layer":"glow"}']
emission_ui_preview = ["--click", "Vorschau starten", "--click", "Vorschau Pause",
                       "--effect-curve", "seek"]
emission_ui_quiet = capture("vfx-emission-ui-quiet", emission_ui_particle_only,
    emission_ui_page + emission_ui_edits + emission_ui_preview + ["1", "--click", "Springen (s)"],
    expect="ERROR effect_patch_layer", folder=emission_ui_project, size=(1120,1000), minimum_shades=8)
assert emission_ui_recipe.read_bytes() == emission_ui_original
emission_ui_peak = capture("vfx-emission-ui-peak", emission_ui_particle_only,
    emission_ui_page + emission_ui_edits + emission_ui_preview + ["4", "--click", "Springen (s)"],
    expect="OK effect_preview_seek", folder=emission_ui_project, size=(1120,1000))
assert len(emission_ui_quiet) == len(emission_ui_peak) and sum(a != b for a,b in zip(emission_ui_quiet,emission_ui_peak)) > 300
assert emission_ui_recipe.read_bytes() == emission_ui_original
capture("vfx-emission-ui-save", ['effect_open {"asset":"embers"}'],
    emission_ui_page + emission_ui_edits + ["--click", "Effekt speichern"],
    expect="OK effect_save", folder=emission_ui_project, size=(1120,1000))
expected_emission_ui = json.loads(emission_ui_original)
expected_emission_ui["layers"][0]["emissionCurve"] = [[0,0],[0.25,0],[0.375,0.25],[0.5,1],[1,1]]
assert json.loads(emission_ui_recipe.read_bytes()) == expected_emission_ui, "Emission page modified unrelated recipe fields"
capture("vfx-emission-ui-reopen", ['effect_open {"asset":"embers"}'], emission_ui_page,
    folder=emission_ui_project, size=(1120,1000))
assert json.loads(emission_ui_recipe.read_bytes()) == expected_emission_ui
emission_ui_pixels, emission_ui_log = capture_player("vfx-emission-ui-player",
    ["--effect-replay","--effect","embers","-1.6","0.55","-5","--effect","magic","1.6","0.55","-5"],emission_ui_project)
assert "VFX: 2 particle systems, 2 transient lights, 0 failed systems" in emission_ui_log
assert len(emission_ui_pixels) == len(player_reused) and sum(a != b for a,b in zip(emission_ui_pixels,player_reused)) > 300
assert (emission_ui_project / "project.json").read_bytes() == emission_ui_manifest
assert (emission_ui_project / "levels/workshop.json").read_bytes() == vfx_authored
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == emission_ui_original
print("VFX emission curve page: native edits, rejection, undo/redo, seek pixels and stored Player passed")

# C.3.5: size over individual particle age uses the same native curve
# page, but the same seek time must now render different billboard sizes.
# Both previews isolate particles and use the same emission and simulation.
size_ui_project = destination / "vfx-size-ui-demo"
if size_ui_project.exists():
    shutil.rmtree(size_ui_project)
shutil.copytree(vfx_project, size_ui_project)
size_ui_recipe = size_ui_project / "effects/embers.vfx.json"
size_ui_original = size_ui_recipe.read_bytes()
size_ui_manifest = (size_ui_project / "project.json").read_bytes()
size_ui_page = ["--click", "Effekte", "--effect-layer", "sparks", "--click", "Größenkurve"]
size_ui_edits = [
    "--click", "Schrumpfen", "--click", "Konstant", "--click", "Effekt zurück",
    "--click", "Nächster Punkt", "--click", "Punkt hinzufügen",
    "--effect-curve", "progress", "0.5", "--click", "Punkt übernehmen",
    "--effect-curve", "progress", "0.75", "--effect-curve", "factor", "0.125",
    "--click", "Punkt übernehmen", "--click", "Punkt entfernen",
    "--click", "Effekt zurück", "--click", "Effekt wiederholen", "--click", "Effekt zurück",
    "--click", "Nächster Punkt"]
size_ui_particle_only = ['effect_open {"asset":"embers"}', 'effect_remove_layer {"layer":"glow"}']
size_ui_preview = ["--click", "Vorschau starten", "--click", "Vorschau Pause",
                   "--effect-curve", "seek", "1", "--click", "Springen (s)"]
size_ui_full = capture("vfx-size-ui-full", size_ui_particle_only,
    size_ui_page + size_ui_preview, expect="OK effect_preview_seek",
    folder=size_ui_project, size=(1120,1000))
assert size_ui_recipe.read_bytes() == size_ui_original
size_ui_shrink = capture("vfx-size-ui-shrink", size_ui_particle_only,
    size_ui_page + size_ui_edits + size_ui_preview, expect=("ERROR effect_patch_layer", "OK effect_preview_seek"),
    folder=size_ui_project, size=(1120,1000))
assert len(size_ui_full) == len(size_ui_shrink) and sum(a != b for a,b in zip(size_ui_full,size_ui_shrink)) > 300
assert size_ui_recipe.read_bytes() == size_ui_original
capture("vfx-size-ui-save", ['effect_open {"asset":"embers"}'],
    size_ui_page + size_ui_edits + ["--click", "Effekt speichern"],
    expect="OK effect_save", folder=size_ui_project, size=(1120,1000))
expected_size_ui = json.loads(size_ui_original)
expected_size_ui["layers"][0]["sizeOverLife"] = [[0,1],[0.5,0.5],[0.75,0.125],[1,0]]
assert json.loads(size_ui_recipe.read_bytes()) == expected_size_ui, "Size page changed unrelated recipe fields"
capture("vfx-size-ui-reopen", ['effect_open {"asset":"embers"}'], size_ui_page,
    folder=size_ui_project, size=(1120,1000))
assert json.loads(size_ui_recipe.read_bytes()) == expected_size_ui
size_ui_pixels, size_ui_log = capture_player("vfx-size-ui-player",
    ["--effect-replay","--effect","embers","-1.6","0.55","-5","--effect","magic","1.6","0.55","-5"],size_ui_project)
assert "VFX: 2 particle systems, 2 transient lights, 0 failed systems" in size_ui_log
assert len(size_ui_pixels) == len(player_reused) and sum(a != b for a,b in zip(size_ui_pixels,player_reused)) > 300
assert (size_ui_project / "project.json").read_bytes() == size_ui_manifest
assert (size_ui_project / "levels/workshop.json").read_bytes() == vfx_authored
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == size_ui_original
print("VFX size over life: native edits, equal-time preview, history and stored Player pixels passed")


# C.3.6: the shared native curve page now modulates opacity over each
# particle's age. Same seed, time, size and emission, only opacity differs.
alpha_ui_project = destination / "vfx-alpha-ui-demo"
if alpha_ui_project.exists():
    shutil.rmtree(alpha_ui_project)
shutil.copytree(vfx_project, alpha_ui_project)
alpha_ui_recipe = alpha_ui_project / "effects/embers.vfx.json"
alpha_ui_original = alpha_ui_recipe.read_bytes()
alpha_ui_manifest = (alpha_ui_project / "project.json").read_bytes()
alpha_ui_page = ["--click", "Effekte", "--effect-layer", "sparks", "--click", "Deckkraftkurve"]
alpha_ui_edits = [
    "--click", "Ein/Ausblenden", "--click", "Konstant", "--click", "Effekt zurück",
    "--click", "Nächster Punkt", "--click", "Punkt hinzufügen",
    "--effect-curve", "progress", "0.5", "--click", "Punkt übernehmen",
    "--effect-curve", "progress", "0.75", "--effect-curve", "factor", "0.125",
    "--click", "Punkt übernehmen", "--click", "Punkt entfernen",
    "--click", "Effekt zurück", "--click", "Effekt wiederholen", "--click", "Effekt zurück",
    "--click", "Nächster Punkt"]
alpha_ui_particle_only = ['effect_open {"asset":"embers"}', 'effect_remove_layer {"layer":"glow"}']
alpha_ui_preview = ["--click", "Vorschau starten", "--click", "Vorschau Pause",
                    "--effect-curve", "seek", "1", "--click", "Springen (s)"]
alpha_ui_full = capture("vfx-alpha-ui-full", alpha_ui_particle_only,
    alpha_ui_page + alpha_ui_preview, expect="OK effect_preview_seek",
    folder=alpha_ui_project, size=(1120,1000))
assert alpha_ui_recipe.read_bytes() == alpha_ui_original
alpha_ui_fade = capture("vfx-alpha-ui-fade", alpha_ui_particle_only,
    alpha_ui_page + alpha_ui_edits + alpha_ui_preview, expect=("ERROR effect_patch_layer", "OK effect_preview_seek"),
    folder=alpha_ui_project, size=(1120,1000))
assert len(alpha_ui_full) == len(alpha_ui_fade)
assert sum(a > b for a,b in zip(alpha_ui_full,alpha_ui_fade)) > 300, "Opacity curve did not darken particle pixels"
assert alpha_ui_recipe.read_bytes() == alpha_ui_original
capture("vfx-alpha-ui-save", ['effect_open {"asset":"embers"}'],
    alpha_ui_page + alpha_ui_edits + ["--click", "Effekt speichern"],
    expect="OK effect_save", folder=alpha_ui_project, size=(1120,1000))
expected_alpha_ui = json.loads(alpha_ui_original)
expected_alpha_ui["layers"][0]["alphaOverLife"] = [[0,0],[0.5,1],[0.75,0.125],[1,0]]
assert json.loads(alpha_ui_recipe.read_bytes()) == expected_alpha_ui, "Opacity page changed unrelated recipe fields"
capture("vfx-alpha-ui-reopen", ['effect_open {"asset":"embers"}'], alpha_ui_page,
    folder=alpha_ui_project, size=(1120,1000))
assert json.loads(alpha_ui_recipe.read_bytes()) == expected_alpha_ui
alpha_ui_pixels, alpha_ui_log = capture_player("vfx-alpha-ui-player",
    ["--effect-replay","--effect","embers","-1.6","0.55","-5","--effect","magic","1.6","0.55","-5"],alpha_ui_project)
assert "VFX: 2 particle systems, 2 transient lights, 0 failed systems" in alpha_ui_log
assert len(alpha_ui_pixels) == len(player_reused) and sum(a != b for a,b in zip(alpha_ui_pixels,player_reused)) > 300
assert (alpha_ui_project / "project.json").read_bytes() == alpha_ui_manifest
assert (alpha_ui_project / "levels/workshop.json").read_bytes() == vfx_authored
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == alpha_ui_original
print("VFX opacity over life: native edits, equal-time preview, history and stored Player pixels passed")

# C.3.7: RGB modulation uses the same particles at the same age. Edit one
# selected channel at a time; all other components retain their exact values.
color_ui_project = destination / "vfx-color-ui-demo"
if color_ui_project.exists():
    shutil.rmtree(color_ui_project)
shutil.copytree(vfx_project, color_ui_project)
color_ui_recipe = color_ui_project / "effects/embers.vfx.json"
color_ui_original = color_ui_recipe.read_bytes()
color_ui_manifest = (color_ui_project / "project.json").read_bytes()
color_ui_page = ["--click", "Effekte", "--effect-layer", "sparks", "--click", "Farbkurve"]
color_ui_edits = [
    "--click", "Rot ausblenden", "--click", "Konstant", "--click", "Effekt zurück",
    "--click", "Nächster Punkt", "--click", "Punkt hinzufügen",
    "--effect-curve", "progress", "0.5", "--click", "Punkt übernehmen",
    "--effect-curve", "progress", "0.75", "--effect-curve", "factor", "0.125",
    "--click", "Punkt übernehmen",
    "--click", "Grün (G)", "--effect-curve", "factor", "0.625", "--click", "Punkt übernehmen",
    "--click", "Effekt zurück", "--click", "Effekt wiederholen", "--click", "Effekt zurück",
    "--click", "Blau (B)", "--effect-curve", "factor", "0.5", "--click", "Punkt übernehmen",
    "--click", "Effekt zurück", "--click", "Rot (R)"]
color_ui_particle_only = ['effect_open {"asset":"embers"}', 'effect_remove_layer {"layer":"glow"}']
color_ui_preview = ["--click", "Vorschau starten", "--click", "Vorschau Pause",
                    "--effect-curve", "seek", "1", "--click", "Springen (s)"]
color_ui_full = capture("vfx-color-ui-full", color_ui_particle_only,
    color_ui_page + color_ui_preview, expect="OK effect_preview_seek",
    folder=color_ui_project, size=(1120,1000))
assert color_ui_recipe.read_bytes() == color_ui_original
color_ui_tinted = capture("vfx-color-ui-tinted", color_ui_particle_only,
    color_ui_page + color_ui_edits + color_ui_preview, expect=("ERROR effect_patch_layer", "OK effect_preview_seek"),
    folder=color_ui_project, size=(1120,1000))
assert len(color_ui_full) == len(color_ui_tinted)
assert sum(a > b for a,b in zip(color_ui_full[::3],color_ui_tinted[::3])) > 300, "RGB curve did not reduce red particle pixels"
assert color_ui_full[1::3] == color_ui_tinted[1::3], "RGB curve unexpectedly changed green pixels"
assert color_ui_full[2::3] == color_ui_tinted[2::3], "RGB curve unexpectedly changed blue pixels"
assert color_ui_recipe.read_bytes() == color_ui_original
capture("vfx-color-ui-save", ['effect_open {"asset":"embers"}'],
    color_ui_page + color_ui_edits + ["--click", "Effekt speichern"],
    expect="OK effect_save", folder=color_ui_project, size=(1120,1000))
expected_color_ui = json.loads(color_ui_original)
expected_color_ui["layers"][0]["colorOverLife"] = [[0,1,1,1],[0.5,0,1,1],[0.75,0.125,1,1],[1,0,1,1]]
assert json.loads(color_ui_recipe.read_bytes()) == expected_color_ui, "RGB page changed unrelated recipe fields"
capture("vfx-color-ui-reopen", ['effect_open {"asset":"embers"}'], color_ui_page,
    folder=color_ui_project, size=(1120,1000))
assert json.loads(color_ui_recipe.read_bytes()) == expected_color_ui
color_ui_pixels, color_ui_log = capture_player("vfx-color-ui-player",
    ["--effect-replay","--effect","embers","-1.6","0.55","-5","--effect","magic","1.6","0.55","-5"],color_ui_project)
assert "VFX: 2 particle systems, 2 transient lights, 0 failed systems" in color_ui_log
assert len(color_ui_pixels) == len(player_reused) and sum(a != b for a,b in zip(color_ui_pixels,player_reused)) > 300
assert (color_ui_project / "project.json").read_bytes() == color_ui_manifest
assert (color_ui_project / "levels/workshop.json").read_bytes() == vfx_authored
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == color_ui_original
print("VFX RGB over life: native channel edits, equal-time preview, history and stored Player pixels passed")

# C.4.1: discrete births at zero continuous rate. Isolate the particle
# layer in the unsaved draft, then replay the same time and save the full
# recipe (including light). The real Player uses that same recipe and sink.
burst_project = destination / "vfx-burst-demo"
if burst_project.exists():
    shutil.rmtree(burst_project)
shutil.copytree(vfx_project, burst_project)
burst_recipe = burst_project / "effects/embers.vfx.json"
burst_original = burst_recipe.read_bytes()
burst_manifest = (burst_project / "project.json").read_bytes()
burst_patch = 'effect_patch_layer {"layer":"sparks","changes":{"emissionCurve":[[0,0],[1,0]],"bursts":[[0.5,160],[2,160]]}}'
burst_preview = ['effect_open {"asset":"embers"}', burst_patch,
                 'effect_remove_layer {"layer":"glow"}', 'effect_preview_start',
                 'effect_preview_pause {"paused":true}']
burst_quiet = capture("vfx-burst-quiet", burst_preview + ['effect_preview_step {"ticks":15}'],
    phase_page + ["--effect-layer","sparks"], expect="OK effect_patch_layer", folder=burst_project,
    size=(1120,1000), minimum_shades=8)
burst_seek = phase_page + ["--effect-layer","sparks","--effect-time","seek","0.75","--click","Springen (s)"]
burst_peak = capture("vfx-burst-peak", burst_preview, burst_seek, expect="OK effect_preview_seek",
    folder=burst_project, size=(1120,1000))
burst_replay = capture("vfx-burst-replay", burst_preview + ['effect_preview_step {"ticks":90}'],
    burst_seek, expect="OK effect_preview_seek", folder=burst_project, size=(1120,1000))
assert burst_peak == burst_replay, "Burst backward seek did not reproduce the same framebuffer"
assert len(burst_quiet) == len(burst_peak) and sum(a != b for a,b in zip(burst_quiet,burst_peak)) > 300
assert burst_recipe.read_bytes() == burst_original
capture("vfx-burst-save", ['effect_open {"asset":"embers"}', burst_patch, 'effect_undo', 'effect_redo', 'effect_save'],
    phase_page, expect=("OK effect_undo","OK effect_redo","OK effect_save"), folder=burst_project, size=(1120,1000))
expected_burst = json.loads(burst_original)
expected_burst["layers"][0].update(emissionCurve=[[0,0],[1,0]],bursts=[[0.5,160],[2,160]])
assert json.loads(burst_recipe.read_bytes()) == expected_burst
burst_pixels, burst_log = capture_player("vfx-burst-player",
    ["--ticks","60","--effect-replay","--effect","embers","-1.6","0.55","-5","--effect","magic","1.6","0.55","-5"],
    burst_project)
assert "VFX: 2 particle systems, 2 transient lights, 0 failed systems" in burst_log
assert len(burst_pixels) == len(player_reused) and sum(a != b for a,b in zip(burst_pixels,player_reused)) > 300
assert (burst_project / "project.json").read_bytes() == burst_manifest
assert (burst_project / "levels/workshop.json").read_bytes() == vfx_authored
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == burst_original
print("VFX spawn bursts: zero rate, quiet/burst/replay viewport, history and stored Player pixels passed")

# C.4.2: native burst list edits for both insertion and existing rows.
# The same deterministic preview and Player recipe are used; no console
# command writes the bursts themselves in this test.
burst_ui_project = destination / "vfx-burst-ui-demo"
if burst_ui_project.exists():
    shutil.rmtree(burst_ui_project)
shutil.copytree(vfx_project, burst_ui_project)
burst_ui_recipe = burst_ui_project / "effects/embers.vfx.json"
burst_ui_original = burst_ui_recipe.read_bytes()
burst_ui_manifest = (burst_ui_project / "project.json").read_bytes()
burst_ui_setup = ['effect_open {"asset":"embers"}',
                  'effect_patch_layer {"layer":"sparks","changes":{"emissionCurve":[[0,0],[1,0]]}}']
burst_ui_page = ["--click", "Effekte", "--effect-layer", "sparks", "--click", "Spawn-Bursts"]
burst_ui_edits = [
    "--effect-burst", "seconds", "0.5", "--effect-burst", "count", "160", "--click", "Stoß hinzufügen",
    "--effect-burst", "seconds", "2", "--click", "Stoß hinzufügen",
    "--effect-burst", "seconds", "0.5", "--click", "Stoß übernehmen", # duplicate rejected
    "--effect-burst", "count", "2.5", "--click", "Stoß übernehmen", # fraction rejected
    "--click", "Voriger Stoß", "--effect-burst", "count", "128", "--click", "Stoß übernehmen",
    "--click", "Effekt zurück", "--click", "Effekt wiederholen", "--click", "Effekt zurück",
    "--click", "Nächster Stoß", "--click", "Stoß entfernen", "--click", "Effekt zurück",
    "--click", "Nächster Stoß"]  # second row selected again after undo
burst_ui_preview = ["--click", "Vorschau starten", "--click", "Vorschau Pause"]
burst_ui_particle_only = burst_ui_setup + ['effect_remove_layer {"layer":"glow"}']
burst_ui_quiet = capture("vfx-burst-ui-quiet", burst_ui_particle_only,
    burst_ui_page + burst_ui_edits + burst_ui_preview +
    ["--effect-burst", "seek", "0.25", "--click", "Springen (s)"],
    expect=("ERROR effect_patch_layer", "OK effect_preview_seek"),
    folder=burst_ui_project, size=(1120,1000), minimum_shades=8)
burst_ui_peak = capture("vfx-burst-ui-peak", burst_ui_particle_only,
    burst_ui_page + burst_ui_edits + burst_ui_preview +
    ["--effect-burst", "seek", "0.75", "--click", "Springen (s)"],
    expect=("ERROR effect_patch_layer", "OK effect_preview_seek"),
    folder=burst_ui_project, size=(1120,1000))
assert len(burst_ui_quiet) == len(burst_ui_peak) and sum(a != b for a,b in zip(burst_ui_quiet,burst_ui_peak)) > 300
assert burst_ui_peak == burst_peak, "Native burst edits did not match the existing MCP recipe preview"
assert burst_ui_recipe.read_bytes() == burst_ui_original
capture("vfx-burst-ui-save", burst_ui_setup,
    burst_ui_page + burst_ui_edits + ["--click", "Effekt speichern"],
    expect=("ERROR effect_patch_layer","OK effect_save"), folder=burst_ui_project, size=(1120,1000))
assert json.loads(burst_ui_recipe.read_bytes()) == expected_burst, "Burst UI changed unrelated recipe fields"
capture("vfx-burst-ui-reopen", ['effect_open {"asset":"embers"}'], burst_ui_page,
    folder=burst_ui_project, size=(1120,1000))
assert json.loads(burst_ui_recipe.read_bytes()) == expected_burst
burst_ui_pixels, burst_ui_log = capture_player("vfx-burst-ui-player",
    ["--ticks","60","--effect-replay","--effect","embers","-1.6","0.55","-5","--effect","magic","1.6","0.55","-5"],
    burst_ui_project)
assert "VFX: 2 particle systems, 2 transient lights, 0 failed systems" in burst_ui_log
assert burst_ui_pixels == burst_pixels, "Saved GUI and MCP burst recipes did not produce identical Player pixels"
assert (burst_ui_project / "project.json").read_bytes() == burst_ui_manifest
assert (burst_ui_project / "levels/workshop.json").read_bytes() == vfx_authored
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == burst_ui_original
print("VFX native burst list: insertion, edit, invalid count, removal, history, save/reopen and matching Player pixels passed")

# C.5.3: author a static trail/beam through the common draft, with no
# particle/light layers to mask the ribbon's contribution to the framebuffer.
ribbon_project = destination / "vfx-ribbon-demo"
if ribbon_project.exists():
    shutil.rmtree(ribbon_project)
shutil.copytree(vfx_project, ribbon_project)
ribbon_file = ribbon_project / "effects/embers.vfx.json"
ribbon_original = ribbon_file.read_bytes()
ribbon_manifest = (ribbon_project / "project.json").read_bytes()
ribbon_definition = {"formatVersion":1,"name":"Ribbon","duration":3,"layers":[
    {"id":"beam","kind":"trail","start":0.5,"end":2,"color":[0.1,1,1,1],
     "ribbon":{"points":[[-1,0.6,0],[0,1.6,0],[1,0.6,0]],"width":0.35,"blend":"alpha"}}]}
ribbon_setup = ['effect_open {"asset":"embers"}',
                "effect_replace " + json.dumps({"definition":ribbon_definition})]
ribbon_preview = ribbon_setup + ['effect_preview_start','effect_preview_pause {"paused":true}']
ribbon_quiet = capture("vfx-ribbon-quiet", ribbon_preview + ['effect_preview_step {"ticks":15}'],
    phase_page, expect="OK effect_replace", folder=ribbon_project, size=(1120,1000), minimum_shades=8)
ribbon_peak = capture("vfx-ribbon-peak", ribbon_preview + ['effect_preview_step {"ticks":60}'],
    phase_page, expect="OK effect_replace", folder=ribbon_project, size=(1120,1000))
assert sum(a != b for a,b in zip(ribbon_quiet,ribbon_peak)) > 300, "Ribbon did not change preview pixels"
ribbon_replay = capture("vfx-ribbon-replay", ribbon_preview + ['effect_preview_step {"ticks":150}'],
    phase_page + ["--effect-time","seek","1","--click","Springen (s)"],
    expect="OK effect_preview_seek", folder=ribbon_project, size=(1120,1000))
assert ribbon_replay == ribbon_peak, "Ribbon seek did not reproduce the same picture"
assert ribbon_file.read_bytes() == ribbon_original
capture("vfx-ribbon-save", ribbon_setup + ['effect_undo','effect_redo','effect_save'],
    phase_page, expect=("OK effect_undo","OK effect_redo","OK effect_save"), folder=ribbon_project, size=(1120,1000))
assert json.loads(ribbon_file.read_bytes()) == ribbon_definition
for quality in ("standard","high"):
    settings = ["--quality",quality,"--ticks","60"]
    ribbon_off, off_log = capture_player("vfx-ribbon-"+quality+"-off", settings, ribbon_project)
    ribbon_on, on_log = capture_player("vfx-ribbon-"+quality, settings +
        ["--effect","embers","-1.6","0.55","-5"], ribbon_project)
    assert "High quality not available" not in on_log and "High quality not available" not in off_log
    assert len(ribbon_on)==len(ribbon_off) and sum(a != b for a,b in zip(ribbon_on,ribbon_off))>300, quality
assert (ribbon_project / "project.json").read_bytes() == ribbon_manifest
assert (ribbon_project / "levels/workshop.json").read_bytes() == vfx_authored
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == ribbon_original
print("VFX ribbon: timed preview, replay, history, saved standard/high Player pixels and isolation passed")

# C.8: a band behind a moving effect, made with real clicks; the preview flies in a circle to show it.
comet = destination / "vfx-comet-demo"
shutil.copytree(vfx_project, comet, dirs_exist_ok=True)
comet_definition = {"formatVersion":1,"name":"Comet","duration":3,"loop":True,"layers":[
    {"id":"tail","kind":"trail","start":0,"end":3,"color":[0.4,0.75,1,0.9]}]}
comet_setup = ['effect_open {"asset":"embers"}', "effect_replace " + json.dumps({"definition":comet_definition})]
comet_page = ["--click","Effekte","--effect-layer","tail","--click","Pfadpunkte","--click","Spur anlegen","--click","Effekt speichern",
              "--click","Vorschau starten","--effect-ribbon","seek","1.6","--click","Springen (s)"]
capture("vfx-comet", comet_setup, comet_page, expect=("OK effect_save","OK effect_preview_seek"), folder=comet, size=(1600,1000))
assert json.loads((comet / "effects/embers.vfx.json").read_bytes())["layers"][0]["ribbon"]["seconds"] == 0.4
print("VFX trail: a moving band made, saved and previewed")

# C.5.4: native point-list edits use the same validated trail recipe.
ribbon_ui_project = destination / "vfx-ribbon-ui-demo"
if ribbon_ui_project.exists():
    shutil.rmtree(ribbon_ui_project)
shutil.copytree(vfx_project, ribbon_ui_project)
ribbon_ui_file = ribbon_ui_project / "effects/embers.vfx.json"
ribbon_ui_original = ribbon_ui_file.read_bytes()
ribbon_ui_manifest = (ribbon_ui_project / "project.json").read_bytes()
ribbon_ui_definition = json.loads(json.dumps(ribbon_definition))
del ribbon_ui_definition["layers"][0]["ribbon"]
ribbon_ui_setup = ['effect_open {"asset":"embers"}',
                   "effect_replace " + json.dumps({"definition":ribbon_ui_definition})]
ribbon_ui_page = ["--click","Effekte","--effect-layer","beam","--click","Pfadpunkte"]
ribbon_ui_edits = [
    "--click","Strahl anlegen",
    "--effect-ribbon","y","0.6","--click","Punkt übernehmen",
    "--effect-ribbon","x","0","--effect-ribbon","y","1.6","--click","Punkt einfügen",
    "--effect-ribbon","x","1001","--click","Punkt übernehmen",  # common validation rejects
    "--click","Nächster Punkt","--effect-ribbon","y","0.6","--click","Punkt übernehmen",
    "--effect-ribbon","width","0.35","--click","Breite übernehmen",
    "--click","Leuchtend","--click","Effekt zurück","--click","Effekt wiederholen","--click","Effekt zurück",
    "--click","Voriger Punkt","--click","Punkt entfernen","--click","Effekt zurück",
    "--click","Pfad leeren","--click","Effekt zurück"]
ribbon_ui_preview = ribbon_ui_page + ribbon_ui_edits + [
    "--click","Vorschau starten","--click","Vorschau Pause"]
for name, seconds, expected in (("quiet","0.25",ribbon_quiet),("peak","1",ribbon_peak)):
    pixels = capture("vfx-ribbon-ui-"+name, ribbon_ui_setup,
        ribbon_ui_preview + ["--effect-ribbon","seek",seconds,"--click","Springen (s)"],
        expect=("ERROR effect_patch_layer","OK effect_preview_seek"),
        folder=ribbon_ui_project,size=(1120,1000),minimum_shades=8 if name=="quiet" else 30)
    assert pixels == expected, "GUI ribbon preview differs from MCP recipe: "+name
assert ribbon_ui_file.read_bytes() == ribbon_ui_original
capture("vfx-ribbon-ui-save",ribbon_ui_setup,ribbon_ui_page+ribbon_ui_edits+["--click","Effekt speichern"],
    expect=("ERROR effect_patch_layer","OK effect_save"),folder=ribbon_ui_project,size=(1120,1000))
assert json.loads(ribbon_ui_file.read_bytes()) == ribbon_definition
capture("vfx-ribbon-ui-reopen",['effect_open {"asset":"embers"}'],ribbon_ui_page,
    folder=ribbon_ui_project,size=(1120,1000))
assert json.loads(ribbon_ui_file.read_bytes()) == ribbon_definition
for quality in ("standard","high"):
    pixels, log = capture_player("vfx-ribbon-ui-"+quality,
        ["--quality",quality,"--ticks","60","--effect","embers","-1.6","0.55","-5"],ribbon_ui_project)
    assert "High quality not available" not in log
    # Compare against the actual earlier MCP output for the same quality.
    expected = (destination / ("vfx-ribbon-"+quality+".ppm")).read_bytes()
    actual = (destination / ("vfx-ribbon-ui-"+quality+".ppm")).read_bytes()
    assert actual == expected, "GUI ribbon player differs from MCP recipe: "+quality
assert (ribbon_ui_project / "project.json").read_bytes() == ribbon_ui_manifest
assert (ribbon_ui_project / "levels/workshop.json").read_bytes() == vfx_authored
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == ribbon_ui_original
print("VFX native ribbon list: initialize, XYZ insert/edit/remove, invalid bounds, width/blend, history, save/reopen and matching Player pixels passed")

# C.5.4b: create a visible starter directly, without supplying recipe JSON.
ribbon_create_project = destination / "vfx-ribbon-create-demo"
if ribbon_create_project.exists():
    shutil.rmtree(ribbon_create_project)
shutil.copytree(vfx_project, ribbon_create_project)
ribbon_create_file = ribbon_create_project / "effects/embers.vfx.json"
ribbon_create_original = ribbon_create_file.read_bytes()
ribbon_create_manifest = (ribbon_create_project / "project.json").read_bytes()
ribbon_create_page = gui_page + ["--click", "Schichten verwalten", "--effect-layer-id", "beam"]
ribbon_create_edit = ribbon_create_page + [
    "--click", "+ Strahl", "--click", "Effekt zurück", "--click", "Effekt wiederholen",
    "--effect-layer", "beam", "--click", "Zurück zu Effekten", "--click", "Pfadpunkte"]
capture("vfx-ribbon-create-editor", [], ribbon_create_edit + [
    "--click", "Vorschau starten", "--click", "Vorschau Pause",
    "--effect-ribbon", "seek", "1", "--click", "Springen (s)"],
    expect=("OK effect_add_layer", "OK effect_undo", "OK effect_redo", "OK effect_preview_seek"),
    folder=ribbon_create_project, size=(1120,1000))
assert ribbon_create_file.read_bytes() == ribbon_create_original
capture("vfx-ribbon-create-save", [], ribbon_create_edit + ["--click", "Effekt speichern"],
    expect="OK effect_save", folder=ribbon_create_project, size=(1120,1000))
created = json.loads(ribbon_create_file.read_bytes())
original = json.loads(ribbon_create_original)
assert created["layers"][:-1] == original["layers"]
beam = created["layers"][-1]
assert beam["id"] == "beam" and beam["kind"] == "trail" and beam["start"] == 0
assert beam["end"] == created["duration"] and beam["ribbon"] == {
    "points": [[-1,0.5,0],[1,0.5,0]], "width": 0.2, "blend": "alpha"}
capture("vfx-ribbon-create-reopen", [], gui_page + ["--effect-layer","beam","--click","Pfadpunkte"],
    folder=ribbon_create_project,size=(1120,1000))
for quality in ("standard","high"):
    settings = ["--quality",quality,"--ticks","60","--effect","embers","-1.6","0.55","-5"]
    baseline, _ = capture_player("vfx-ribbon-create-"+quality+"-off", settings, vfx_project)
    pixels, log = capture_player("vfx-ribbon-create-"+quality, settings, ribbon_create_project)
    assert "High quality not available" not in log
    assert len(pixels) == len(baseline) and sum(a != b for a,b in zip(pixels,baseline)) > 300
assert (ribbon_create_project / "project.json").read_bytes() == ribbon_create_manifest
assert (ribbon_create_project / "levels/workshop.json").read_bytes() == vfx_authored
assert (vfx_project / "effects/embers.vfx.json").read_bytes() == ribbon_create_original
print("VFX starter trail: GUI creation, history, save/reopen and Standard/High pixels passed")

vfx_specialized = capture("vfx-emitter-editor",
                          ['game_play',
                           'game_effect_start {"asset":"campfire","position":[-1.6,0.55,-5]}',
                           'game_effect_start {"asset":"rain","position":[1.6,2.45,-5]}',
                           *vfx_tick], folder=vfx_project, expect='"effectsActive":2')
assert sum(a != b for a, b in zip(vfx_baseline, vfx_specialized)) > 300, "Specialized emitters did not render"
assert vfx_level.read_bytes() == vfx_authored

# The explicit cache mode reads a disposable copy prepared by the real
# Graphics AssetDatabase; neither the index nor any authored file is changed.
vfx_import = destination / "vfx-import-demo"
if vfx_import.exists():
    shutil.rmtree(vfx_import)
subprocess.run([str(editor.parent / "effect_assets_test"), "--prepare-demo",
                str(vfx_project), str(vfx_import)], check=True, timeout=60)
vfx_index = vfx_import / "cache/assetdb.json"
vfx_index_before = vfx_index.read_bytes()
vfx_import_visible = capture("vfx-import-editor", [*vfx_start, *vfx_tick],
                             extra=["--effect-cache"], folder=vfx_import,
                             expect='"effectsActive":2')
assert sum(a != b for a, b in zip(vfx_baseline, vfx_import_visible)) > 300, "Imported catalog did not render"
assert vfx_index.read_bytes() == vfx_index_before and (vfx_import / "levels/workshop.json").read_bytes() == vfx_authored

# C.6.4c: exact same recipe and ticks, with/without the existing imported
# texture. Cache is read-only and neither path changes the simulation.
sprite_files = [vfx_import / path for path in ("project.json", "levels/workshop.json",
                "effects/embers.vfx.json", "effects/spark.png", "cache/assetdb.json")]
sprite_before = [path.read_bytes() for path in sprite_files]
sprite_preview = ['effect_open {"asset":"embers"}', 'effect_preview_start',
                  'effect_preview_pause {"paused":true}', 'effect_preview_step {"ticks":60}']
sprite_off = capture("vfx-sprite-preview-off", sprite_preview, ["--no-effect-assets", *phase_page],
                     folder=vfx_import, size=(1120,1000), minimum_shades=8)
sprite_on = capture("vfx-sprite-preview", sprite_preview, ["--effect-cache", *phase_page],
                    folder=vfx_import, size=(1120,1000), minimum_shades=8)
assert sum(a != b for a,b in zip(sprite_off,sprite_on)) > 300, "Sprite did not modulate draft preview"
sprite_play_off = capture("vfx-sprite-play-off", [*vfx_start,*vfx_tick], ["--no-effect-assets"], folder=vfx_import)
assert sum(a != b for a,b in zip(sprite_play_off,vfx_import_visible)) > 300, "Sprite did not modulate Play"
for quality in ("standard","high"):
    settings = ["--quality",quality,"--ticks","60","--effect","embers","-1.6","0.55","-5"]
    off, off_log = capture_player("vfx-sprite-"+quality+"-off", ["--no-effect-assets",*settings], vfx_import)
    on, on_log = capture_player("vfx-sprite-"+quality, ["--effect-cache",*settings], vfx_import)
    assert len(off)==len(on) and sum(a != b for a,b in zip(off,on)) > 300, "Sprite did not modulate "+quality
    if quality=="high":
        assert "High quality not available" not in off_log+on_log
assert [path.read_bytes() for path in sprite_files] == sprite_before, "Sprite rendering mutated project/cache"
print("VFX imported sprite: preview, Play, Standard, High and file isolation passed")

# C.6.4e: one static ribbon, using the existing imported texture.
# Compare the same authored recipe, camera and ticks with and without cache.
ribbon_texture_project = destination / "vfx-ribbon-texture-demo"
if ribbon_texture_project.exists():
    shutil.rmtree(ribbon_texture_project)
# Prepare the authored ribbon and its derived recipe together, through the
# same real AssetDatabase used by the other import fixtures.
subprocess.run([str(editor.parent / "effect_assets_test"), "--prepare-ribbon-demo",
                str(vfx_project), str(ribbon_texture_project)], check=True, timeout=60)
ribbon_texture_file = ribbon_texture_project / "effects/embers.vfx.json"
ribbon_texture_definition = json.loads(json.dumps(ribbon_definition))
ribbon_texture_definition["layers"][0].update(asset="spark")
# The canonical writer omits the default white color.
del ribbon_texture_definition["layers"][0]["color"]
assert json.loads(ribbon_texture_file.read_bytes()) == ribbon_texture_definition
ribbon_texture_files = [ribbon_texture_project / path for path in
                        ("project.json","levels/workshop.json","effects/embers.vfx.json",
                         "effects/spark.png","cache/assetdb.json")]
ribbon_texture_before = [path.read_bytes() for path in ribbon_texture_files]
for mode, commands, options in (
        ("preview", sprite_preview, phase_page),
        ("play", ['game_play',
          'game_effect_start {"asset":"embers","position":[-1.6,0.55,-5]}', *vfx_tick], [])):
    size = (1120,1000) if mode=="preview" else (1120,720)
    off = capture("vfx-ribbon-texture-"+mode+"-off", commands, ["--no-effect-assets",*options],
                  folder=ribbon_texture_project, size=size, minimum_shades=8)
    on = capture("vfx-ribbon-texture-"+mode, commands, ["--effect-cache",*options],
                 folder=ribbon_texture_project, size=size, minimum_shades=8)
    assert len(off)==len(on) and sum(a != b for a,b in zip(off,on)) > 300, "Ribbon texture did not modulate "+mode
for quality in ("standard","high"):
    settings = ["--quality",quality,"--ticks","60","--effect","embers","-1.6","0.55","-5"]
    off, off_log = capture_player("vfx-ribbon-texture-"+quality+"-off", ["--no-effect-assets",*settings], ribbon_texture_project)
    on, on_log = capture_player("vfx-ribbon-texture-"+quality, ["--effect-cache",*settings], ribbon_texture_project)
    assert len(off)==len(on) and sum(a != b for a,b in zip(off,on)) > 300, "Ribbon texture did not modulate "+quality
    if quality=="high":
        assert "High quality not available" not in off_log+on_log
assert [path.read_bytes() for path in ribbon_texture_files] == ribbon_texture_before
print("VFX imported ribbon texture: preview, Play, Standard, High and file isolation passed")

# C.6.5b: real native chooser, optional clear and history; the source
# and cache stay untouched. Restore the exact canonical recipe before Play.
asset_page = ["--effect-cache","--click","Effekte","--effect-layer","beam","--click","Asset wählen"]
asset_chosen = capture("vfx-asset-chooser", sprite_preview, asset_page,
                       folder=ribbon_texture_project, size=(1120,1000), minimum_shades=8)
capture("vfx-asset-cleared-draft", sprite_preview, asset_page + ["--click","Ohne Asset"],
        expect="OK effect_patch_layer", folder=ribbon_texture_project, size=(1120,1000), minimum_shades=8)
assert [path.read_bytes() for path in ribbon_texture_files] == ribbon_texture_before
capture("vfx-asset-cleared-save", sprite_preview, asset_page +
        ["--click","Ohne Asset","--click","Effekt zurück","--click","Effekt wiederholen",
         "--click","Effekt speichern"],
        expect=("OK effect_patch_layer","OK effect_undo","OK effect_redo","OK effect_save"),
        folder=ribbon_texture_project, size=(1120,1000), minimum_shades=8)
cleared_definition = json.loads(ribbon_texture_file.read_bytes())
assert "asset" not in cleared_definition["layers"][0]
expected_cleared = json.loads(json.dumps(ribbon_texture_definition))
del expected_cleared["layers"][0]["asset"]
assert cleared_definition == expected_cleared
capture("vfx-asset-reassigned", ['effect_open {"asset":"embers"}'], asset_page +
        ["--effect-reference","spark","--click","Asset übernehmen","--click","Effekt speichern"],
        expect=("OK effect_patch_layer","OK effect_save"),
        folder=ribbon_texture_project, size=(1120,1000), minimum_shades=8)
assert [path.read_bytes() for path in ribbon_texture_files] == ribbon_texture_before
asset_reopened = capture("vfx-asset-reopened", sprite_preview, asset_page,
                         folder=ribbon_texture_project, size=(1120,1000), minimum_shades=8)
assert asset_reopened == asset_chosen, "Reopened chooser did not render identical viewport"
for quality in ("standard","high"):
    settings = ["--quality",quality,"--ticks","60","--effect","embers","-1.6","0.55","-5"]
    restored, restored_log = capture_player("vfx-asset-"+quality, ["--effect-cache",*settings], ribbon_texture_project)
    original_ppm = (destination / ("vfx-ribbon-texture-"+quality+".ppm")).read_bytes().split(b"\n",3)[3]
    assert restored == original_ppm, "Reassigned ribbon did not render identically in "+quality
    if quality=="high":
        assert "High quality not available" not in restored_log
assert [path.read_bytes() for path in ribbon_texture_files] == ribbon_texture_before
print("VFX native asset chooser: clear, history, save, reopen, Player and file isolation passed")

# C.6.3b: the same imported mesh-only recipe is visible on the preview
# stage, in Play and in the Standard Player. No other VFX masks the result.
mesh_vfx = destination / "vfx-mesh-demo"
if mesh_vfx.exists():
    shutil.rmtree(mesh_vfx)
subprocess.run([str(editor.parent / "effect_assets_test"), "--prepare-mesh-demo",
                str(vfx_project), str(mesh_vfx)], check=True, timeout=60)
mesh_files = [mesh_vfx / path for path in ("project.json", "levels/workshop.json",
              "effects/embers.vfx.json", "effects/triangle.gltf", "cache/assetdb.json")]
mesh_before = [path.read_bytes() for path in mesh_files]
mesh_preview = ['effect_open {"asset":"embers"}', 'effect_preview_start',
                'effect_preview_pause {"paused":true}', 'effect_preview_step {"ticks":60}']
mesh_quiet = capture("vfx-mesh-preview-off", mesh_preview, ["--no-effect-assets", *phase_page],
                     folder=mesh_vfx, size=(1120,1000), minimum_shades=8)
mesh_peak = capture("vfx-mesh-preview", mesh_preview, ["--effect-cache", *phase_page],
                    folder=mesh_vfx, size=(1120,1000), minimum_shades=8)
assert sum(a != b for a,b in zip(mesh_quiet,mesh_peak)) > 300, "Mesh did not render in draft preview"
mesh_start = ['game_play', 'game_effect_start {"asset":"embers","position":[-1.6,0.55,-5]}', *vfx_tick]
mesh_play_off = capture("vfx-mesh-play-off", mesh_start, ["--no-effect-assets"], folder=mesh_vfx)
mesh_play = capture("vfx-mesh-play", mesh_start, ["--effect-cache"], folder=mesh_vfx)
assert sum(a != b for a,b in zip(mesh_play_off,mesh_play)) > 300, "Mesh did not render in Play"
mesh_settings = ["--quality","standard","--ticks","60","--effect","embers","-1.6","0.55","-5"]
mesh_player_off, _ = capture_player("vfx-mesh-standard-off", ["--no-effect-assets",*mesh_settings], mesh_vfx)
mesh_player, _ = capture_player("vfx-mesh-standard", ["--effect-cache",*mesh_settings], mesh_vfx)
assert len(mesh_player_off)==len(mesh_player) and sum(a != b for a,b in zip(mesh_player_off,mesh_player)) > 300
# C.6.3c: actual Deferred path, not a fallback to Standard.
mesh_high_settings = ["--quality","high","--ticks","60","--effect","embers","-1.6","0.55","-5"]
mesh_high_off, mesh_high_off_log = capture_player("vfx-mesh-high-off", ["--no-effect-assets",*mesh_high_settings], mesh_vfx)
mesh_high, mesh_high_log = capture_player("vfx-mesh-high", ["--effect-cache",*mesh_high_settings], mesh_vfx)
assert "High quality not available" not in mesh_high_log + mesh_high_off_log
assert len(mesh_high_off)==len(mesh_high) and sum(a != b for a,b in zip(mesh_high_off,mesh_high)) > 300, "Mesh did not render in High"
assert [path.read_bytes() for path in mesh_files] == mesh_before, "Mesh rendering mutated project/cache"
# The normal way, without any cache: the same picture from the source file.
shutil.rmtree(mesh_vfx / "cache")
mesh_source = capture("vfx-mesh-source", mesh_preview, phase_page, folder=mesh_vfx, size=(1120,1000), minimum_shades=8)
assert mesh_source == mesh_peak, "A model read from the project differs from the imported one"
print("VFX imported mesh: preview, Play, Standard, High, source file and file isolation passed")

# C.6.6c: compare the material-bearing real import against the same geometry,
# recipe and camera above. No cache edits or unsupported High fallback.
material_vfx = destination / "vfx-mesh-material-demo"
if material_vfx.exists():
    shutil.rmtree(material_vfx)
subprocess.run([str(editor.parent / "effect_assets_test"), "--prepare-mesh-material-demo",
                str(vfx_project), str(material_vfx)], check=True, timeout=60)
material_files = [material_vfx / path for path in ("project.json", "levels/workshop.json",
                  "effects/embers.vfx.json", "effects/triangle.gltf", "cache/assetdb.json")]
material_before = [path.read_bytes() for path in material_files]
assert material_before[:3] == mesh_before[:3]
material_preview = capture("vfx-mesh-material-preview", mesh_preview, ["--effect-cache", *phase_page],
                           folder=material_vfx, size=(1120,1000), minimum_shades=8)
material_play = capture("vfx-mesh-material-play", mesh_start, ["--effect-cache"], folder=material_vfx)
material_standard, _ = capture_player("vfx-mesh-material-standard", ["--effect-cache",*mesh_settings], material_vfx)
material_high, material_high_log = capture_player("vfx-mesh-material-high", ["--effect-cache",*mesh_high_settings], material_vfx)
assert "High quality not available" not in material_high_log
for legacy, colored, disabled in ((mesh_peak, material_preview, mesh_quiet),
                                  (mesh_play, material_play, mesh_play_off),
                                  (mesh_player, material_standard, mesh_player_off),
                                  (mesh_high, material_high, mesh_high_off)):
    assert len(legacy)==len(colored)==len(disabled)
    assert sum(a != b for a,b in zip(legacy,colored)) > 300, "Mesh material factors not visible"
    assert sum(a != b for a,b in zip(disabled,colored)) > 300, "Material mesh disappeared"
assert [path.read_bytes() for path in material_files] == material_before
print("VFX imported mesh material factors: preview, Play, Standard, High and file isolation passed")

# C.6.6d: actual embedded glTF image, same geometry/material factors and layer.
textured_vfx = destination / "vfx-mesh-texture-demo"
if textured_vfx.exists():
    shutil.rmtree(textured_vfx)
subprocess.run([str(editor.parent / "effect_assets_test"), "--prepare-mesh-texture-demo",
                str(vfx_project), str(textured_vfx)], check=True, timeout=60)
textured_files = [textured_vfx / path for path in ("project.json", "levels/workshop.json",
                  "effects/embers.vfx.json", "effects/triangle.gltf", "cache/assetdb.json")]
textured_before = [path.read_bytes() for path in textured_files]
assert textured_before[:3] == material_before[:3]
textured_preview = capture("vfx-mesh-texture-preview", mesh_preview, ["--effect-cache", *phase_page],
                           folder=textured_vfx, size=(1120,1000), minimum_shades=8)
textured_play = capture("vfx-mesh-texture-play", mesh_start, ["--effect-cache"], folder=textured_vfx)
textured_standard, _ = capture_player("vfx-mesh-texture-standard", ["--effect-cache",*mesh_settings], textured_vfx)
textured_high, textured_high_log = capture_player("vfx-mesh-texture-high", ["--effect-cache",*mesh_high_settings], textured_vfx)
assert "High quality not available" not in textured_high_log
for factors, image, disabled in ((material_preview, textured_preview, mesh_quiet),
                                (material_play, textured_play, mesh_play_off),
                                (material_standard, textured_standard, mesh_player_off),
                                (material_high, textured_high, mesh_high_off)):
    assert len(factors)==len(image)==len(disabled)
    assert sum(a != b for a,b in zip(factors,image)) > 300, "Mesh base-color image not visible"
    assert sum(a != b for a,b in zip(disabled,image)) > 300, "Textured mesh disappeared"
assert [path.read_bytes() for path in textured_files] == textured_before
print("VFX imported mesh base-color textures: preview, Play, Standard, High and file isolation passed")

# C.6.6e: actual imported normal map (unit strength); the existing High
# G-buffer consumes it. Forward only uses normals with its relief look.
normal_vfx = destination / "vfx-mesh-normal-demo"
if normal_vfx.exists():
    shutil.rmtree(normal_vfx)
subprocess.run([str(editor.parent / "effect_assets_test"), "--prepare-mesh-normal-demo",
                str(vfx_project), str(normal_vfx)], check=True, timeout=60)
normal_files = [normal_vfx / path for path in ("project.json", "levels/workshop.json",
                "effects/embers.vfx.json", "effects/triangle.gltf", "cache/assetdb.json")]
normal_before = [path.read_bytes() for path in normal_files]
assert normal_before[:3] == material_before[:3]
normal_preview = capture("vfx-mesh-normal-preview", mesh_preview, ["--effect-cache", *phase_page],
                         folder=normal_vfx, size=(1120,1000), minimum_shades=8)
normal_play = capture("vfx-mesh-normal-play", mesh_start, ["--effect-cache"], folder=normal_vfx)
normal_standard, _ = capture_player("vfx-mesh-normal-standard", ["--effect-cache",*mesh_settings], normal_vfx)
normal_high, normal_high_log = capture_player("vfx-mesh-normal-high", ["--effect-cache",*mesh_high_settings], normal_vfx)
assert "High quality not available" not in normal_high_log
assert len(normal_high) == len(material_high)
assert sum(a != b for a,b in zip(normal_high,material_high)) > 300, "Mesh normal map not visible in High"
for mapped, disabled in ((normal_preview,mesh_quiet),(normal_play,mesh_play_off),
                          (normal_standard,mesh_player_off),(normal_high,mesh_high_off)):
    assert len(mapped) == len(disabled)
    assert sum(a != b for a,b in zip(mapped,disabled)) > 300, "Normal-mapped mesh disappeared"
assert [path.read_bytes() for path in normal_files] == normal_before
print("VFX imported mesh normal map: preview, Play, Standard, High and file isolation passed")

# C.7.2b2: capture the real High host using two deterministic receivers.
# The executable also verifies the material-ID mask, Stop and graphic gate.
high_decal = editor.parent / "effect_high_decal_smoke"
decal_names = ("vfx-decal-high-off", "vfx-decal-high")
subprocess.run([str(high_decal), *[str(destination / (name+".ppm")) for name in decal_names]],
               check=True, timeout=120)
def verify_decal_frames(destination, decal_names):
    """Validate exported host framebuffers and encode their original PNGs."""
    decal_frames = []
    for name in decal_names:
        magic, dimensions, maxval, pixels = (destination / (name+".ppm")).read_bytes().split(b"\n",3)
        w, h = map(int, dimensions.split())
        assert magic == b"P6" and maxval == b"255" and (w,h) == (320,240) and len(pixels) == w*h*3
        # The intentionally flat receivers have only two baseline RGB colors.
        # Check actual spatial contrast instead of requiring a palette of shades.
        assert max(pixels)-min(pixels) > 64, f"{name}: missing receiver contrast"
        decal_frames.append(pixels)
        rows = b"".join(b"\0"+pixels[y*w*3:(y+1)*w*3] for y in range(h))
        png = (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",w,h,8,2,0,0,0))
               +chunk(b"IDAT",zlib.compress(rows,9))+chunk(b"IEND",b""))
        (destination / (name+".png")).write_bytes(png)
    # Independently verify the exported screenshot pair: both receivers differ
    # from the background, but only the left (material ID 1) may be marked.
    before, after = decal_frames
    def decal_pixel(data, x, y):
        offset = (y*w+x)*3
        return data[offset:offset+3]
    background = decal_pixel(before, 0, 0)
    left = decal_pixel(before, w*2//5, h//2)
    right = decal_pixel(before, w*3//5, h//2)
    assert left == right and sum(abs(a-b) for a,b in zip(left, background)) > 128
    changed = 0
    for y in range(h):
        for x in range(w):
            if decal_pixel(before,x,y) != decal_pixel(after,x,y):
                assert x < w//2, "Decal changed pixels on the masked half"
                changed += 1
    assert changed > 100 and len(set(after)) > 8, "Projected decal not visible"
    return changed

verify_decal_frames(destination, decal_names)
print("VFX High projected decal: real HighQuality host framebuffer, mask, Stop and graphic gate passed")

# The actual Player also loads a decal-only recipe from the existing
# import cache. The High host fixture above proves the pixel change on a
# receiving surface; ordinary Player geometry keeps its existing IDs.
decal_project = destination / "vfx-decal-demo"
if decal_project.exists():
    shutil.rmtree(decal_project)
subprocess.run([str(editor.parent / "effect_assets_test"), "--prepare-decal-demo",
                str(vfx_project), str(decal_project)], check=True, timeout=60)
decal_files = [decal_project / path for path in
               ("project.json","levels/workshop.json","effects/embers.vfx.json",
                "effects/spark.png","cache/assetdb.json")]
decal_before = [path.read_bytes() for path in decal_files]
decal_settings = ["--ticks","60","--effect","embers","-1.6","0.55","-5"]
for quality in ("standard","high"):
    settings = ["--quality",quality,*decal_settings]
    off, off_log = capture_player("vfx-decal-player-"+quality+"-off", ["--no-effect-assets",*settings], decal_project)
    on, on_log = capture_player("vfx-decal-player-"+quality, ["--effect-cache",*settings], decal_project)
    assert "High quality not available" not in off_log+on_log
    assert "VFX decals: 0 bound boxes" in off_log
    if quality == "standard":
        assert "VFX decals: 0 bound boxes" in on_log and off == on
    else:
        assert "VFX decals: 1 bound boxes" in on_log
        _, disabled_log = capture_player("vfx-decal-player-high-disabled",
            ["--effect-cache","--graphics","particles=off",*settings], decal_project)
        assert "High quality not available" not in disabled_log and "VFX decals: 0 bound boxes" in disabled_log
assert [path.read_bytes() for path in decal_files] == decal_before
print("VFX decal Player: imported High binding, Standard and disabled fallback, file isolation passed")

# C.7.3a: an existing decal has a required texture, not an optional sprite.
# Test the native chooser without reopening a stale import cache after Save.
decal_recipe = decal_project / "effects/embers.vfx.json"
decal_original = json.loads(decal_recipe.read_bytes())
decal_isolation = [path for path in decal_files if path != decal_recipe]
decal_isolation.append(decal_project / "effects/mark-blue.png")
decal_isolation_before = [path.read_bytes() for path in decal_isolation]
decal_page = ["--click","Effekte","--effect-layer","mark","--click","Asset wählen"]
decal_open = ['effect_open {"asset":"embers"}']
capture("vfx-decal-chooser", decal_open, decal_page, folder=decal_project,
        size=(1120,1000), minimum_shades=8)
decal_select = ["--effect-reference","mark-blue","--click","Asset übernehmen"]
capture("vfx-decal-chooser-draft", decal_open, decal_page + decal_select,
        expect="OK effect_patch_layer", folder=decal_project, size=(1120,1000), minimum_shades=8)
assert [path.read_bytes() for path in decal_files] == decal_before
capture("vfx-decal-chooser-saved", decal_open, decal_page + decal_select +
        ["--click","Effekt zurück","--click","Effekt wiederholen","--click","Effekt speichern"],
        expect=("OK effect_patch_layer","OK effect_undo","OK effect_redo","OK effect_save"),
        folder=decal_project, size=(1120,1000), minimum_shades=8)
decal_expected = json.loads(json.dumps(decal_original))
decal_expected["layers"][0]["asset"] = "mark-blue"
assert json.loads(decal_recipe.read_bytes()) == decal_expected
capture("vfx-decal-chooser-reopened", decal_open, decal_page,
        folder=decal_project, size=(1120,1000), minimum_shades=8)
capture("vfx-decal-chooser-restored", decal_open, decal_page +
        ["--effect-reference","spark","--click","Asset übernehmen","--click","Effekt speichern"],
        expect=("OK effect_patch_layer","OK effect_save"), folder=decal_project,
        size=(1120,1000), minimum_shades=8)
assert [path.read_bytes() for path in decal_files] == decal_before
assert [path.read_bytes() for path in decal_isolation] == decal_isolation_before
print("VFX native decal chooser: required texture, history, save, reopen and file isolation passed")

# C.7.3b: create a second decal in the native structure page, with the
# required registered image selected before the shared add command.
decal_create_page = ["--click","Effekte","--click","Schichten verwalten",
                     "--effect-layer-id","new-mark","--effect-reference","mark-blue"]
decal_create = decal_create_page + ["--click","+ Decal"]
capture("vfx-decal-create-draft", decal_open, decal_create,
        expect="OK effect_add_layer", folder=decal_project, size=(1120,1000), minimum_shades=8)
assert [path.read_bytes() for path in decal_files] == decal_before
capture("vfx-decal-create-saved", decal_open, decal_create +
        ["--click","Effekt zurück","--click","Effekt wiederholen","--click","Effekt speichern"],
        expect=("OK effect_add_layer","OK effect_undo","OK effect_redo","OK effect_save"),
        folder=decal_project, size=(1120,1000), minimum_shades=8)
created_decal = json.loads(decal_recipe.read_bytes())
assert created_decal["layers"][:-1] == decal_original["layers"]
new_mark = created_decal["layers"][-1]
assert new_mark["id"] == "new-mark" and new_mark["kind"] == "decal" and new_mark["asset"] == "mark-blue"
# The recipe serializer omits the canonical default size (1.0).
assert new_mark["start"] == 0 and new_mark["end"] == created_decal["duration"] and new_mark.get("size", 1.0) == 1.0
capture("vfx-decal-create-reopened", decal_open, ["--click","Effekte","--click","Schichten verwalten",
        "--effect-layer","new-mark","--click","Zurück zu Effekten","--click","Asset wählen"],
        folder=decal_project, size=(1120,1000), minimum_shades=8)
capture("vfx-decal-create-restored", decal_open, ["--click","Effekte","--click","Schichten verwalten",
        "--effect-layer","new-mark","--click","Schicht entfernen","--click","Effekt speichern"],
        expect=("OK effect_remove_layer","OK effect_save"), folder=decal_project, size=(1120,1000), minimum_shades=8)
assert [path.read_bytes() for path in decal_files] == decal_before
assert [path.read_bytes() for path in decal_isolation] == decal_isolation_before
print("VFX decal starter: native creation with required image, undo/redo, save/reopen and isolation passed")

initial = capture("m3-editor-shell", [])
edited = capture("m3-editor-ai", ['level_select {"id":"platform"}',
                               "level_set_transform " + json.dumps(transform, separators=(",", ":"))])
assert initial != edited, "AI transform did not change the viewport"
dropped = capture("m3-editor-drag", [], ["--drag", "tower", "150", "300"])
assert initial != dropped, "Drag-and-drop did not change the viewport"
# The "Orte" tab (geo import with the interactive map); the automatic map
# download is disabled so the smoke run stays offline and deterministic.
os.environ["FUHGAME_EDITOR_NO_AUTO_MAP"] = "1"
capture("editor-geo-orte", [], ["--click", "Orte"], expect="Captured real editor framebuffer")
del os.environ["FUHGAME_EDITOR_NO_AUTO_MAP"]
# Select the nearest proxy in the actual 3D image (not in the scene list)
# and test the same projected geometry at smaller and wider window sizes.
capture("editor-gizmo-select", [], ["--view-click", "310", "250"], expect='"id":"platform"')
for resolution in ((1600, 720), (800, 480), (900, 1000)):
    capture(f"editor-gizmo-select-{resolution[0]}x{resolution[1]}", [],
            ["--object-click", "platform"], expect='"id":"platform"', size=resolution)

move = ["--click", "Schieben", "--gizmo-drag", "X", "45"]
move_start = capture("editor-gizmo-translate", [], ["--click", "Schieben"], transform_calls=0)
moved = capture("editor-gizmo-moved", [], move, transform_calls=1,
                expected_transform={"id":"beacon","translation":[-.75,.7,0]})
assert moved != move_start
assert capture("editor-gizmo-undo", [], move+["--click","Rückgängig"], transform_calls=1) == move_start
assert capture("editor-gizmo-redo", [], move+["--click","Rückgängig","--click","Wiederholen"], transform_calls=1) == moved
assert capture("editor-gizmo-cancel", [], ["--click","Schieben","--gizmo-cancel","X","45"],
               transform_calls=0) == move_start
for resolution in ((1600, 720), (800, 480)):
    capture(f"editor-gizmo-moved-{resolution[0]}", [], move, size=resolution, transform_calls=1,
            expected_transform={"translation":[-.75,.7,0]})
rotate_start = capture("editor-gizmo-rotate-start", [], ["--click","Drehen"], transform_calls=0)
rotated = capture("editor-gizmo-rotated", [], ["--click","Drehen","--gizmo-drag","Y","60"], transform_calls=1,
                  expected_transform={"rotation-degrees":[0,80,0]})
assert rotated != rotate_start
scale_start = capture("editor-gizmo-scale-start", [], ["--click","Größe"], transform_calls=0)
scaled = capture("editor-gizmo-scaled", [], ["--click","Größe","--gizmo-drag","Alle","38"], transform_calls=1,
                 expected_transform={"scale":[1.5,1.5,1.5]})
assert scaled != scale_start

# Real viewport gestures and title-bar controls: the camera is visual-only,
# so a reset reproduces the original framebuffer and Play/Stop preserves it.
orbit_view = capture("editor-camera-orbit", [], ["--view-orbit", "115", "35"])
capture("editor-gizmo-select-orbit", [], ["--view-orbit","115","35","--object-click","platform"],
        expect='"id":"platform"')
assert orbit_view != initial, "Dragging did not orbit the camera"
zoom_view = capture("editor-camera-zoom", [], ["--view-zoom", "4"])
assert zoom_view != initial, "Wheel did not zoom the camera"
pan_view = capture("editor-camera-pan", [], ["--view-pan", "80", "25"])
assert pan_view != initial, "Middle drag did not pan the camera"
focus_view = capture("editor-camera-focus", [], ["--click", "Objekt zeigen"])
assert focus_view != initial, "Focus button did not frame the selection"
assert capture("editor-camera-reset", [], ["--view-orbit", "115", "35", "--view-pan", "80", "25",
                                          "--view-zoom", "4", "--click", "Übersicht"]) == initial
assert capture("editor-camera-play-stop", [], ["--view-orbit", "115", "35", "--click", "Spielen",
                                              "--click", "Stopp"]) == orbit_view, "Play/Stop lost the editor view"

# Same native-coordinate adapter used for real mouse events. Exercise both
# enlargement and shrinking, plus a non-reference aspect ratio. At 1600x720
# the 3D view is wider than the old fixed 532 logical pixels.
wide = capture("editor-resize-wide", [], size=(1600, 720))
# Resize the same live shell through small, 2x backing and tall surfaces;
# the final viewport must match a freshly opened shell at that resolution.
resize_sequence = ["--resize-from", "800", "480", "800", "480",
                   "--resize-from", "800", "450", "1600", "900",
                   "--resize-from", "900", "1000", "900", "1000"]
assert capture("editor-resize-live-wide", [], resize_sequence, size=(1600, 720)) == wide
wide_drop = capture("editor-resize-wide-drag", [], ["--drag", "tower", "540", "300"], size=(1600, 720))
assert wide != wide_drop, "Drag into extended viewport did not change it"
small = capture("editor-resize-small", [], size=(800, 480))
assert capture("editor-resize-live-small", [], resize_sequence, size=(800, 480)) == small
small_drop = capture("editor-resize-small-drag", [], ["--drag", "tower", "150", "300"], size=(800, 480))
assert small != small_drop, "Scaled mouse coordinates did not place the object"
capture("editor-resize-help", [], ["--click", "Hilfe", "--click", "Schließen"], size=(1600, 720))
capture("editor-resize-tall", [], size=(900, 1000))
capture("editor-retro-world", [], ["--click", "Welt"], size=(1600, 720))
for size in ((1600, 720), (800, 480)):
    generated_resized = capture(f"editor-resize-generate-{size[0]}", [],
                                ["--click", "Welt", "--click", "Erzeugen"], size=size)
    assert generated_resized != (wide if size[0] == 1600 else small), "Resized controls did not generate a dungeon"

# Picking the exact centre must hit the same world location independent of
# the framebuffer resolution and projection aspect ratio.
def centre_drop(size, camera_actions=()):
    w, h = size
    scale = min(w / 1120, h / 720)
    extra_width = max(0, w / scale - 1120)
    x = (532 + extra_width - min(92, extra_width * .2) - min(160, extra_width * .3)) / 2
    y = (501 + h / scale - 720) / 2
    ppm = destination / f"editor-centre-{w}x{h}.ppm"
    result = subprocess.run([str(editor), str(project), "--size", str(w), str(h),
                             "--screenshot", str(ppm), *camera_actions, "--drag", "tower", str(x), str(y)],
                            check=True, timeout=60, capture_output=True, text=True)
    placement = next(line for line in result.stdout.splitlines() if line.startswith("OK level_place: "))
    return json.loads(placement.split(": ", 1)[1])["translation"]
centre = centre_drop((1120, 720))
for size in ((1600, 720), (800, 480), (900, 1000)):
    assert centre_drop(size) == centre, f"Picking shifted with window size {size}"
camera_actions = ("--view-orbit", "115", "35", "--view-zoom", "3", "--view-pan", "80", "25")
new_centre = centre_drop((1120, 720), camera_actions)
assert new_centre != centre, "Placement ray did not follow camera navigation"
for size in ((1600, 720), (800, 480)):
    assert centre_drop(size, camera_actions) == new_centre, f"Navigated picking shifted at {size}"
capture("editor-camera-compact", [], ["--view-orbit", "115", "35", "--view-zoom", "3"], size=(800, 480))
generated = capture("m3-editor-generator", [], ["--generator", "--click", "Erzeugen", "--click", "Würfeln"])
assert initial != generated, "Generator panel did not create a dungeon"
dungeon_camera = capture("editor-camera-dungeon", [],
                         ["--generator", "--click", "Erzeugen", "--view-orbit", "-80", "25", "--view-zoom", "4"])
assert dungeon_camera != generated, "Dungeon camera did not navigate the generated world"
# Select the room under a viewport click (ray picking), then empty it.
emptied = capture("m3-editor-room-override", [], ["--generator", "--click", "Erzeugen", "--view-click", "170", "230",
                                                  "--click", "Leer", "--click", "Raum ändern"])
assert emptied != generated, "Room override did not change the viewport"
# Spawn rules in the panel: "Hinzufügen" stores the default rule (every room but the entrance, first prefab).
spawned = capture("m3-editor-spawn-rules", [], ["--generator", "--click", "Erzeugen", "--click", "Räume", "--click", "Hinzufügen"],
                  expect='"spawnRules":[{"count":1,"prefabAsset":"marker","roomType":null,"tag":null}]')
assert spawned != generated, "Spawn markers did not change the viewport"
capture("m3-editor-spawn-delete", [], ["--generator", "--click", "Erzeugen", "--click", "Räume", "--click", "Hinzufügen",
                                       "--rule", "0", "--click", "Löschen"], expect='"spawnRules":[]')
# Period props ("Dinge") write a prefab file, so they run on a copy of the project.
things = destination / "things-project"
shutil.rmtree(things, ignore_errors=True)
shutil.copytree(project, things)
gizmo_project = destination / "gizmo-project"
shutil.rmtree(gizmo_project, ignore_errors=True)
shutil.copytree(project, gizmo_project)
capture("editor-gizmo-game-scale", ['body_create {"shape":"box","size":[1,1,1],"translation":[0,0,2]}'],
        ["--click","Größe","--gizmo-drag","Alle","38"], folder=gizmo_project, transform_calls=1,
        expected_transform={"scale":[1.5,1.5,1.5]})
# prop creation writes its own prefab into the copied project, not the source.

placed = capture("m3-editor-things", [], ["--drag", "thing:chest", "330", "330", "--drag", "thing:anvil", "200", "330"],
                 expect='"asset":"medieval-anvil-1"', folder=things)
assert placed != initial, "Period props did not change the viewport"
assert (things / "prefabs/props/medieval-chest-1.json").is_file()
# "Meshes" tab: drop a .glb onto the window, change it, place it; undo restores the picture.
mesh_project = destination / "mesh-project"
shutil.rmtree(mesh_project, ignore_errors=True)
shutil.copytree(project, mesh_project)
points = [(-1, 0, -1), (1, 0, -1), (1, 0, 1), (-1, 0, 1), (0, 2, 0)]
faces = [(0, 1, 2), (0, 2, 3), (1, 0, 4), (2, 1, 4), (3, 2, 4), (0, 3, 4)]
normals = [(x*.65, y*.38 or -.38, z*.65) if x else (0, 1, 0) for x, y, z in points] # smooth shading
binary = b"".join(struct.pack("<3f", *p) for p in points + normals) + b"".join(struct.pack("<3H", *f) for f in faces)
binary += b"\0" * (-len(binary) % 4)
document = json.dumps({"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
    "materials": [{"pbrMetallicRoughness": {"baseColorFactor": [0.8, 0.3, 0.05, 1]}}],
    "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 2}, "indices": 1, "material": 0}]}],
    "accessors": [{"bufferView": 0, "componentType": 5126, "count": 5, "type": "VEC3", "min": [-1, 0, -1], "max": [1, 2, 1]},
                  {"bufferView": 1, "componentType": 5123, "count": 18, "type": "SCALAR"},
                  {"bufferView": 0, "byteOffset": 60, "componentType": 5126, "count": 5, "type": "VEC3"}],
    "bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": 120}, {"buffer": 0, "byteOffset": 120, "byteLength": 36}],
    "buffers": [{"byteLength": len(binary)}]}).encode()
document += b" " * (-len(document) % 4)
pyramid = destination / "Rote Pyramide.glb"
pyramid.write_bytes(struct.pack("<4sII", b"glTF", 2, 28 + len(document) + len(binary)) + struct.pack("<I4s", len(document), b"JSON")
                    + document + struct.pack("<I4s", len(binary), b"BIN\0") + binary)
drop = ["--drop", str(pyramid)]
mesh_shown = capture("editor-mesh-import", [], drop, folder=mesh_project)
mesh_changed = capture("editor-mesh-change", [], [*drop, "--mesh-value", "green", "200"], expect='"tint":[1,2,1]', folder=mesh_project)
mesh_undone = capture("editor-mesh-undo", [], [*drop, "--mesh-value", "green", "200", "--click", "Rückgängig"], folder=mesh_project)
assert mesh_shown != initial and mesh_changed != mesh_shown, "The mesh stage does not follow the changes"
assert mesh_undone == mesh_shown, "Undo did not restore the mesh"
assert (mesh_project / "assets/models/rote-pyramide.glb").is_file()
capture("editor-mesh-place", [], [*drop, "--click", "Hinstellen", "--click", "Objekt", "--click", "Speichern"],
        expect='"placement":"mesh-rote-pyramide-1"', folder=mesh_project)
subprocess.run([str(editor.parent / "fuhgame_player"), str(mesh_project), "--once"], check=True, timeout=60)
# The same pyramid with a clip that lifts it by 3 m: runs in the preview, in the play run and in the Player.
length = struct.unpack("<I", pyramid.read_bytes()[12:16])[0]
moving = json.loads(pyramid.read_bytes()[20:20 + length])
extra = struct.pack("<3f", 0, .5, 1) + struct.pack("<9f", 0, 0, 0, 0, 3, 0, 0, 0, 0)
moving["bufferViews"].append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(extra)})
moving["accessors"] += [{"bufferView": 2, "componentType": 5126, "count": 3, "type": "SCALAR", "min": [0], "max": [1]},
                        {"bufferView": 2, "byteOffset": 12, "componentType": 5126, "count": 3, "type": "VEC3"}]
moving["animations"] = [{"name": "Hüpfen", "samplers": [{"input": 3, "output": 4}], "channels": [{"sampler": 0, "target": {"node": 0, "path": "translation"}}]}]
moving["buffers"][0]["byteLength"] = len(binary) + len(extra)
text = json.dumps(moving).encode()
text += b" " * (-len(text) % 4)
jumper = destination / "Springer.glb"
jumper.write_bytes(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(binary) + len(extra)) + struct.pack("<I4s", len(text), b"JSON")
                   + text + struct.pack("<I4s", len(binary) + len(extra), b"BIN\0") + binary + extra)
jump_project = destination / "jump-project"
shutil.rmtree(jump_project, ignore_errors=True)
shutil.copytree(project, jump_project)
capture("editor-mesh-animation", [], ["--drop", str(jumper), "--click", "Hinstellen", "--click", "Meshes", "--click", "Speichern"],
        expect='"animation":"Hüpfen"', folder=jump_project)
capture("editor-mesh-still", [], ["--drop", str(jumper), "--click", "Animation: Hüpfen"], expect='"animation":"none"', folder=jump_project)
shots = []
for name in ("moving", "still"): # the same moment with and without the clip
    if name == "still":
        manifest = json.loads((jump_project / "project.json").read_text(encoding="utf-8"))
        manifest["meshes"][0]["animation"] = "none"
        (jump_project / "project.json").write_text(json.dumps(manifest), encoding="utf-8")
    shot = destination / f"player-jump-{name}.ppm"
    subprocess.run([str(editor.parent / "fuhgame_player"), str(jump_project), "--ticks", "30", "--screenshot", str(shot)], check=True, timeout=60)
    shots.append(shot.read_bytes())
assert shots[0] != shots[1], "The placed animation stands still in the Player"
# "Polygone" slider: holding it only previews, releasing commits exactly one command.
detail_project = destination / "detail-project"
shutil.rmtree(detail_project, ignore_errors=True)
shutil.copytree(project, detail_project)
chest = ['prop_create {"era":"medieval","kind":"chest","translation":[3,0,3]}']
near = ["--click", "Objekt zeigen", "--view-zoom", "4"]
detail_full = capture("editor-detail-full", chest, near, folder=detail_project)
detail_preview = capture("editor-detail-preview", chest, [*near, "--detail-hold", "10"], folder=detail_project)
detail_done = capture("editor-detail", chest, [*near, "--detail", "10"], expect='"percent":10', folder=detail_project)
detail_undone = capture("editor-detail-undo", chest, [*near, "--detail", "10", "--click", "Rückgängig"], folder=detail_project)
assert detail_preview != detail_full, "The polygon preview did not change the viewport"
assert detail_done == detail_preview, "Committed mesh differs from its preview"
assert detail_undone == detail_full, "Undo did not restore the full mesh"
# Spiel-Bausteine: drag a ball, a box and a trigger zone from the "Spiel" tab (same project copy).
blocks = capture("m4-editor-game", [], ["--drag", "game:ball", "300", "200", "--drag", "game:box", "200", "220",
                                         "--drag", "game:trigger", "280", "120"], expect='"asset":"trigger-1"', folder=things)
assert blocks != initial, "Building blocks did not change the viewport"
for name in ("ball-1", "box-1", "trigger-1"):
    assert (things / "prefabs/game" / (name + ".json")).is_file()
# The child-friendly protection toggle is on by default. Existing v1 prefabs
# omit that default; disabling it in the real UI writes the same field as MCP.
body_fields = json.loads((things / "prefabs/game/ball-1.json").read_text(encoding="utf-8"))["entities"][0]["components"][1]["fields"]
assert body_fields.get("ccd", True) is True
ccd_project = destination / "ccd-project"
shutil.rmtree(ccd_project, ignore_errors=True)
shutil.copytree(project, ccd_project)
capture("editor-ccd-opt-out", [], ["--click", "Spiel", "--click", "Schutz vor Durchrutschen", "--click", "In die Mitte stellen"],
        expect='"asset":"ball-1"', folder=ccd_project)
ccd_fields = json.loads((ccd_project / "prefabs/game/ball-1.json").read_text(encoding="utf-8"))["entities"][0]["components"][1]["fields"]
assert ccd_fields["ccd"] is False, "The protection checkbox did not reach the prefab command"
# Play: saved bodies fall and the zone reports its message.
played = capture("m4-editor-play", ['body_create {"shape":"ball","size":[0.8,0.8,0.8],"translation":[1.5,3,-2]}',
                                    'trigger_create {"message":"Geschafft!","translation":[0,0,-5]}', "game_play",
                                    'game_step {"ticks":70}', 'game_step {"ticks":60,"move":[0,-1]}'],
                 expect='"text":"Geschafft!"', folder=things)
# Real GUI clicks create a fixed connection and a hinge through popup rows.
# The same commands are then used by an AI/script to save and play. Compare rendered markers,
# then remove the fixed link through the panel and prove undo restores it.
joint_project = destination / "joint-project"
shutil.rmtree(joint_project, ignore_errors=True)
shutil.copytree(project, joint_project)
joint_level = joint_project / "levels/workshop.json"
joint_before = joint_level.read_bytes()
joint_commands = ['body_create {"shape":"box","size":[0.7,0.7,0.7],"bounce":0,"translation":[-2,2,1]}',
                  'level_place {"prefabAsset":"box-1","id":"second","translation":[-0.6,2,1]}',
                  'body_create {"shape":"ball","size":[0.8,0.8,0.8],"translation":[1,2,1]}',
                  'level_select {"id":"box-1-1"}']
joint_page = ["--click", "Spiel", "--click", "Verbindungen"]
before_link = capture("editor-joints-unconnected", joint_commands, joint_page, folder=joint_project)
after_link = capture("editor-joints-fixed", joint_commands, joint_page + ["--click", "Verbinden"],
                     expect='"id":"connection-1"', folder=joint_project)
assert before_link != after_link, "GUI connection did not render a marker"
removed_link = capture("editor-joints-removed", joint_commands,
                       joint_page + ["--click", "Verbinden", "--click", "Verbindung lösen"],
                       expect="OK joint_delete", folder=joint_project)
assert removed_link == before_link, "Removing a connection changed the rendered bodies"
hinge_command = 'joint_create {"id":"hinge","a":"second","b":"ball-1-1","kind":"hinge","axis":"z","limitDegrees":90}'
both = capture("editor-joints-both", joint_commands,
               joint_page + ["--click", "Verbinden", "--joint-select", "first", "1",
                             "--joint-select", "second", "2", "--joint-select", "kind", "1",
                             "--joint-select", "axis", "2", "--click", "Verbinden"],
               expect='"kind":"hinge","limitDegrees":90', folder=joint_project, size=(1600,720))
assert joint_level.read_bytes() == joint_before, "Joint editing implicitly saved"
# Save only this test copy, then play using the persisted links.
capture("editor-joints-play", joint_commands + [hinge_command,
        'joint_create {"id":"fixed","a":"box-1-1","b":"second","kind":"fixed"}',
        "project_save", "game_play", 'game_step {"ticks":90}'],
        expect='"active":true', folder=joint_project)
assert len(json.loads(joint_level.read_text(encoding="utf-8"))["joints"]) == 2

# P3.3: real drag of a fixed support, dropdown presets and typed XYZ offset.
anchor_project = destination / "anchor-project"
shutil.rmtree(anchor_project, ignore_errors=True)
shutil.copytree(project, anchor_project)
anchor_level = anchor_project / "levels/workshop.json"
anchor_before = anchor_level.read_bytes()
capture("editor-anchor-toolbox", [], ["--drag", "game:anchor", "300", "200"],
        expect='"asset":"anchor-1"', folder=anchor_project)
anchor_commands = ['body_create {"id":"hanger","shape":"box","stationary":true,"size":[0.6,0.6,0.6],"translation":[-1.6,3,1]}',
                   'body_create {"id":"pendulum","shape":"box","size":[0.65,0.65,0.65],"bounce":0,"translation":[0.4,3,1]}',
                   'level_select {"id":"hanger-1"}']
anchor_controls = joint_page + ["--joint-select", "kind", "2", "--joint-select", "axis", "2"]
preset = capture("editor-anchor-preset", anchor_commands,
                 anchor_controls + ["--joint-select", "pivot", "1", "--click", "Verbinden"],
                 expect='"pivotOffset":', folder=anchor_project, size=(1600,720))
custom = capture("editor-anchor-offset", anchor_commands,
                 anchor_controls + ["--joint-select", "pivot", "3", "--joint-offset", "X", "-1",
                                    "--joint-offset", "Y", "0.5", "--joint-offset", "Z", "0",
                                    "--click", "Verbinden"],
                 expect='"pivotOffset":[-1,0.5,0]', folder=anchor_project, size=(1600,720))
assert preset != custom, "Offset pivot did not change the actual view"
assert anchor_level.read_bytes() == anchor_before, "Anchor editing implicitly saved"
capture("editor-anchor-play", anchor_commands + [
        'joint_create {"id":"swing","a":"hanger-1","b":"pendulum-1","kind":"hinge","pivotOffset":[-1,0.5,0]}',
        "project_save", "game_play", 'game_step {"ticks":45}'],
        expect='"active":true', folder=anchor_project)
assert json.loads(anchor_level.read_text(encoding="utf-8"))["joints"][0]["pivotOffset"] == [-1,0.5,0]

# P3.4: real dropdown preset, selection/edit, play and live reversal.
motor_project = destination / "motor-project"
shutil.rmtree(motor_project, ignore_errors=True)
shutil.copytree(project, motor_project)
motor_level = motor_project / "levels/workshop.json"
motor_before = motor_level.read_bytes()
motor_commands = ['body_create {"id":"motor-anchor","shape":"box","stationary":true,"size":[0.6,0.6,0.6],"translation":[-1.6,2.2,1]}',
                  'body_create {"id":"motor-arm","shape":"box","size":[1.8,0.35,0.45],"bounce":0,"translation":[0,2.2,1]}',
                  'level_select {"id":"motor-anchor-1"}']
motor_controls = joint_page + ["--joint-select", "kind", "2", "--joint-select", "axis", "1",
                               "--joint-select", "pivot", "1", "--joint-select", "motor", "1", "--click", "Verbinden"]
capture("editor-motor-edit", motor_commands, motor_controls,
        expect='"motor":{"maxTorque":100,"speedDegreesPerSecond":45}', folder=motor_project, size=(1600,720))
capture("editor-motor-reverse", motor_commands, motor_controls + ["--joint-select", "motor", "2", "--click", "Motor ändern"],
        expect='"motor":{"maxTorque":100,"speedDegreesPerSecond":-45}', folder=motor_project, size=(1600,720))
assert motor_level.read_bytes() == motor_before, "Motor editing implicitly saved"
motor_setup = motor_commands + [
    'joint_create {"id":"drive","a":"motor-anchor-1","b":"motor-arm-1","kind":"hinge","axis":"y","pivotOffset":[-0.8,0,0],"motor":{"speedDegreesPerSecond":90,"maxTorque":100}}',
    "project_save", "game_play", 'game_step {"ticks":45}']
forward = capture("editor-motor-play", motor_setup, expect='"runtimeMotor":', folder=motor_project, size=(1600,720))
reverse = capture("editor-motor-play-reverse", motor_setup[:3] + ["game_play", 'game_step {"ticks":45}',
    'game_joint_motor {"id":"drive","motor":{"speedDegreesPerSecond":-90,"maxTorque":100}}', 'game_step {"ticks":30}'],
    expect="OK game_joint_motor", folder=motor_project, size=(1600,720))
assert forward != reverse, "Live motor reversal did not change the actual view"
capture("editor-motor-live-gui", ["game_play"], joint_page + [
        "--joint-select", "motor", "2", "--click", "Motor ändern"],
        expect="OK game_joint_motor", folder=motor_project)
assert json.loads(motor_level.read_text(encoding="utf-8"))["joints"][0]["motor"]["speedDegreesPerSecond"] == 90

# P3.5: create a lift via GUI, verify its real rail guide, reverse the
# saved motor and separately change a running motor without saving.
slider_project = destination / "slider-project"
shutil.rmtree(slider_project, ignore_errors=True)
shutil.copytree(project, slider_project)
slider_level = slider_project / "levels/workshop.json"
slider_before = slider_level.read_bytes()
slider_commands = ['body_create {"id":"mast","shape":"box","stationary":true,"size":[0.5,2.4,0.5],"translation":[-2.1,0.1,1]}',
                   'body_create {"id":"lift","shape":"box","size":[1.6,0.3,1.3],"bounce":0,"translation":[-0.1,1.3,1]}',
                   'level_select {"id":"lift-1"}']
slider_controls = joint_page + ["--joint-select", "kind", "3", "--joint-select", "axis", "1",
                               "--joint-select", "pivot", "0", "--joint-select", "motor", "3", "--click", "Verbinden"]
capture("editor-slider-edit", slider_commands, slider_controls + ["--view-zoom", "2"],
        expect='"travelMeters":[-1,1]', folder=slider_project, size=(1600,720))
capture("editor-slider-reverse", slider_commands, slider_controls + ["--joint-select", "motor", "2", "--click", "Motor ändern"],
        expect='"sliderMotor":{"maxForce":100,"speedMetersPerSecond":-0.5}', folder=slider_project, size=(1600,720))
assert slider_level.read_bytes() == slider_before, "Slider editing implicitly saved"
slider_setup = slider_commands + [
    'joint_create {"id":"lift","a":"mast-1","b":"lift-1","kind":"slider","axis":"y","travelMeters":[0,2],"sliderMotor":{"speedMetersPerSecond":1.5,"maxForce":100}}',
    "project_save", "game_play"]
initial_lift = capture("editor-slider-start", slider_setup, joint_page, expect='"runtimeSliderMotor":', folder=slider_project, size=(1600,720))
raised_lift = capture("editor-slider-play", ['level_select {"id":"lift-1"}', "game_play", 'game_step {"ticks":45}'], joint_page,
        expect='"displacementMeters":', folder=slider_project, size=(1600,720), minimum_slider_travel=.8)
assert initial_lift != raised_lift, "Lift did not visually move"
capture("editor-slider-live", ["game_play", 'game_step {"ticks":45}'], joint_page + [
        "--joint-select", "motor", "2", "--click", "Motor ändern"],
        expect="OK game_joint_slider_motor", folder=slider_project)
assert json.loads(slider_level.read_text(encoding="utf-8"))["joints"][0]["sliderMotor"]["speedMetersPerSecond"] == 1.5

# Verify real JSON-RPC calls for linear motors, not merely discovery.
slider_saved = slider_level.read_bytes()
slider_requests = [{"jsonrpc":"2.0","id":i+1,"method":"tools/call",
                    "params":{"name":name,"arguments":args}}
                   for i,(name,args) in enumerate([
                       ("game_play",{}), ("game_step",{"ticks":45}),
                       ("game_joint_slider_motor",{"id":"lift","sliderMotor":{"speedMetersPerSecond":-1.5,"maxForce":100}}),
                       ("game_step",{"ticks":30}), ("game_stop",{})])]
slider_rpc = subprocess.run([str(editor),"--mcp",str(slider_project)],
    input="\n".join(map(json.dumps,slider_requests))+"\n", text=True, capture_output=True, check=True, timeout=30)
slider_replies = list(map(json.loads,slider_rpc.stdout.splitlines()))
assert len(slider_replies)==5 and all(not reply["result"]["isError"] for reply in slider_replies)
slider_states = [json.loads(reply["result"]["content"][0]["text"]) for reply in slider_replies]
assert slider_states[1]["joints"][0]["displacementMeters"] > .8
assert slider_states[3]["joints"][0]["displacementMeters"] < slider_states[1]["joints"][0]["displacementMeters"]-.5
assert slider_states[3]["joints"][0]["runtimeSliderMotor"]["speedMetersPerSecond"] == -1.5
assert slider_level.read_bytes()==slider_saved, "MCP live motor edits changed project files"

# P3.6: choose a reusable position target and two independent event rules
# through the actual editor controls. Then play a saved version.
servo_project=destination/"servo-project"
shutil.rmtree(servo_project,ignore_errors=True)
shutil.copytree(project,servo_project)
servo_level=servo_project/"levels/workshop.json"
servo_before=servo_level.read_bytes()
servo_commands=[
    'body_create {"id":"rail","shape":"box","stationary":true,"size":[0.5,2.4,0.5],"translation":[-2.1,0.1,1]}',
    'body_create {"id":"lift","shape":"box","size":[1.6,0.3,1.3],"translation":[-0.1,1.3,1]}',
    'trigger_create {"id":"switch","size":[2,3,2],"once":false,"who":"player","translation":[0,0,0]}',
    'joint_create {"id":"lift","a":"rail-1","b":"lift-1","kind":"slider","axis":"y","travelMeters":[0,2]}']
servo_page=["--click","Spiel","--click","Ziele"]
capture("editor-servo-edit",servo_commands,servo_page+[
    "--servo-value","speed","1.5","--click","Ziel setzen",
    "--servo-value","rule","2","--click","Regel hinzufügen",
    "--joint-select","servo-phase","1","--servo-value","rule","0","--click","Regel hinzufügen"],
    expect='"phase":"exit"',folder=servo_project,size=(1600,720))
assert servo_level.read_bytes()==servo_before
servo_setup=servo_commands+[
    'joint_set_servo {"id":"lift","servo":{"target":0,"maxSpeed":1.5,"maxEffort":100,"actions":[{"trigger":"switch-1","phase":"enter","target":2},{"trigger":"switch-1","phase":"exit","target":0}]}}',
    "project_save","game_play",'game_step {"ticks":150}']
capture("editor-servo-play",servo_setup,servo_page,expect='"runtimeServo":',folder=servo_project,size=(1600,720),minimum_slider_travel=1.9)
servo_saved=servo_level.read_bytes()
capture("editor-servo-live",["game_play",'game_step {"ticks":150}'],servo_page+[
    "--servo-value","target","1","--click","Ziel setzen"],expect="OK game_joint_servo",folder=servo_project)
assert servo_level.read_bytes()==servo_saved
servo_requests=[{"jsonrpc":"2.0","id":i+1,"method":"tools/call","params":{"name":name,"arguments":args}}
    for i,(name,args) in enumerate([("game_play",{}),("game_step",{"ticks":150}),
    ("game_joint_servo",{"id":"lift","servo":{"target":1,"maxSpeed":1,"maxEffort":100}}),
    ("game_step",{"ticks":150}),("game_stop",{})])]
servo_rpc=subprocess.run([str(editor),"--mcp",str(servo_project)],input="\n".join(map(json.dumps,servo_requests))+"\n",
    text=True,capture_output=True,check=True,timeout=30)
servo_replies=list(map(json.loads,servo_rpc.stdout.splitlines()))
assert len(servo_replies)==5 and all(not reply["result"]["isError"] for reply in servo_replies)
servo_states=[json.loads(reply["result"]["content"][0]["text"]) for reply in servo_replies]
assert servo_states[1]["joints"][0]["displacementMeters"]>1.9
assert abs(servo_states[3]["joints"][0]["displacementMeters"]-1)<.05
assert servo_level.read_bytes()==servo_saved

# P3.7: stand on a user-authored platform, capture real framebuffer at both
# heights, then verify carry, detachment, sensor occupancy and live-only edits
# through a separate MCP session. No level genre or prescribed path required.
platform_project=destination/"platform-project"
shutil.rmtree(platform_project,ignore_errors=True)
shutil.copytree(project,platform_project)
platform_setup=[
    'body_create {"id":"rail","shape":"box","stationary":true,"size":[0.5,2.4,0.5],"translation":[-2.8,0,-1.8]}',
    'body_create {"id":"deck","shape":"box","size":[2.4,0.2,2.2],"bounce":0,"translation":[0,0,-1.8]}',
    'joint_create {"id":"lift","a":"rail-1","b":"deck-1","kind":"slider","axis":"y","travelMeters":[0,2],"servo":{"target":0,"maxSpeed":1.5,"maxEffort":100}}',
    'trigger_create {"id":"arrival","size":[2,0.3,2],"who":"player","once":false,"translation":[0,3.8,-1.8]}',
    "project_save"]
board=["game_play",'game_step {"ticks":21,"move":[0,-1]}']
ascend=['game_joint_servo {"id":"lift","servo":{"target":2,"maxSpeed":1.5,"maxEffort":100}}',
        'game_step {"ticks":150}']
platform_low=capture("editor-platform-board",platform_setup+board,servo_page,
                     expect='"supportPlacement":"deck-1"',folder=platform_project,size=(1600,720))
platform_level=platform_project/"levels/workshop.json"
platform_saved=platform_level.read_bytes()
platform_high=capture("editor-platform-ride",board+ascend,servo_page,
                      expect='"supportPlacement":"deck-1"',folder=platform_project,size=(1600,720),
                      minimum_slider_travel=1.95)
assert platform_low!=platform_high, "Lift ride did not change actual viewport"
platform_calls=[
    ("game_play",{}),("game_step",{"ticks":21,"move":[0,-1]}),
    ("game_joint_servo",{"id":"lift","servo":{"target":2,"maxSpeed":1.5,"maxEffort":100}}),
    ("game_step",{"ticks":150}),
    ("game_joint_servo",{"id":"lift","servo":{"target":0,"maxSpeed":1.5,"maxEffort":100}}),
    ("game_step",{"ticks":1,"jump":True}),("game_step",{"ticks":190}),
    ("game_step",{"ticks":60,"move":[1,0]}),("game_stop",{})]
platform_requests=[{"jsonrpc":"2.0","id":i+1,"method":"tools/call",
    "params":{"name":name,"arguments":args}} for i,(name,args) in enumerate(platform_calls)]
platform_rpc=subprocess.run([str(editor),"--mcp",str(platform_project)],
    input="\n".join(map(json.dumps,platform_requests))+"\n", text=True, capture_output=True, check=True, timeout=30)
platform_replies=list(map(json.loads,platform_rpc.stdout.splitlines()))
assert len(platform_replies)==len(platform_calls) and all(not r["result"]["isError"] for r in platform_replies)
platform_states=[json.loads(r["result"]["content"][0]["text"]) for r in platform_replies]
low, high, jumped, returned, walked=map(platform_states.__getitem__,[1,3,5,6,7])
assert low["grounded"] and high["grounded"] and low["supportPlacement"]==high["supportPlacement"]=="deck-1"
assert abs((high["player"][1]-low["player"][1])-high["joints"][0]["displacementMeters"])<.05
assert any(m["placement"]=="arrival-1" for m in high["messages"])
assert not jumped["grounded"] and jumped["supportPlacement"] is None and jumped["player"][1]>high["player"][1]
assert returned["grounded"] and abs(returned["player"][1]-low["player"][1])<.05
assert walked["supportPlacement"] is None and walked["player"][0]>3
assert platform_level.read_bytes()==platform_saved, "Platform play mutated authored level"
print("Native platform carry, contact, trigger, jump, walk-off and isolated play passed")

# A ball socket constrains a shared point, not an axis. Use GUI creation
# with an authored XYZ offset, then verify the independent MCP play session.
ball_project=destination/"ball-joint-project"
shutil.rmtree(ball_project,ignore_errors=True)
shutil.copytree(project,ball_project)
ball_level=ball_project/"levels/workshop.json"
ball_before=ball_level.read_bytes()
ball_commands=[
    'body_create {"id":"socket","shape":"box","stationary":true,"size":[0.6,0.6,0.6],"translation":[-1.6,3,1]}',
    'body_create {"id":"arm","shape":"box","size":[0.65,0.65,0.65],"bounce":0,"translation":[0.4,3,2.2]}',
    'level_select {"id":"socket-1"}']
ball_controls=joint_page+["--joint-select","kind","8","--joint-select","pivot","3",
    "--joint-offset","X","-1","--joint-offset","Y","0.5","--joint-offset","Z","-0.6","--click","Verbinden"]
ball_edit=capture("editor-ball-joint-edit",ball_commands,ball_controls,
    expect='"kind":"ball"',folder=ball_project,size=(1600,720))
assert ball_level.read_bytes()==ball_before
ball_setup=ball_commands+[
    'joint_create {"id":"socket-link","a":"socket-1","b":"arm-1","kind":"ball","pivotOffset":[-1,0.5,-0.6]}',
    "project_save","game_play",'game_step {"ticks":45}']
ball_play=capture("editor-ball-joint-play",ball_setup,joint_page,
    expect='"pivotErrorMeters":',folder=ball_project,size=(1600,720))
assert ball_edit!=ball_play, "Ball joint simulation did not change the rendered scene"
ball_saved=ball_level.read_bytes()
ball_calls=[("game_play",{}),("game_step",{"ticks":45}),("game_stop",{})]
ball_requests=[{"jsonrpc":"2.0","id":i+1,"method":"tools/call",
    "params":{"name":name,"arguments":args}} for i,(name,args) in enumerate(ball_calls)]
ball_rpc=subprocess.run([str(editor),"--mcp",str(ball_project)],
    input="\n".join(map(json.dumps,ball_requests))+"\n",text=True,capture_output=True,check=True,timeout=30)
ball_replies=list(map(json.loads,ball_rpc.stdout.splitlines()))
assert len(ball_replies)==len(ball_calls) and all(not r["result"]["isError"] for r in ball_replies)
ball_initial,ball_state,_=[json.loads(r["result"]["content"][0]["text"]) for r in ball_replies]
socket=ball_state["joints"][0]
assert socket["kind"]=="ball" and socket["active"] and socket["pivotErrorMeters"]<.08
assert socket["angleDegrees"] is None and socket["displacementMeters"] is None
arm=next(b for b in ball_state["bodies"]["list"] if b["placement"]=="arm-1")
initial_arm=next(b for b in ball_initial["bodies"]["list"] if b["placement"]=="arm-1")
assert arm["center"][1]<initial_arm["center"][1]-.1
assert abs(arm["center"][2]-initial_arm["center"][2])>.1
assert abs(arm["orientation"][3])<.99
assert ball_level.read_bytes()==ball_saved, "Ball joint play mutated authored level"
print("Native ball joint GUI, free rotation, pivot constraint, MCP and isolated play passed")

# Passive axial spring/damper: authored SI values through real GUI events,
# then a separate MCP session measures the settled position and velocity.
spring_project=destination/"spring-project"
shutil.rmtree(spring_project,ignore_errors=True)
shutil.copytree(project,spring_project)
spring_level=spring_project/"levels/workshop.json"
spring_before=spring_level.read_bytes()
spring_commands=[
    'body_create {"id":"holder","shape":"box","stationary":true,"size":[0.6,0.6,0.6],"translation":[-2.5,3.8,1]}',
    'body_create {"id":"weight","shape":"box","mass":1,"size":[0.8,0.8,0.8],"bounce":0,"translation":[-0.8,3.8,1]}',
    'level_select {"id":"holder-1"}']
spring_controls=joint_page+["--joint-select","kind","9","--joint-select","axis","1",
    "--spring-value","stiffness","40","--spring-value","damping","8","--spring-value","equilibrium","-0.3","--click","Verbinden",
    "--spring-value","stiffness","30","--spring-value","equilibrium","-0.5","--click","Feder ändern"]
spring_edit=capture("editor-spring-edit",spring_commands,spring_controls,
    expect='"stiffnessNewtonsPerMeter":30',folder=spring_project,size=(1600,720))
assert spring_level.read_bytes()==spring_before
spring_setup=spring_commands+[
    'joint_create {"id":"shock","a":"holder-1","b":"weight-1","kind":"spring","axis":"y","spring":{"stiffnessNewtonsPerMeter":30,"dampingNewtonSecondsPerMeter":8,"equilibriumMeters":-0.5}}',
    "project_save","game_play",'game_step {"ticks":180}']
spring_play=capture("editor-spring-play",spring_setup,joint_page,
    expect='"displacementMeters":',folder=spring_project,size=(1600,720))
assert spring_edit!=spring_play
spring_saved=spring_level.read_bytes()
spring_calls=[("game_play",{}),("game_step",{"ticks":180}),("game_stop",{})]
spring_requests=[{"jsonrpc":"2.0","id":i+1,"method":"tools/call",
    "params":{"name":name,"arguments":args}} for i,(name,args) in enumerate(spring_calls)]
spring_rpc=subprocess.run([str(editor),"--mcp",str(spring_project)],
    input="\n".join(map(json.dumps,spring_requests))+"\n",text=True,capture_output=True,check=True,timeout=30)
spring_replies=list(map(json.loads,spring_rpc.stdout.splitlines()))
assert len(spring_replies)==len(spring_calls) and all(not r["result"]["isError"] for r in spring_replies)
spring_state=json.loads(spring_replies[1]["result"]["content"][0]["text"])
shock=spring_state["joints"][0]
assert shock["kind"]=="spring" and shock["active"] and shock["spring"]["stiffnessNewtonsPerMeter"]==30
assert abs(shock["displacementMeters"]-(-.5-9.81/30))<.08 and abs(shock["linearSpeedMetersPerSecond"])<.05, shock
assert shock["angleDegrees"] is None and shock["runtimeSliderMotor"] is None
assert spring_level.read_bytes()==spring_saved
print("Native spring GUI, SI coefficients, equilibrium, damping, MCP and isolated play passed")

# Breakable connections: selected weak and strong attachments share a
# holder but have independent limits. The actual solver breaks only weak.
break_project=destination/"break-project"
shutil.rmtree(break_project,ignore_errors=True)
shutil.copytree(project,break_project)
break_level=break_project/"levels/workshop.json"
break_before=break_level.read_bytes()
break_commands=[
    'body_create {"id":"holder","shape":"box","stationary":true,"size":[0.6,0.6,0.6],"translation":[-1.5,3.2,1]}',
    'body_create {"id":"weakbox","shape":"box","mass":1,"size":[0.7,0.7,0.7],"bounce":0,"translation":[0.2,3.2,1]}',
    'body_create {"id":"strongbox","shape":"box","mass":2,"size":[0.7,0.7,0.7],"bounce":0,"translation":[-3,3.2,1]}',
    'joint_create {"id":"weak","a":"holder-1","b":"weakbox-1","kind":"fixed"}',
    'joint_create {"id":"strong","a":"holder-1","b":"strongbox-1","kind":"fixed","breakLimits":{"forceNewtons":1000}}']
break_page=joint_page+["--click","Bruchgrenzen"]
break_edit=capture("editor-break-edit",break_commands,break_page+[
    "--break-value","force","5","--click","Grenzen setzen"],
    expect='"forceNewtons":5',folder=break_project,size=(1600,720))
assert break_level.read_bytes()==break_before
break_setup=break_commands+[
    'joint_set_break {"id":"weak","breakLimits":{"forceNewtons":5}}',
    "project_save","game_play",'game_step {"ticks":45}']
break_play=capture("editor-break-play",break_setup,break_page,
    expect='"broken":true',folder=break_project,size=(1600,720))
assert break_edit!=break_play
break_saved=break_level.read_bytes()
break_calls=[("game_play",{}),("game_step",{"ticks":45}),("game_step",{"ticks":20}),
    ("game_stop",{}),("game_play",{}),("game_step",{"ticks":45}),("game_stop",{})]
break_requests=[{"jsonrpc":"2.0","id":i+1,"method":"tools/call",
    "params":{"name":name,"arguments":args}} for i,(name,args) in enumerate(break_calls)]
break_rpc=subprocess.run([str(editor),"--mcp",str(break_project)],
    input="\n".join(map(json.dumps,break_requests))+"\n",text=True,capture_output=True,check=True,timeout=30)
break_replies=list(map(json.loads,break_rpc.stdout.splitlines()))
assert len(break_replies)==len(break_calls) and all(not r["result"]["isError"] for r in break_replies)
break_states=[json.loads(r["result"]["content"][0]["text"]) for r in break_replies]
for index in (1,2,5):
    state=break_states[index]
    assert len(state["jointBreakEvents"])==1
    event=state["jointBreakEvents"][0]
    assert event["id"]=="weak" and event["forceExceeded"] and event["forceNewtons"]>=5
    assert event["tick"]>=1 and not event["torqueExceeded"]
    weak,strong=state["joints"]
    assert weak["broken"] and not weak["active"] and weak["load"]["forceNewtons"]>=5
    assert strong["active"] and not strong["broken"] and strong["load"]["forceNewtons"]<1000
    bodies={b["placement"]:b for b in state["bodies"]["list"]}
    assert bodies["strongbox-1"]["center"][1]-bodies["weakbox-1"]["center"][1]>.5
assert break_states[0]["jointBreakEvents"]==break_states[4]["jointBreakEvents"]==[]
assert break_level.read_bytes()==break_saved
print("Native fracture GUI, weak/strong independence, persistent one-shot events, MCP, replay and source preservation passed")

# The physics inspector edits an instance of a shared prefab. Mouse/keyboard
# events exercise the same command as MCP; only explicit save writes a level.
inspector_project=destination/"inspector-project"
shutil.rmtree(inspector_project,ignore_errors=True)
shutil.copytree(project,inspector_project)
inspector_level=inspector_project/"levels/workshop.json"
inspector_before=inspector_level.read_bytes()
inspector_commands=[
    'body_create {"shape":"box","id":"shared-crate","size":[0.9,0.9,0.9],"mass":2,"translation":[-2,2,1]}',
    'level_place {"id":"other-crate","prefabAsset":"shared-crate","translation":[2,2,1]}',
    'level_select {"id":"shared-crate-1"}']
inspector_edit=["--click","Physik","--body-value","mass","4.125","--body-value","bounce","0.125", "--body-value","friction","0.875",
    "--click","Schutz vor Durchrutschen","--click","Physik übernehmen"]
capture("editor-physics-inspector",inspector_commands,inspector_edit,
    expect='"mass":4.125',folder=inspector_project,size=(1600,720))
assert inspector_level.read_bytes()==inspector_before
inspector_prefab=inspector_project/"prefabs/game/shared-crate.json"
inspector_prefab_bytes=inspector_prefab.read_bytes()
capture("editor-physics-inspector-small",inspector_commands,inspector_edit+["--click","Speichern"],
    expect='"mass":4.125',folder=inspector_project,size=(900,1000))
inspector_saved=inspector_level.read_bytes()
assert inspector_saved!=inspector_before and inspector_prefab.read_bytes()==inspector_prefab_bytes
inspector_calls=[("body_inspect",{"id":"shared-crate-1"}),("body_inspect",{"id":"other-crate"}),
    ("game_play",{}),("game_step",{"ticks":40}),("game_stop",{}),
    ("body_set_properties",{"id":"shared-crate-1","entity":"base","properties":None}),
    ("body_inspect",{"id":"shared-crate-1"}),("command_undo",{}),("body_inspect",{"id":"shared-crate-1"})]
inspector_requests=[{"jsonrpc":"2.0","id":i+1,"method":"tools/call","params":{"name":name,"arguments":args}}
    for i,(name,args) in enumerate(inspector_calls)]
inspector_rpc=subprocess.run([str(editor),"--mcp",str(inspector_project)],input="\n".join(map(json.dumps,inspector_requests))+"\n",
    text=True,capture_output=True,check=True,timeout=30)
inspector_replies=list(map(json.loads,inspector_rpc.stdout.splitlines()))
assert len(inspector_replies)==len(inspector_calls) and all(not reply["result"]["isError"] for reply in inspector_replies)
inspector_results=[json.loads(reply["result"]["content"][0]["text"]) for reply in inspector_replies]
expected_properties={"mass":4.125,"bounce":.125,"friction":.875,"ccd":False}
assert inspector_results[0]["bodies"][0]["properties"]==expected_properties
assert inspector_results[0]["bodies"][0]["overridden"] and not inspector_results[1]["bodies"][0]["overridden"]
assert inspector_results[1]["bodies"][0]["properties"]["mass"]==2
for result in inspector_results[2:4]:
    body=next(body for body in result["bodies"]["list"] if body["placement"]=="shared-crate-1")
    assert all(body[key]==value for key,value in expected_properties.items())
assert inspector_results[6]["bodies"][0]["properties"]["mass"]==2 and inspector_results[8]["bodies"][0]["properties"]==expected_properties
assert inspector_level.read_bytes()==inspector_saved and inspector_prefab.read_bytes()==inspector_prefab_bytes
capture("editor-physics-inspector-play",['level_select {"id":"shared-crate-1"}',"game_play",'game_step {"ticks":40}'],["--click","Physik"],
    expect='"mass":4.125',folder=inspector_project,size=(1600,720))
assert inspector_level.read_bytes()==inspector_saved
print("Physics inspector GUI, per-instance override, resize, MCP reset/undo, runtime settings and source preservation passed")

# Collider geometry draft: real keyboard/combo events do not edit the file
# or create history until Apply. The saved project is used by standalone Player.
collider_project=destination/"collider-project"
shutil.rmtree(collider_project,ignore_errors=True)
shutil.copytree(project,collider_project)
collider_level=collider_project/"levels/workshop.json"
collider_before=collider_level.read_bytes()
collider_commands=[
    'body_create {"shape":"box","id":"shared-body","size":[0.8,0.8,0.8],"translation":[-2,2,1]}',
    'level_place {"id":"other-body","prefabAsset":"shared-body","translation":[2,2,1]}',
    'body_create {"shape":"cylinder","id":"roller","size":[0.8,1.4,0.8],"translation":[0,2,1]}',
    'level_select {"id":"shared-body-1"}']
collider_page=["--click","Physik","--click","Kollisionsform bearbeiten"]
collider_input=collider_page+["--joint-select","collider","2","--collider-value","size-x","0.75",
    "--collider-value","size-y","2","--collider-value","offset-x","0.5","--collider-value","offset-y","-0.25"]
original_outline=capture("editor-collider-original",collider_commands,collider_page,folder=collider_project,size=(1600,720),collider_edits=0)
draft_outline=capture("editor-collider-preview",collider_commands,collider_input+resize_sequence,folder=collider_project,size=(1600,720),collider_edits=0)
assert original_outline!=draft_outline and collider_level.read_bytes()==collider_before
prefab_file=collider_project/"prefabs/game/shared-body.json"
prefab_before=prefab_file.read_bytes()
capture("editor-collider-small",collider_commands,collider_input+["--click","Form übernehmen","--click","Speichern"],
    expect='"shape":"capsule"',folder=collider_project,size=(900,1000),collider_edits=1)
saved=collider_level.read_bytes()
assert saved!=collider_before and prefab_file.read_bytes()==prefab_before
collider_calls=[("body_inspect",{"id":"shared-body-1"}),("body_inspect",{"id":"other-body"}),
    ("game_play",{}),("game_step",{"ticks":120}),("game_stop",{}),
    ("body_set_collider",{"id":"shared-body-1","entity":"base","collider":None}),
    ("body_inspect",{"id":"shared-body-1"}),("command_undo",{}),("body_inspect",{"id":"shared-body-1"})]
collider_requests=[{"jsonrpc":"2.0","id":i+1,"method":"tools/call","params":{"name":name,"arguments":args}}
    for i,(name,args) in enumerate(collider_calls)]
rpc=subprocess.run([str(editor),"--mcp",str(collider_project)],input="\n".join(map(json.dumps,collider_requests))+"\n",
    text=True,capture_output=True,check=True,timeout=30)
replies_c=list(map(json.loads,rpc.stdout.splitlines()))
assert len(replies_c)==len(collider_calls) and all(not r["result"]["isError"] for r in replies_c)
results_c=[json.loads(r["result"]["content"][0]["text"]) for r in replies_c]
expected={"shape":"capsule","size":[.75,2,.75],"offset":[.5,-.25,0]}
assert results_c[0]["bodies"][0]["collider"]==expected
assert results_c[1]["bodies"][0]["shape"]=="box" and not results_c[1]["bodies"][0]["colliderOverridden"]
for state in results_c[2:4]:
    body=next(b for b in state["bodies"]["list"] if b["placement"]=="shared-body-1")
    assert body["shape"]=="capsule" and body["size"]==[.75,2,.75]
assert results_c[6]["bodies"][0]["shape"]=="box" and results_c[8]["bodies"][0]["collider"]==expected
capture("editor-collider-play",['level_select {"id":"shared-body-1"}',"game_play",'game_step {"ticks":120}'],
    collider_page,expect='"shape":"capsule"',folder=collider_project,size=(1600,720))
assert collider_level.read_bytes()==saved and prefab_file.read_bytes()==prefab_before
print("Collider preview, native shapes, independent instance, GUI/MCP, save/reset/undo and play passed")

# Material presets are optional, editable value copies. Exercise the
# actual popup, keyboard entry, named template storage, and static surfaces.
material_project=destination/"material-project"
shutil.rmtree(material_project,ignore_errors=True)
shutil.copytree(project,material_project)
material_level=material_project/"levels/workshop.json"
material_before=material_level.read_bytes()
material_commands=[
    'body_create {"id":"material-crate","shape":"box","mass":4,"ccd":false,"translation":[-2,2,1]}',
    'level_place {"id":"other-crate","prefabAsset":"material-crate","translation":[2,2,1]}',
    'body_create {"id":"floor","shape":"box","stationary":true,"size":[6,0.5,4],"translation":[0,0,1]}',
    'body_set_material {"id":"floor-1","entity":"base","material":"ice"}',
    'level_select {"id":"material-crate-1"}']
material_page=["--click","Physik","--click","Material bearbeiten"]
capture("editor-material-draft",material_commands,material_page+["--joint-select","material","3",
    "--material-value","friction","0.625"]+resize_sequence,folder=material_project,size=(1600,720))
assert material_level.read_bytes()==material_before
material_prefab=material_project/"prefabs/game/material-crate.json"
material_prefab_before=material_prefab.read_bytes()
capture("editor-material-custom",material_commands,material_page+["--joint-select","material","3",
    "--material-value","friction","0.625","--material-name","grip","--click","Vorlage speichern",
    "--joint-select","material","5","--click","Material übernehmen","--click","Speichern"],
    folder=material_project,size=(900,1000),expect='body_set_material')
material_saved=material_level.read_bytes()
assert material_saved!=material_before and material_prefab.read_bytes()==material_prefab_before
material_calls=[("material_list",{}),("body_inspect",{"id":"material-crate-1"}),("body_inspect",{"id":"other-crate"}),
    ("body_inspect",{"id":"floor-1"}),("game_play",{}),("game_step",{"ticks":45}),("game_stop",{}),
    ("material_set_preset",{"id":"grip","material":None}),("body_inspect",{"id":"material-crate-1"}),
    ("body_set_material",{"id":"material-crate-1","entity":"base","material":None}),
    ("body_inspect",{"id":"material-crate-1"}),("command_undo",{}),("body_inspect",{"id":"material-crate-1"})]
material_requests=[{"jsonrpc":"2.0","id":i+1,"method":"tools/call","params":{"name":name,"arguments":args}}
    for i,(name,args) in enumerate(material_calls)]
material_rpc=subprocess.run([str(editor),"--mcp",str(material_project)],input="\n".join(map(json.dumps,material_requests))+"\n",
    text=True,capture_output=True,check=True,timeout=30)
material_replies=list(map(json.loads,material_rpc.stdout.splitlines()))
assert len(material_replies)==len(material_calls) and all(not r["result"]["isError"] for r in material_replies)
material_results=[json.loads(r["result"]["content"][0]["text"]) for r in material_replies]
grip={"friction":.625,"bounce":.8}
assert material_results[0]["custom"]["grip"]==grip
assert material_results[1]["bodies"][0]["material"]==grip
assert material_results[1]["bodies"][0]["properties"]["mass"]==4 and not material_results[1]["bodies"][0]["properties"]["ccd"]
assert not material_results[2]["bodies"][0]["materialOverridden"]
assert material_results[3]["bodies"][0]["stationary"] and material_results[3]["bodies"][0]["material"]=={"friction":.025,"bounce":.05}
for state in material_results[4:6]:
    moving=next(body for body in state["bodies"]["list"] if body["placement"]=="material-crate-1")
    fixed=next(anchor for anchor in state["anchors"] if anchor["placement"]=="floor-1")
    assert moving["friction"]==.625 and abs(moving["bounce"]-.8)<1e-6 and fixed["material"]["friction"]==.025
assert material_results[8]["bodies"][0]["material"]==grip and not material_results[10]["bodies"][0]["materialOverridden"]
assert material_results[12]["bodies"][0]["material"]==grip
capture("editor-material-fixed-play",['level_select {"id":"floor-1"}',"game_play",'game_step {"ticks":45}'],
    material_page,expect='"friction":0.025',folder=material_project,size=(1600,720))
assert material_level.read_bytes()==material_saved and material_prefab.read_bytes()==material_prefab_before
print("Contact material GUI, presets, static/dynamic runtime, copy/reset/undo and saved project passed")

# Joint pivot gestures use the same real viewport mouse input as object
# gizmos, but remain a detached draft until one explicit geometry edit.
geometry_project=destination/"joint-geometry-project"
shutil.rmtree(geometry_project,ignore_errors=True)
shutil.copytree(project,geometry_project)
geometry_level=geometry_project/"levels/workshop.json"
geometry_before=geometry_level.read_bytes()
geometry_commands=[
    'body_create {"id":"hinge-post","shape":"box","stationary":true,"size":[1,1,1],"translation":[-1.6,1,1]}',
    'body_create {"id":"hinge-arm","shape":"box","size":[3,0.5,0.5],"translation":[0.5,2,1]}',
    'joint_create {"id":"adjustable","a":"hinge-post-1","b":"hinge-arm-1","kind":"hinge","axis":"y","limitDegrees":45,"pivotOffset":[0,0,0],"breakLimits":{"forceNewtons":100000}}']
geometry_page=joint_page+["--click","Gelenk bearbeiten"]
original_guide=capture("editor-joint-gizmo-original",geometry_commands,geometry_page,
    folder=geometry_project,size=(1600,720),geometry_edits=0)
assert capture("editor-joint-gizmo-cancel",geometry_commands,geometry_page+["--gizmo-cancel","Y","45"],
    folder=geometry_project,size=(1600,720),geometry_edits=0)==original_guide
draft_inputs=geometry_page+["--gizmo-drag","Y","45","--joint-select","geometry-axis","0",
    "--joint-geometry-value","minimum","70"]
draft_guide=capture("editor-joint-gizmo-draft",geometry_commands,draft_inputs+resize_sequence,
    folder=geometry_project,size=(1600,720),geometry_edits=0)
assert original_guide!=draft_guide and geometry_level.read_bytes()==geometry_before
capture("editor-joint-gizmo-small",geometry_commands,draft_inputs+["--click","Geometrie übernehmen","--click","Speichern"],
    folder=geometry_project,size=(900,1000),geometry_edits=1,expect='"limitDegrees":70')
geometry_saved=geometry_level.read_bytes()
saved_joint=json.loads(geometry_saved)["joints"][0]
assert saved_joint["axis"]=="x" and saved_joint["limitDegrees"]==70 and saved_joint["pivotOffset"][1]!=0
assert saved_joint["breakLimits"]=={"forceNewtons":100000}
geometry_calls=[("joint_list",{}),("game_play",{}),("game_step",{"ticks":30}),("game_stop",{}),
    ("joint_set_geometry",{"id":"adjustable","pivotOffset":None,"limitDegrees":None}),
    ("joint_list",{}),("command_undo",{}),("joint_list",{}),
    ("joint_set_geometry",{"id":"adjustable","travelMeters":[-1,1]}),("joint_list",{})]
geometry_requests=[{"jsonrpc":"2.0","id":i+1,"method":"tools/call","params":{"name":name,"arguments":args}}
    for i,(name,args) in enumerate(geometry_calls)]
geometry_rpc=subprocess.run([str(editor),"--mcp",str(geometry_project)],input="\n".join(map(json.dumps,geometry_requests))+"\n",
    text=True,capture_output=True,check=True,timeout=30)
geometry_replies=list(map(json.loads,geometry_rpc.stdout.splitlines()))
assert len(geometry_replies)==len(geometry_calls)
assert [i for i,r in enumerate(geometry_replies) if r["result"]["isError"]]==[8]
geometry_results=[json.loads(r["result"]["content"][0]["text"]) if not r["result"]["isError"] else None for r in geometry_replies]
assert geometry_results[0]["joints"][0]==saved_joint
assert geometry_results[1]["joints"][0]["active"]
assert geometry_results[5]["joints"][0].get("pivotOffset") is None and geometry_results[5]["joints"][0]["limitDegrees"] is None
assert geometry_results[7]["joints"][0]==geometry_results[9]["joints"][0]==saved_joint
assert geometry_level.read_bytes()==geometry_saved
# An asymmetric linear limit uses two independently editable fields.
linear_project=destination/"joint-travel-project"
shutil.rmtree(linear_project,ignore_errors=True)
shutil.copytree(project,linear_project)
linear_commands=[
    'body_create {"id":"rail","shape":"box","stationary":true,"translation":[-2,2,1]}',
    'body_create {"id":"platform","shape":"box","size":[2,0.5,1],"translation":[1,2,1]}',
    'joint_create {"id":"travel","a":"rail-1","b":"platform-1","kind":"slider","axis":"x","travelMeters":[-1,2],"sliderMotor":{"speedMetersPerSecond":0.5,"maxForce":100}}']
capture("editor-joint-gizmo-travel",linear_commands,geometry_page+["--joint-geometry-value","minimum","-0.625",
    "--joint-geometry-value","maximum","3.125","--click","Geometrie übernehmen","--click","Speichern"],
    folder=linear_project,size=(1600,720),geometry_edits=1)
linear_joint=json.loads((linear_project/"levels/workshop.json").read_bytes())["joints"][0]
assert linear_joint["travelMeters"]==[-.625,3.125] and linear_joint["sliderMotor"]=={"speedMetersPerSecond":.5,"maxForce":100}
print("Joint geometry GUI, detached drag/cancel, resize, native solver, MCP, save/reset/undo passed")

# Read-only physics diagnostics use the actual paused simulation and the
# authored body geometry. Compare scene pixels independently of UI labels.
debug_project=destination/"debug-project"
shutil.rmtree(debug_project,ignore_errors=True)
shutil.copytree(project,debug_project)
debug_level=debug_project/"levels/workshop.json"
debug_page=["--click","Physik","--click","Physik-Debug"]
debug_setup=[
    'body_create {"id":"debug-platform","shape":"box","stationary":true,"size":[2,0.5,2],"translation":[1.5,0,-1.5]}',
    'body_create {"id":"debug-ball","shape":"ball","size":[1,1,1],"mass":2,"bounce":0,"translation":[1.5,3,-1.5]}',
    'body_create {"id":"debug-capsule","shape":"capsule","size":[0.8,1.8,0.8],"translation":[-1.6,2,-1]}',
    'body_create {"id":"debug-cylinder","shape":"cylinder","size":[0.8,1.3,0.8],"translation":[2.8,2,-2]}',
    'project_save']
without_debug=capture("editor-physics-debug-off",debug_setup,debug_page+["--click","Kollisionsformen"],
    folder=debug_project,size=(1600,720))
saved_debug_level=debug_level.read_bytes()
assert capture("editor-physics-debug-colliders",[],debug_page+resize_sequence,
    folder=debug_project,size=(1600,720))!=without_debug
debug_play=["game_play",'game_pause {"paused":true}','game_step {"ticks":100}']
play_shapes=capture("editor-physics-debug-play",debug_play,debug_page,folder=debug_project,size=(1600,720))
assert capture("editor-physics-debug-contacts",debug_play,debug_page+["--click","Kontaktpunkte","--click","Kraftpfeile"],
    folder=debug_project,size=(1600,720))!=play_shapes
ray_args=["--debug-ray-value","start-x","1.5","--debug-ray-value","end-x","1.5","--debug-ray-value","start-z","-1.5","--debug-ray-value","end-z","-1.5","--click","Strahl testen"]
ray_base=capture("editor-physics-debug-ray-base",debug_play,debug_page,folder=debug_project,size=(900,1000))
assert capture("editor-physics-debug-ray",debug_play,debug_page+ray_args,folder=debug_project,size=(900,1000),
    expect="DEBUG_RAY tick=100 hit=1 layer=4")!=ray_base
debug_calls=[("physics_debug",{}),("game_play",{}),("game_pause",{"paused":True}),("game_step",{"ticks":100}),
    ("physics_debug",{}),("physics_raycast",{"start":[1.5,4,-1.5],"end":[1.5,-1,-1.5],"mask":4}),
    ("physics_raycast",{"start":[20,4,20],"end":[20,3,20],"mask":4}),
    ("physics_debug",{}),("physics_raycast",{"start":[1.5,4,-1.5],"end":[1.5,4,-1.5]}),("game_stop",{}),("physics_debug",{})]
debug_requests=[{"jsonrpc":"2.0","id":i+1,"method":"tools/call","params":{"name":name,"arguments":args}}
    for i,(name,args) in enumerate(debug_calls)]
debug_rpc=subprocess.run([str(editor),"--mcp",str(debug_project)],input="\n".join(map(json.dumps,debug_requests))+"\n",
    text=True,capture_output=True,check=True,timeout=30)
debug_replies=list(map(json.loads,debug_rpc.stdout.splitlines()))
assert len(debug_replies)==len(debug_calls)
assert [i for i,r in enumerate(debug_replies) if r["result"]["isError"]]==[8]
debug_results=[json.loads(r["result"]["content"][0]["text"]) if not r["result"]["isError"] else None for r in debug_replies]
assert debug_results[0]==debug_results[10] and debug_results[4]==debug_results[7]
assert debug_results[4]["tick"]==100 and debug_results[4]["contactsAvailable"] and debug_results[4]["contacts"]
assert debug_results[5]["hit"]["placement"]=="debug-ball-1" and debug_results[6]["hit"] is None
assert debug_level.read_bytes()==saved_debug_level
print("Physics debug GUI overlays, resize, real native contacts/ray, MCP and read-only project passed")

# P4.6: the physics check page lists authoring mistakes in plain words, shows
# the objects and switches on the anti-tunnelling protection with one click.
check_project=destination/"check-project"
shutil.rmtree(check_project,ignore_errors=True)
shutil.copytree(project,check_project)
check_level=check_project/"levels/workshop.json"
saved_check_level=check_level.read_bytes()
check_setup=[
    'body_create {"id":"ball","shape":"ball","size":[0.5,0.5,0.5],"translation":[0,0,3]}',
    'body_create {"id":"crate","shape":"box","size":[0.6,0.6,0.6],"translation":[0.2,0,3]}',
    'body_create {"id":"pebble","shape":"box","size":[0.15,0.15,0.15],"ccd":false,"translation":[2,0,2]}']
check_page=["--click","Physik","--click","Physik prüfen"]
found=capture("editor-physics-check",check_setup,check_page,folder=check_project,
    expect="PHYSICS_CHECK issues=2 tunneling_risk start_overlap")
fixed=capture("editor-physics-check-fixed",check_setup,check_page+["--click","Schutz einschalten","--click","Zeigen: ball-1"],
    folder=check_project,expect="PHYSICS_CHECK issues=1 start_overlap")
assert found!=fixed, "Showing an object did not change the viewport"
capture("editor-physics-check-small",check_setup,check_page,folder=check_project,size=(800,480),
    expect="PHYSICS_CHECK issues=2")
assert check_level.read_bytes()==saved_check_level
print("Physics check GUI, one-click CCD fix, object focus and unchanged project file passed")

# Start screen without a project, then "Neues Projekt" with the dungeon template.
workspace = destination / "workspace"
shutil.rmtree(workspace, ignore_errors=True)
workspace.mkdir()
def start(name, extra, expect, size=(1120, 720)):
    ppm = destination / (name + ".ppm")
    result = subprocess.run([str(editor), "--projects", str(workspace), "--screenshot", str(ppm), "--size", str(size[0]), str(size[1]), *extra],
                            check=True, timeout=60, capture_output=True, text=True)
    print(result.stdout, end="")
    assert expect in result.stdout, f"{name}: missing {expect!r}"
    magic, dimensions, maxval, pixels = ppm.read_bytes().split(b"\n", 3)
    assert magic == b"P6" and maxval == b"255" and tuple(map(int, dimensions.split())) == size
    assert len(pixels) == size[0] * size[1] * 3 and len(set(pixels)) > 40
start("m3-editor-start", [], "Captured start screen")
start("editor-start-tall", [], "Captured start screen", size=(900, 1000))
start("m3-editor-new-project", ["--start-name", "Meine Höhle", "--start-click", "Dungeon",
                                "--start-click", "Anlegen und öffnen"], "Opened project", size=(900, 1000))
created = json.loads((workspace / "meine-hoehle/project.json").read_text(encoding="utf-8"))
assert created["name"] == "Meine Höhle" and created["startLevel"] == "levels/start.json"
assert level.read_bytes() == before, "Screenshot commands changed project files"
print("Editor framebuffer readback, AI-driven viewport change and source preservation passed")
