#include <fuhgame/editor/session.hpp>
#include "../project/document_validation.hpp"

namespace fuhgame::editor {
using namespace project::detail;
namespace io = fuhglgraphics::io;

namespace {
constexpr std::size_t maxLine = 65536;
Json obj(std::initializer_list<std::pair<const std::string, Json>> members) {
    auto value = objectValue(); value.obj = members; return value;
}
Json boolean(bool b) { Json value; value.type = Json::Type::Bool; value.boolean = b; return value; }
Json arr(std::initializer_list<Json> members) { auto value = arrayValue(); value.arr = members; return value; }
Json str(const std::string& value) { return stringValue(value); }
Json rpc(const Json& id, const char* field, Json value) {
    return obj({{"jsonrpc", str("2.0")}, {"id", id}, {field, std::move(value)}});
}
std::string errorResponse(const Json& id, int code, const std::string& message) {
    return io::writeJson(rpc(id, "error", obj({{"code", numberValue(code)}, {"message", str(message)}})), 0);
}
Json schema(Json properties, Json required) {
    return obj({{"type", str("object")}, {"properties", properties}, {"required", required},
                {"additionalProperties", boolean(false)}});
}
}
Json toolCatalog() {
    auto tools = arrayValue();
    const auto empty = schema(objectValue(), arrayValue());
    const auto id = obj({{"type", str("string")}});
    const auto idSchema = schema(obj({{"id", id}}), arr({str("id")}));
    const auto triple = obj({{"type", str("array")}, {"items", obj({{"type", str("number")}})},
        {"minItems", numberValue(3)}, {"maxItems", numberValue(3)}});
    const auto transform = schema(obj({{"id", id}, {"translation", triple}, {"rotation-degrees", triple},
        {"scale", triple}}), arr({str("id"), str("translation"), str("rotation-degrees"), str("scale")}));
    auto integer = [](double lo, double hi) {
        return obj({{"type", str("integer")}, {"minimum", numberValue(lo)}, {"maximum", numberValue(hi)}});
    };
    auto number = [](double lo, double hi) {
        return obj({{"type", str("number")}, {"minimum", numberValue(lo)}, {"maximum", numberValue(hi)}});
    };
    auto enumOf = [](std::initializer_list<Json> values) { return obj({{"type", str("string")}, {"enum", arr(values)}}); };
    const auto boolType = obj({{"type", str("boolean")}});
    const auto motorSettings = schema(obj({{"speedDegreesPerSecond", number(-360,360)}, {"maxTorque", number(.01,100000)}}),
        arr({str("speedDegreesPerSecond"),str("maxTorque")}));
    const auto motor = obj({{"anyOf", arr({motorSettings,obj({{"type",str("null")}})})}});
    const auto setMotor = schema(obj({{"id",id},{"motor",motor}}), arr({str("id"),str("motor")}));
    const auto sliderMotorSettings = schema(obj({{"speedMetersPerSecond", number(-20,20)}, {"maxForce", number(.01,100000)}}),
        arr({str("speedMetersPerSecond"),str("maxForce")}));
    const auto sliderMotor = obj({{"anyOf", arr({sliderMotorSettings,obj({{"type",str("null")}})})}});
    const auto setSliderMotor = schema(obj({{"id",id},{"sliderMotor",sliderMotor}}), arr({str("id"),str("sliderMotor")}));
    const auto spring = schema(obj({{"stiffnessNewtonsPerMeter",number(0,100000)},{"dampingNewtonSecondsPerMeter",number(0,100000)},{"equilibriumMeters",number(-1000,1000)}}),
        arr({str("stiffnessNewtonsPerMeter"),str("dampingNewtonSecondsPerMeter"),str("equilibriumMeters")}));
    const auto setSpring = schema(obj({{"id",id},{"spring",spring}}),arr({str("id"),str("spring")}));
    const auto breakObject=obj({{"type",str("object")},{"properties",obj({{"forceNewtons",number(.01,100000000)},{"torqueNewtonMeters",number(.01,100000000)}})},
        {"additionalProperties",boolean(false)},{"minProperties",numberValue(1)}});
    const auto breakLimits=obj({{"anyOf",arr({breakObject,obj({{"type",str("null")}})})}});
    const auto setBreak=schema(obj({{"id",id},{"breakLimits",breakLimits}}),arr({str("id"),str("breakLimits")}));
    const auto travel = obj({{"anyOf",arr({obj({{"type",str("array")},{"items",number(-1000,1000)},
        {"minItems",numberValue(2)},{"maxItems",numberValue(2)}}),obj({{"type",str("null")}})})}});
    const auto servoRule = schema(obj({{"trigger",id},{"phase",enumOf({str("enter"),str("exit")})},{"target",number(-1000,1000)}}),
        arr({str("trigger"),str("phase"),str("target")}));
    const auto servoSettings = schema(obj({{"target",number(-1000,1000)},{"maxSpeed",number(.01,360)},
        {"maxEffort",number(.01,100000)},{"actions",obj({{"type",str("array")},{"items",servoRule},{"maxItems",numberValue(32)}})}}),
        arr({str("target"),str("maxSpeed"),str("maxEffort")}));
    const auto servo = obj({{"anyOf",arr({servoSettings,obj({{"type",str("null")}})})}});
    const auto setServo = schema(obj({{"id",id},{"servo",servo}}),arr({str("id"),str("servo")}));
    auto add = [&](const char* name, const char* description, const Json& input) {
        tools.arr.push_back(obj({{"name", str(name)}, {"description", str(description)}, {"inputSchema", input}}));
    };
    add("project_info", "Read manifest metadata, asset availability and dirty state.", empty);
    add("level_list", "List resolved placements and current selection.", empty);
    add("level_select", "Select an existing placement by stable ID.", idSchema);
    add("level_inspect", "Read a placement and its native prefab entity IDs.", idSchema);
    add("native_inspect", "Read effective authored fields of linked native components on a placement, including kind, bounds and override status. No live ECS mutations.", idSchema);
    add("native_set_field", "Set an instance-local native module field or null to inherit the prefab/variant again. Schema validated, undoable, no asset changes. Use native_inspect to discover fields.",
        schema(obj({{"id", id}, {"entity", id}, {"component", id}, {"field", id},
            {"value", obj({{"type", arr({str("boolean"), str("number"), str("string"), str("array"), str("null")})}})}}),
            arr({str("id"), str("entity"), str("component"), str("field"), str("value")})));

    add("level_set_transform", "Replace a placement's complete local TRS; generated content becomes a hybrid override.", transform);
    add("level_place", "Place a prefab asset as a new authored placement and select it (drag-and-drop uses this). "
        "id is optional (default <prefab>-<n>); TRS defaults to identity.",
        schema(obj({{"prefabAsset", id}, {"variantAsset", id}, {"id", id}, {"translation", triple},
            {"rotation-degrees", triple}, {"scale", triple}}), arr({str("prefabAsset")})));
    add("world_set_dungeon", "Make the level world a generated modular dungeon (rooms, corridors, doors, furniture, lights) "
        "or change its parameters; omitted fields keep their current values (defaults on first use). Undoable; "
        "project_info lists the generated rooms.",
        schema(obj({{"seed", integer(0, 4294967295.0)}, {"era", enumOf({str("medieval"), str("antique"), str("modern")})},
            {"gridWidth", integer(2, 24)}, {"gridDepth", integer(2, 24)}, {"roomCount", integer(2, 64)},
            {"loops", integer(0, 64)}, {"largeRoomChance", number(0, 1)}, {"cellSize", number(6, 20)},
            {"doorChance", number(0, 1)}, {"grandRooms", integer(0, 8)}, {"gloom", number(0, 1)}, {"decay", number(0, 1)},
            {"crooked", number(0, 1)}, {"chapels", number(0, 1)}, {"prisons", number(0, 1)}, {"kitchens", number(0, 1)},
            {"armories", number(0, 1)}, {"libraries", number(0, 1)}, {"crypts", number(0, 1)}, {"cave", number(0, 1)}, {"rugged", number(0, 1)}, {"relief", number(0, 1)}, {"water", number(0, 1)}, {"crystals", number(0, 1)},
            {"fungi", number(0, 1)}, {"mines", number(0, 1)}, {"furnish", boolType}, {"ornate", boolType}}), arrayValue()));
    add("dungeon_room_override", "Override one generated dungeon room: tag (game label such as boss, null removes) and/or "
        "clearProps (remove its furniture and lights for handcrafted content; doors stay) and/or type (new role: hall, "
        "chamber, storage, vault, workshop, chapel, prison, kitchen, refectory, armory, library, crypt, null keeps the generated one; not on the entrance or exit). Bound to the current layout: "
        "a later world_set_dungeon that changes the room graph drops all overrides. Undoable.",
        schema(obj({{"room", integer(0, 63)}, {"tag", obj({{"type", arr({str("string"), str("null")})}})},
            {"clearProps", boolType}, {"type", obj({{"type", arr({str("string"), str("null")})},
                {"enum", arr({str("hall"), str("chamber"), str("storage"), str("vault"), str("workshop"), str("chapel"), str("prison"), str("kitchen"), str("refectory"), str("armory"), str("library"), str("crypt"), Json{}})}})}}),
            arr({str("room")})));
    const auto nullableId = obj({{"type", arr({str("string"), str("null")})}});
    const auto rule = obj({{"type", str("object")}, {"properties", obj({{"tag", nullableId}, {"roomType", nullableId},
        {"prefabAsset", id}, {"count", integer(1, 4)}})}, {"required", arr({str("prefabAsset")})},
        {"additionalProperties", boolean(false)}});
    add("dungeon_spawn_rules", "Replace the dungeon's spawn rules. A rule matches rooms by tag (room override) or roomType "
        "(entrance, exit, hall, chamber, storage, vault, workshop, chapel, prison, kitchen, refectory, armory, library, crypt; both = both must match; neither = every room but the entrance) and puts "
        "count (1-4) instances of prefabAsset on the rooms' spawn sockets, facing the room center. Rules follow tags and "
        "types, so they survive a reroll; play runs instantiate the spawns. Undoable.",
        schema(obj({{"rules", obj({{"type", str("array")}, {"items", rule}, {"maxItems", numberValue(32)}})}}), arr({str("rules")})));
    add("level_set_camera", "Set the camera a play run of this level starts with: behind (third person), above "
        "(top-down) or eyes (first person). Players can still switch with C. Undoable.",
        schema(obj({{"camera", obj({{"type", str("string")}, {"enum", arr({str("behind"), str("above"), str("eyes")})}})}}), arr({str("camera")})));
    add("level_set_ambience", "Set the weather and time of day a play run of this level sounds like: rain, wind, thunder in a "
        "storm, birds by day and crickets by night. weather is clear, cloudy, rain or storm, or none to remove the block; "
        "timeOfDay (hours 0-24, default 12) and wind (0-1, default 0.3) are optional and keep their current value. Undoable.",
        schema(obj({{"weather", obj({{"type", str("string")}, {"enum", arr({str("clear"), str("cloudy"), str("rain"), str("storm"), str("none")})}})},
                    {"timeOfDay", obj({{"type", str("number")}, {"minimum", numberValue(0)}, {"maximum", numberValue(24)}})},
                    {"wind", obj({{"type", str("number")}, {"minimum", numberValue(0)}, {"maximum", numberValue(1)}})}}), arr({str("weather")})));
    add("world_clear", "Remove the level world (geo or dungeon); placements stay. Undoable.", empty);
    add("level_snap_to_ground", "Set a placement's height to the level world's ground at its X/Z (undoable).", idSchema);
    add("level_delete", "Delete a placement; generated content gets a removal override.", idSchema);
    add("level_duplicate", "Copy a placement as a new authored placement and select it; newId is optional (default <id>-copy).",
        schema(obj({{"id", id}, {"newId", id}}), arr({str("id")})));
    const auto degrees = obj({{"type", str("array")}, {"items", obj({{"type", str("number")}})},
        {"minItems", numberValue(4)}, {"maxItems", numberValue(4)}});
    const auto lonLat = obj({{"type", str("array")}, {"items", obj({{"type", str("number")}})},
        {"minItems", numberValue(2)}, {"maxItems", numberValue(2)}});
    add("geo_import", "Download real terrain (AWS Terrain Tiles) and OpenStreetMap features (Overpass API) for a place into "
        "assets/geo/, register them and set the level world. Give exactly one location: bbox [lonMin, latMin, lonMax, latMax] "
        "(max 0.25 deg per side), place (a name geocoded via Nominatim, e.g. \"Plauen, Germany\"), or center [lon, lat] plus "
        "radiusMeters (1..100000). Undoable; files stay on disk. Data: (c) OpenStreetMap contributors, ODbL.",
        schema(obj({{"id", id}, {"bbox", degrees}, {"place", id}, {"center", lonLat},
            {"radiusMeters", number(1, 100000)},
            {"zoom", obj({{"type", str("integer")}, {"minimum", numberValue(8)}, {"maximum", numberValue(15)}})},
            {"features", obj({{"type", str("boolean")}})},
            {"grid", obj({{"type", str("integer")}, {"minimum", numberValue(33)}, {"maximum", numberValue(1025)}})}}),
            arr({str("id"), str("zoom")})));
    const auto eraEnum = enumOf({str("medieval"), str("antique"), str("modern")});
    add("prop_catalog", "List the period prop kinds of an era (generator keys and families: furniture, door, tool, "
        "container, lighting).", schema(obj({{"era", eraEnum}}), arr({str("era")})));
    add("prop_create", "Create a period prop prefab (FuhGlGraphics PA-2: furniture, doors, tools, containers, lighting of the "
        "medieval, antique or modern era) as prefabs/props/<id>.json with a prop.period component and register it; id defaults "
        "to <era>-<kind>-<seed>. An existing identical prop is reused; files are never overwritten. With translation it is also "
        "placed and selected. One undo step; the file stays on disk.",
        schema(obj({{"era", eraEnum}, {"kind", id}, {"seed", integer(0, 4294967295.0)}, {"variation", number(0, 1)},
            {"wear", number(0, 1)}, {"id", id}, {"translation", triple}}), arr({str("era"), str("kind")})));
    add("mesh_list", "List every mesh of the project: built by the linked game module (origin module), imported (import) or a module mesh "
        "replaced by a file (replaced). With triangles, fullTriangles, frames, size in metres and the stored changes. The first call builds "
        "the module meshes and can take seconds.", empty);
    add("mesh_import", "Import a .glb or .gltf file that is already inside the project folder (path relative to the project, e.g. "
        "assets/models/tree.glb) as a mesh: textures become vertex colours, one skeletal animation becomes frames. animation names the clip (default: the one "
        "that fits the id such as walk, attack or death, else the first; none = stand still). To replace an animated figure, import the "
        "same file once per mesh, e.g. zombie, zombie-attack and zombie-death. id "
        "defaults to the file name. With the id of an existing mesh, also one of the game module, the file replaces it. Undoable.",
        schema(obj({{"path", obj({{"type", str("string")}})}, {"id", id}, {"animation", obj({{"type", str("string")}})}}), arr({str("path")})));
    add("mesh_set", "Change a mesh everywhere it is used, also in the running game: percent of triangles to keep (1..100), scale, yaw in "
        "degrees, tint as three colour factors (1 = unchanged, 0..4), animation (a name from mesh_list or none), stride in metres walked per "
        "cycle (0 = automatic; raise it when the feet move too fast), marks on the time line of the clip: at (0 to below 1), effect (asset) and/or sound (cue), "
        "socket (a name from mesh_list sockets, empty = feet), offset in metres, follow = the effect stays at the socket; null = the marks of the game module. "
        "Only the given fields change. Undoable, saved in project.json.",
        schema(obj({{"id", id}, {"percent", integer(1, 100)}, {"scale", number(0.001, 1000)}, {"yaw", number(-360, 360)},
            {"animation", obj({{"type", str("string")}})}, {"stride", number(0, 100)}, {"marks", obj({{"type", arr({str("array"), str("null")})}, {"maxItems", numberValue(16)}, {"items", obj({{"type", str("object")}})}})}, {"tint", obj({{"type", str("array")}, {"items", number(0, 4)}, {"minItems", numberValue(3)}, {"maxItems", numberValue(3)}})}}), arr({str("id")})));
    add("mesh_reset", "Undo all stored changes of a mesh; a replaced module mesh gets its original back. Undoable.", idSchema);
    add("mesh_remove", "Remove an imported mesh from the project. Refused while it is placed in the open level. The file stays on disk. Undoable.", idSchema);
    add("mesh_place", "Place a mesh of the project in the level as prefab mesh-<id> (component mesh.model). It blocks as a box.",
        schema(obj({{"id", id}, {"translation", triple}}), arr({str("id")})));
    const auto soundObject = obj({{"type", str("object")}});
    const auto textType = obj({{"type", str("string")}});
    add("audio_get", "Read the audio document of the project (audio.json): sounds by name with files and mix, music tracks, bus levels, the instruments for "
        "audio_generate and sound files under assets/audio nobody uses. The engine plays a sound when its name fits what happens: shot.<model>, hit.<model>, "
        "built.<model>, struck.<model>, broken.<model>, hurt.<model>, death.<model>, strike.<model>, voice.<model>, roll.<model>, hero.step, hero.strike, "
        "hero.hurt, hero.death, ui.click, ui.denied, game.won, game.lost. A missing name falls back: death.robot-red, death.robot, death.", empty);
    add("audio_set", "Add or change a sound, a music track or the mix in audio.json and save it at once (no undo; audio.json is created when the project has "
        "none). kind sound: value has files (list of project paths), gain 0..4, gainSpread, pitch, pitchSpread, cooldown, near and far in metres, every "
        "(seconds, for voice.*), bus (effects, music, voice, ambient). kind music: file, gain, fade. kind mix: buses, menuMusic, wonMusic, lostMusic. Only the "
        "given fields change, null means default.",
        schema(obj({{"kind", enumOf({str("sound"), str("music"), str("mix")})}, {"name", textType}, {"value", soundObject}}), arr({str("kind"), str("value")})));
    add("audio_delete", "Remove a sound or music track from audio.json, saved at once. Its files stay on disk.",
        schema(obj({{"kind", enumOf({str("sound"), str("music")})}, {"name", textType}}), arr({str("kind"), str("name")})));
    add("audio_generate", "Generate a sound effect or a piece of music from a recipe, without samples or licences. Returns measurements and notes, so it can be "
        "judged without listening; without file nothing is stored. recipe type synth: seconds, seed, loop, peak, reverb {wet, seconds, damp}, layers (1..32) of "
        "{wave: sine|triangle|saw|square|noise|pluck|bell|metal|wood|drum|voice|grains, at, seconds, gain, pan, frequency, envelope, lowpass, highpass, attack, "
        "decay, release, harmonics, vibrato [Hz, depth], tremolo [Hz, depth], voices, detune, drive, repeat, every, vary, vowels, rough, breath, count}; "
        "frequency, envelope, lowpass and highpass take a number or points [[seconds, value], ...]. Example gong: {\"type\":\"synth\",\"seconds\":3,\"reverb\":"
        "{\"wet\":0.3},\"layers\":[{\"wave\":\"metal\",\"frequency\":160,\"decay\":1.2},{\"wave\":\"drum\",\"frequency\":55,\"decay\":0.3}]}. recipe type music (always a loop, at "
        "most 180 s): bpm, beats, reverb, tracks (1..16) of {instrument, notes, at, repeat, transpose, gain, pan, reverb, lowpass}; notes like "
        "\"d4:1 f4+a4:2 r:1\" (name, octave, beats; + sounds together, r rests, x for drums). file: assets/audio/<name>.sound.json; bake also writes a .wav and uses "
        "that (faster start, larger). sound or music: name in audio.json that gets the file. Guide: docs/concepts/audio-erzeugen.md.",
        schema(obj({{"recipe", soundObject}, {"file", textType}, {"bake", boolType}, {"sound", textType}, {"music", textType}}), arr({str("recipe")})));
    const auto soundOrFile = schema(obj({{"name", textType}, {"file", textType}}), arrayValue());
    add("audio_analyze", "Measure a sound or music track (name, as the engine would find it) or a project file: seconds, peak, loudness, brightness, bands, "
        "silence, course over time, and notes on what may be wrong.", soundOrFile);
    add("audio_play", "Play a sound, music track or project file on the speakers of this computer, for the person in front of it. Repeated calls go through the "
        "variants of a sound. Also returns the measurements of audio_analyze.", soundOrFile);
    add("audio_stop", "Stop what audio_play plays.", empty);
    add("prop_set_detail", "Reduce the polygons of a placed period prop: percent of triangles to keep, 5..100 (100 = full mesh). "
        "Shape, colours and hard edges are protected. Per placement, drawing only: collision stays the same. Undoable, saved in the "
        "level, used by the player. Returns triangles and fullTriangles; level_inspect reports them too. 50 is hardly visible for "
        "most props; check low values in a picture.",
        schema(obj({{"id", id}, {"percent", integer(5, 100)}}), arr({str("id"), str("percent")})));
    const auto size = obj({{"type", str("array")}, {"items", obj({{"type", str("number")}, {"minimum", numberValue(0.1)}, {"maximum", numberValue(100)}})},
        {"minItems", numberValue(3)}, {"maxItems", numberValue(3)}});
    add("body_create", "Create a body prefab (physics.body: box, ball, capsule or cylinder that falls, bounces, collides and is pushed by "
        "the player) as prefabs/game/<shape>-<n>.json and register it. size is the full extent in metres (ball: diameter = "
        "size[0]; capsule/cylinder: X=Z diameter, Y total height, capsule Y>=X); the node origin is the bottom center, so place it higher to let it fall. An identical prefab is reused. "
        "With translation it is also placed and selected. stationary=true creates a solid fixed box (anchor); mass, bounce, friction and CCD do not apply to anchors. Native ccd defaults to true. One undo step.",
        schema(obj({{"shape", enumOf({str("box"), str("ball"), str("capsule"), str("cylinder")})}, {"size", size}, {"mass", number(0.05, 1000)},
            {"bounce", number(0, 1)}, {"friction", number(0, 1)}, {"ccd", boolType}, {"stationary", boolType}, {"id", id}, {"translation", triple}}), arr({str("shape")})));
    add("body_inspect", "Read effective authored properties of every physics body of the placement, including stable entity ID, shape, size, stationary and effective contact material plus override flags. No mutation.", idSchema);
    const auto bodyProperties = schema(obj({{"mass",number(.05,1000)}, {"bounce",number(0,1)}, {"friction",number(0,1)}, {"ccd",boolType}}),
        arr({str("mass"),str("bounce"),str("friction"),str("ccd")}));
    add("body_set_properties", "Set the selected dynamic body entity's complete instance-local mass (kg), bounce, friction and CCD. Complete settings replace any separate material override too; null resets both to prefab/variant. Other copies and source asset files stay unchanged; undoable. Does not change a running game.",
        schema(obj({{"id",id},{"entity",id},{"properties",obj({{"anyOf",arr({bodyProperties,obj({{"type",str("null")}})})}})}}),
            arr({str("id"),str("entity"),str("properties")})));
    const auto offset = obj({{"type",str("array")},{"items",number(-100,100)},{"minItems",numberValue(3)},{"maxItems",numberValue(3)}});
    const auto collider = schema(obj({{"shape",enumOf({str("box"),str("ball"),str("capsule"),str("cylinder")})},
        {"size",size},{"offset",offset}}),arr({str("shape"),str("size"),str("offset")}));
    add("body_set_collider", "Set an instance-local collider or null to reset. Full unscaled metres, offset from default bottom-centre along world-aligned axes before scaling. Round X=Z, ball X=Y=Z, capsule Y>=diameter. Stationary box only. Undoable; material, prefab and other instances untouched.",
        schema(obj({{"id",id},{"entity",id},{"collider",obj({{"anyOf",arr({collider,obj({{"type",str("null")}})})}})}}),
            arr({str("id"),str("entity"),str("collider")})));
    const auto contactMaterial = schema(obj({{"friction",number(0,1)},{"bounce",number(0,1)}}),arr({str("friction"),str("bounce")}));
    const auto nullableMaterial = obj({{"anyOf",arr({contactMaterial,obj({{"type",str("null")}})})}});
    add("material_list", "List built-in illustrative and custom level-local contact material templates.", empty);
    add("material_set_preset", "Save custom template by ID, or null to delete. Existing bodies keep their copied values.",
        schema(obj({{"id",id},{"material",nullableMaterial}}),arr({str("id"),str("material")})));
    add("body_set_material", "Copy a named template or explicit coefficients to any physics.body entity (including fixed bodies). Null restores underlying settings. Does not change mass, geometry, CCD or appearance.",
        schema(obj({{"id",id},{"entity",id},{"material",obj({{"anyOf",arr({contactMaterial,id,obj({{"type",str("null")}})})}})}}),arr({str("id"),str("entity"),str("material")})));
    add("trigger_create", "Create an invisible trigger zone prefab (trigger.zone) as prefabs/game/trigger-<n>.json and register "
        "it. It fires when who (player, things = dynamic bodies, or any) enters; once = only the first time; message is shown "
        "in play and listed by game_state. The node origin is the bottom center. With translation it is also placed. One undo step.",
        schema(obj({{"size", size}, {"once", boolType}, {"message", obj({{"type", str("string")}, {"maxLength", numberValue(200)}})},
            {"who", enumOf({str("player"), str("things"), str("any")})}, {"id", id}, {"translation", triple}}), arrayValue()));
    add("npc_create", "Create an NPC prefab (npc.agent) as prefabs/game/<behavior>-<n>.json and register it. behavior: patrol "
        "(walks between its place and place + patrol, chases the player it sees, then goes back), chase (waits until it sees "
        "the player, then chases) or guard (stays and faces the player). speed m/s, sight m (needs a free line of sight), "
        "radius/height m. NPCs walk on a 0.5 m navigation grid built at play start around them (sight + 6 m) and do not "
        "push or block the player; touching the player starts rules with when.event npc_touch (source = placement). "
        "The node origin is the feet. With translation it is also placed. One undo step.",
        schema(obj({{"behavior", enumOf({str("patrol"), str("chase"), str("guard")})}, {"speed", number(0.5, 8)},
            {"sight", number(1, 60)}, {"patrol", obj({{"type", str("array")}, {"items", number(-100, 100)},
            {"minItems", numberValue(3)}, {"maxItems", numberValue(3)}})}, {"radius", number(0.2, 2)},
            {"height", number(0.5, 4)}, {"id", id}, {"translation", triple}}), arrayValue()));
    const auto step = obj({{"type", str("object")}, {"properties", obj({{"tool", obj({{"type", str("string")},
        {"enum", arr({str("level_set_transform"), str("level_delete"), str("level_duplicate"), str("level_snap_to_ground"), str("level_place"), str("world_set_dungeon"), str("world_clear"), str("level_set_camera"), str("dungeon_room_override"), str("dungeon_spawn_rules"), str("joint_create"), str("joint_set_geometry"), str("joint_delete"), str("joint_set_motor"), str("joint_set_slider_motor"),str("joint_set_servo"),str("joint_set_spring"),str("joint_set_break"),str("body_set_properties"),str("body_set_collider"),str("body_set_material"),str("material_set_preset"),str("native_set_field"),str("prop_set_detail")})}})}, {"arguments", obj({{"type", str("object")}})}})},
        {"required", arr({str("tool")})}, {"additionalProperties", boolean(false)}});
    const auto batch = schema(obj({{"label", obj({{"type", str("string")}, {"maxLength", numberValue(128)}})},
        {"commands", obj({{"type", str("array")}, {"items", step}, {"minItems", numberValue(1)}, {"maxItems", numberValue(64)}})}}),
        arr({str("commands")}));
    add("joint_list", "List saved fixed, hinge, slider, ball and spring connections by stable placement IDs.", empty);
    add("joint_create", "Connect two authored placements with exactly one physics.body each; at least one must be dynamic. Fixed locks all motion; hinge rotates around a world axis with optional symmetric limit in degrees (default free). pivotOffset is an optional XYZ vector in metres from the rest-centre midpoint. Optional motor is a hinge velocity drive with speedDegreesPerSecond and maxTorque in N*m; null is passive. Slider only translates along axis, with optional travelMeters [lower,upper] including zero, and sliderMotor (speedMetersPerSecond, maxForce in N). Ball locks only the shared pivot and permits free rotation in all three axes; no axis, limits or drive. Spring is a passive axial spring/damper with SI coefficients, equilibrium relative to assembly and optional travelMeters. Optional breakLimits monitors native reaction force (N) and/or COM torque (Nm) for any joint type. Undoable; Bullet required to play.",
        schema(obj({{"id", id}, {"a", id}, {"b", id}, {"kind", enumOf({str("fixed"), str("hinge"), str("slider"), str("ball"), str("spring")})},
            {"axis", enumOf({str("x"), str("y"), str("z")})}, {"pivotOffset", triple}, {"motor", motor}, {"travelMeters",travel}, {"sliderMotor",sliderMotor},{"servo",servo},{"spring",spring},{"breakLimits",breakLimits},
            {"limitDegrees", obj({{"type", arr({str("number"), str("null")})}, {"minimum", numberValue(1)}, {"maximum", numberValue(179)}})}}),
            arr({str("id"),str("a"),str("b"),str("kind")})));
    add("joint_set_geometry", "Patch a saved joint's pivot offset (XYZ metres from rest-centre midpoint, null resets), axis (hinge/slider/spring), angular limit (hinge) or linear travel (slider/spring). Null limits mean free. Omitted values remain unchanged. Rejects incompatible motor/servo/spring configurations. Keeps kind, endpoints, drives and break thresholds; undoable; affects next play only.",
        schema(obj({{"id",id},{"pivotOffset",obj({{"anyOf",arr({triple,obj({{"type",str("null")}})})}})},
            {"axis",enumOf({str("x"),str("y"),str("z")})},{"limitDegrees",obj({{"type",arr({str("number"),str("null")})},{"minimum",numberValue(1)},{"maximum",numberValue(179)}})},
            {"travelMeters",travel}}),arr({str("id")})));
    add("joint_set_motor", "Change a saved hinge motor (or null for passive). Undoable; does not change a running game.", setMotor);
    add("joint_set_break", "Edit authored break thresholds (N and/or Nm); null removes them. Undoable; does not change a running game.", setBreak);
    add("joint_set_spring", "Edit authored passive spring coefficients and equilibrium; undoable, does not change a running game.", setSpring);
    add("joint_set_slider_motor", "Change a saved slider motor (or null for passive). Undoable; does not change a running game.", setSliderMotor);
    add("joint_set_servo", "Set an authored position servo for a hinge (degrees, degrees/s, Nm) or slider (m, m/s, N). Optional ordered actions map trigger placement + enter/exit to a target. Replaces velocity motor; null disables servo. Undoable.", setServo);
    add("joint_delete", "Remove a saved connection by ID without deleting its bodies. Undoable.", idSchema);
    add("command_batch", "Apply several edit tools as one transaction: all succeed and form one undo step, or nothing changes.", batch);
    add("command_undo", "Undo one document edit (a batch counts as one).", empty);
    add("command_redo", "Redo one document edit (a batch counts as one).", empty);
    add("command_history", "Read undo depth, the execute/undo/redo log and the replay records of applied edits.", empty);
    add("physics_debug", "Read authored or isolated live body collider shapes/poses, nominal gravity in N and last Bullet tick contacts (position, normal B to A, normal impulse N*s and impulse/dt in N). Counts and truncation flags are explicit. Lightweight does not measure persistent contact impulses. No play or document changes.", empty);
    const auto rayPoint=obj({{"type",str("array")},{"items",number(-1000000,1000000)},
        {"minItems",numberValue(3)},{"maxItems",numberValue(3)}});
    add("physics_raycast", "Read-only closest segment hit in running/paused game on the existing solver mirror. Start/end world XYZ metres; layer bitmask 1 terrain, 2 static, 4 dynamic, 8 character (default 15); returns hit=null for miss. Lightweight uses approximate CPU boxes/terrain. No history or implicit tick.",
        schema(obj({{"start",rayPoint},{"end",rayPoint},{"mask",obj({{"type",str("integer")},{"minimum",numberValue(1)},{"maximum",numberValue(15)}})}}),arr({str("start"),str("end")})));
    add("game_play", "Start an isolated play run of the current (unsaved) level; levels without a world use flat ground. Never changes the document.", empty);
    add("quest_list", "List registered quest graph assets and project-relative paths.", empty);
    add("quest_node_catalog", "List built-in and selected native quest node descriptors, ports, fields and extension versions.", empty);
    add("quest_create", "Create a quest in a clean stopped game project, without overwriting: Start -> Complete, or a template from quest_templates, or a global rule (event, optionally the action it causes, once default true). Undoable asset registration; project_save before quest_open.",
        schema(obj({{"id",id},{"template",id},{"event",id},{"action",id},{"once",boolType}}),arr({str("id")})));
    add("quest_templates", "Templates for quest_create, also every quest of the game as quest:<id>, plus the events and actions a global rule can use.", empty);
    add("quest_overview", "All quests together, the open draft as it is now: rules (automatic starts in words), links (which quest sets off, runs, waits for or reads what another one changes: subquest, event, ending, state, value), unstarted quests, and the picture with places.", empty);
    add("quest_open", "Open a registered quest by asset ID; refuses to discard unsaved changes.",
        schema(obj({{"asset",id}}),arr({str("asset")})));
    add("quest_inspect", "Read the open quest graph and draft dirty/undo/redo state.", empty);
    const auto questDocument = obj({{"type",str("object")}});
    add("quest_validate", "Validate the open quest or supplied definition without mutating. Checks graph, typed references and selected native descriptors.",
        schema(obj({{"definition",questDocument}}),arrayValue()));
    add("quest_replace", "Replace the open graph with one complete valid definition (same asset ID). One undo step; no file write.",
        schema(obj({{"definition",questDocument}}),arr({str("definition")})));
    add("quest_batch", "Atomic 1..128 operations: node_add/node_replace {node}, node_remove {id}, edge_add/edge_replace {edge}, edge_remove {id}, set_parameters/set_locals/set_events/set_triggers {values}, set_revision {revision}; guided operations that keep the graph complete: node_insert {edge, kind} (into a connection), node_delete {id}, node_configure {node} (connections follow its ports), connect {edge, target}, field_set {node, path, value} with the paths of quest_form, entry_add/entry_remove {node, path}, layout_set {places} ({} = automatic); each has op. Validates final graph; one undo step, no file write.",
        schema(obj({{"operations",obj({{"type",str("array")},{"items",questDocument},{"minItems",numberValue(1)},{"maxItems",numberValue(128)}})}}),arr({str("operations")})));
    add("quest_form", "Form of one node of the open quest: fields with path, label, value, kind, choices. The start node also holds the values, events and automatic starts of the quest. Change with quest_batch field_set.",
        schema(obj({{"node",id}}),arr({str("node")})));
    add("quest_layout", "Places of all nodes in the graph view, authored or automatic, in units of a node height.", empty);
    add("quest_sim", "Quest debugger without a game. do: open (open draft plus saved quests), start {quest, bindings}, step {ticks}, decide {option, '' after a line}, objective {node, success}, event {event, payload}, fact {fact, value, null = unreadable}, outcome {action, outcome: applied|rejected|error}, break {nodes: [\"quest/node\"]}, rewind {ticks}, seed {seed}, reset, explore {quest, bindings} (all ways and nodes never visited), show, close. Never changes files, saves or the running game.",
        obj({{"type",str("object")},{"properties",obj({{"do",obj({{"type",str("string")}})}})},{"required",arr({str("do")})},{"additionalProperties",boolean(true)}}));
    add("game_quests", "Quests of the running game: do show (default), start {quest, bindings}, decide {option}, event {event, payload}.",
        obj({{"type",str("object")},{"properties",obj({{"do",obj({{"type",str("string")}})}})},{"additionalProperties",boolean(true)}}));
    add("quest_undo", "Undo one open quest edit (separate from project history).", empty);
    add("quest_redo", "Redo one open quest edit.", empty);
    add("quest_save", "Save valid quest draft to its registered file, refusing external changes.", empty);
    add("quest_close", "Close the quest; unsaved edits require explicit discard=true.",
        schema(obj({{"discard",boolType}}),arr({str("discard")})));
    add("cinematic_list", "List the cutscenes of the project (.cinematic.json) with length in milliseconds; broken ones with their error.", empty);
    add("cinematic_get", "Read a cutscene: shots with camera keys, fades, captions, actors, effects and cues on one time axis in milliseconds.", schema(obj({{"asset",id}}),arr({str("asset")})));
    add("cinematic_at", "What a cutscene shows at one moment in the open level: camera eye, look and fov, shot, actors, effects, captions, cover, bars, cues so far, and a missing placement. Changes nothing.",
        schema(obj({{"asset",id},{"milliseconds",obj({{"type",str("number")}})}}),arr({str("asset"),str("milliseconds")})));
    add("cinematic_set", "Replace a cutscene with a complete v1 document (see cinematic_get). Checked as a whole and saved at once, no undo. Refuses a running game.",
        schema(obj({{"asset",id},{"definition",obj({{"type",str("object")}})}}),arr({str("asset"),str("definition")})));
    add("cinematic_create", "Create scenes/<id>.cinematic.json with a title and register it, without overwriting files. Undoable registration; call project_save afterwards.",
        schema(obj({{"id",id},{"name",id}}),arr({str("id"),str("name")})));
    add("cinematic_open", "Open a cutscene by asset ID to work on it, with undo and without writing the file; refuses to discard unsaved changes. cinematic_at then shows the draft.", schema(obj({{"asset",id}}),arr({str("asset")})));
    add("cinematic_inspect", "Read the open cutscene, whether it is unsaved and whether undo or redo are possible.", empty);
    add("cinematic_edit", "1..128 operations as one undo step, no file write. A path names things by track, ID and field: duration, shots/wide, shots/wide/keys/1/fov, sky/0/light. set {path, value; null = default}, "
        "add {path of a list: shots, fades, captions, actors, effects, lights, sky, looks, pictures, choices, cues, shots/ID/keys, actors/ID/keys, choices/ID/options; at = moment in ms; value = fields that differ}, remove {path}, duplicate {path}, move {path, by = ms}, "
        "template {kind: ride (camera in a curve around a place), talk (close, with a subtitle) or title; at; place}. The answer names what was made.",
        schema(obj({{"operations",obj({{"type",str("array")},{"items",obj({{"type",str("object")}})},{"minItems",numberValue(1)},{"maxItems",numberValue(128)}})}}),arr({str("operations")})));
    add("cinematic_form", "Fields of one thing of the open cutscene with label, kind, value and choices; path \"\" = the cutscene itself. Change them with cinematic_edit set.", schema(obj({{"path",obj({{"type",str("string")}})}}),arr({str("path")})));
    add("cinematic_check", "What looks wrong in the open cutscene: places, models, effects, sounds and pictures that are not there, gaps between shots, words too short to read.", empty);
    add("cinematic_undo", "Undo one change of the open cutscene (separate from project history).", empty);
    add("cinematic_redo", "Redo one change of the open cutscene.", empty);
    add("cinematic_save", "Write the open cutscene to its file, refusing if somebody else changed it.", empty);
    add("cinematic_close", "Close the open cutscene; unsaved changes need discard=true.", schema(obj({{"discard",boolType}}),arr({str("discard")})));
    add("effect_create", "Create a new fire or sparks recipe in a clean stopped project, without overwriting files. Undoable asset registration; call project_save before effect_open. Undo removes registration, not the file.",
        schema(obj({{"id",id},{"name",id},{"template",enumOf({str("fire"),str("sparks")})}}),
            arr({str("id"),str("name"),str("template")})));
    add("effect_open", "Open a registered effect asset by ID for editing; refuses to discard unsaved recipe changes.",
        schema(obj({{"asset",id}}),arr({str("asset")})));
    add("effect_inspect", "Read the open recipe, asset ID, dirty and undo/redo state; no mutations.", empty);
    add("effect_replace", "Replace the open draft with a complete v1 recipe object. Strict validation; one recipe undo step, no file write.",
        schema(obj({{"definition",obj({{"type",str("object")}})}}),arr({str("definition")})));
    add("effect_set_timeline", "Set total duration in seconds (0.001..600) and looping atomically. Existing layer windows are unchanged; shortening past a layer end is rejected. One undo step; no file write.",
        schema(obj({{"duration",number(0.001,600)},{"loop",boolType}}),arr({str("duration"),str("loop")})));
    add("effect_patch_layer", "Edit a layer by stable ID (intensity, size, timing, color, asset, emitter parameters, sound {pitch 0.5..2, loop} of a sound layer, or light intensityCurve [progress,factor] keys). Partial emitter and sound fields merge; null removes asset/emitter/sound; for a sound layer intensity is the loudness and size the metres of full loudness; [] clears a light curve. One undo step; no file write.",
        schema(obj({{"layer",id},{"changes",obj({{"type",str("object")}})}}),arr({str("layer"),str("changes")})));
    add("effect_add_layer", "Append a layer covering the recipe duration with a unique stable ID. Particles, light, trail, shake, fire and haze are reference-free; trail starts with a two-point ribbon, shake nudges the camera once at its start (intensity 0..1, size = metres of full strength), fire is a volumetric flame (size = height in metres, a particle flame without the high graphics setting), haze is shimmering hot air (size = height, high graphics setting only). Decal, mesh and sound require a registered picture, model or sound asset ID (effect_asset_import registers one); asset is forbidden for the other starters. One undo step; no file write.",
        schema(obj({{"id",id},{"kind",enumOf({str("particles"),str("light"),str("trail"),str("shake"),str("fire"),str("haze"),str("decal"),str("mesh"),str("sound")})},{"asset",id}}),arr({str("id"),str("kind")})));
    add("effect_remove_layer", "Remove a layer by stable ID (including the last layer). One undo step; no file write.",
        schema(obj({{"layer",id}}),arr({str("layer")})));
    add("effect_move_layer", "Move a layer by stable ID to its final zero-based index (0..layer count minus 1). One undo step for a change; no file write.",
        schema(obj({{"layer",id},{"index",integer(0,63)}}),arr({str("layer"),str("index")})));
    add("effect_asset_import", "Register a picture (.png, .jpg), model (.glb, .gltf) or sound (.ogg, .wav, .sound.json) that is already inside the project folder for use in effect layers. Checks that an effect can use it, saves the registration at once and keeps an open effect draft. id defaults to the file name; a file that is registered already returns its asset. Undoable registration.",
        schema(obj({{"path",id},{"id",id}}),arr({str("path")})));
    add("effect_undo", "Undo one edit in the open effect recipe (not level history).", empty);
    add("effect_redo", "Redo one edit in the open effect recipe (not level history).", empty);
    add("effect_save", "Explicitly save the valid recipe to its registered project file; refuses external changes.", empty);
    add("effect_close", "Close the open recipe. Only discard=true explicitly discards unsaved edits.",
        schema(obj({{"discard",boolType}}),arr({str("discard")})));
    add("effect_preview_start", "Start or restart the isolated open draft at time zero; works before saving. Rereads pictures, models and sounds from the project; notes names what could not be used. Refuses a running game.", empty);
    add("effect_preview_stop", "Close the transient effect preview without changing the draft.", empty);
    add("effect_preview_pause", "Pause or resume the active preview without advancing gameplay.",
        schema(obj({{"paused",boolType}}),arr({str("paused")})));
    add("effect_preview_step", "Advance the paused preview by 1..600 fixed 1/60-second ticks.",
        schema(obj({{"ticks",integer(1,600)}}),arr({str("ticks")})));
    add("effect_preview_seek", "Scrub the open preview from time zero to seconds within its duration; pause and replay in bounded batches. While seeking, effect_preview_step advances at most the remaining ticks.",
        schema(obj({{"seconds",number(0,600)}}),arr({str("seconds")})));
    add("effect_preview_state", "Read preview stage, active/paused state, elapsed time, seek progress and active layer IDs.", empty);
    add("game_effect_start", "Start a registered .vfx.json recipe in the running or paused game at world XYZ. Returns a transient effectHandle (slot and exact generation string). No level or history changes.",
        schema(obj({{"asset",id},{"position",rayPoint}}),arr({str("asset"),str("position")})));
    const auto effectSlot = obj({{"type",str("integer")},{"minimum",numberValue(0)},{"maximum",numberValue(127)}});
    const auto effectGeneration = obj({{"type",str("string")}});
    add("game_effect_stop", "Stop a transient effect by its returned slot/generation (stale handles are rejected).",
        schema(obj({{"slot",effectSlot},{"generation",effectGeneration}}),arr({str("slot"),str("generation")})));
    add("game_effect_move", "Move a running effect's emitter and lights in world XYZ, without changing its lifetime or the project.",
        schema(obj({{"slot",effectSlot},{"generation",effectGeneration},{"position",rayPoint}}),arr({str("slot"),str("generation"),str("position")})));
    add("game_pause", "Pause or resume the play run's frame clock.", schema(obj({{"paused", obj({{"type", str("boolean")}})}}), arr({str("paused")})));
    const auto move = obj({{"type", str("array")}, {"items", obj({{"type", str("number")}, {"minimum", numberValue(-1)}, {"maximum", numberValue(1)}})},
        {"minItems", numberValue(2)}, {"maxItems", numberValue(2)}});
    add("game_step", "Advance the play run by fixed 1/60 s ticks with world X/Z movement, an optional jump, an optional "
        "interact (E on the first tick: opens or closes the nearest dungeon door in reach and is \"use\" for zone_use rules) "
        "and an optional item use key 1..9 (the k-th usable item, item_use rules). For native modules: key presses a letter key, "
        "pick clicks a place the module made clickable (placement ID). Works while paused. A level_load rule "
        "switches levels: another level is opened in the editor from disk (refused with unsaved changes).",
        schema(obj({{"ticks", obj({{"type", str("integer")}, {"minimum", numberValue(1)}, {"maximum", numberValue(600)}})},
            {"move", move}, {"jump", obj({{"type", str("boolean")}})}, {"interact", obj({{"type", str("boolean")}})},
            {"item", obj({{"type", str("integer")}, {"minimum", numberValue(1)}, {"maximum", numberValue(9)}})},
            {"key", obj({{"type", str("string")}, {"pattern", str("^[a-z]$")}})}, {"pick", id}}), arr({str("ticks")})));
    add("game_joint_servo", "Set position servo and optional trigger rules in the running/paused game only. Replaces live velocity motor; null disables servo. Targets must respect joint limits.", setServo);
    add("game_joint_slider_motor", "Change a running or paused slider motor without altering the level or zero position. null disables; zero speed brakes.", setSliderMotor);
    add("game_joint_motor", "Change a live hinge motor in the running or paused game by ID, without changing the saved level or reference angle. null disables; zero speed brakes.", setMotor);
    add("game_body_push", "Kick a dynamic body in the running or paused game: add a velocity change (XYZ m/s, length at most 50) "
        "to the first live body of the placement. Takes effect on the next tick; the saved level never changes.",
        schema(obj({{"placement",id},{"velocity",obj({{"type",str("array")},{"items",number(-50,50)},
            {"minItems",numberValue(3)},{"maxItems",numberValue(3)}})}}),arr({str("placement"),str("velocity")})));
    add("asset_list", "List the project's assets like the editor's asset browser: optional category (e.g. moebel, tueren, werkzeug, "
        "kisten, lampen, props, physik, ton), tag and a case-insensitive text query over id, path, category and tags. Returns assets "
        "(id, path, category, tags, present, problem when the file is missing) and the count per category of the whole project.",
        schema(obj({{"category",id},{"tag",id},{"query",id}}),arr({})));
    add("asset_info", "Details of one asset: category, tags, whether the file is present (else problem), size in bytes and the "
        "placements that use it (usedBy).", schema(obj({{"id",id}}),arr({str("id")})));
    add("asset_set_info", "Set an asset's category (a short lowercase ID, empty = automatic by file kind) and/or its tags (up to 12 "
        "lowercase IDs). Undoable like any edit.", schema(obj({{"id",id},{"category",id},
        {"tags",obj({{"type",str("array")},{"items",id}})}}),arr({str("id")})));
    add("asset_set_sound", "Set the import settings of a sound asset (.wav, .ogg, .sound.json): gainDb makes it louder or softer "
        "(-24 to +12 dB), normalize scales its loudest peak to 0.9 first, mono mixes all channels down. Fields you leave out keep "
        "their value; all defaults (0 dB, both off) remove the settings. They apply whenever the sound loads, and a play run "
        "reloads a changed sound file by itself. Undoable.",
        schema(obj({{"id", id}, {"gainDb", obj({{"type", str("number")}, {"minimum", numberValue(-24)}, {"maximum", numberValue(12)}})},
                    {"normalize", obj({{"type", str("boolean")}})}, {"mono", obj({{"type", str("boolean")}})}}), arr({str("id")})));
    add("physics_fix", "One-click fix of a physics_check hint, undoable like any edit. code tunneling_risk: switch ccd on for the "
        "body. code mass_ratio: set the heavier joint body to 50x the lighter mass. code start_overlap: move the dynamic body "
        "of the pair apart along the axis of least overlap. placement is any placement named by the hint. Fails if the hint is "
        "gone or the body has its own contact material (use body_set_properties). Does not change a running game.",
        schema(obj({{"code",enumOf({str("start_overlap"),str("mass_ratio"),str("tunneling_risk")})},{"placement",id}}),
            arr({str("code"),str("placement")})));
    add("physics_check", "Read-only check of the current level's physics setup without playing: start_overlap (bodies "
        "start inside each other; conservative boxes, connected pairs skipped), mass_ratio (a joint between dynamic bodies "
        "over 100x mass ratio) and tunneling_risk (body under 20 cm with ccd off). Returns ok and up to 64 issues "
        "with placements, joint and a fix hint.", empty);
    add("game_stop", "Stop the play run and release all runtime entities and colliders.", empty);
    add("game_state", "Read play state: running, paused, ticks, player position, active effects (effectsActive), collision chunks, entities, "
        "doors, characterCollider, audio (only when sound is on: sources with placement, sound, bus, position, distance and occlusion 0..1), bodies (backend, total, moving, impacts, the first 64 with placement, center, orientation quaternion XYZW, grounded, ccd requested, ccdActive effective), anchors (stationary placement and center), joints (active, angleDegrees, angularSpeedDegreesPerSecond, authored motor and runtimeMotor; displacementMeters, linearSpeedMetersPerSecond, authored sliderMotor and runtimeSliderMotor; authored servo and runtimeServo with target and actions; ball pivotA/pivotB/pivotErrorMeters; spring SI settings plus measured displacementMeters and linearSpeedMetersPerSecond; breakLimits, broken, load), jointBreakEvents (all fractures this play session, stable IDs, tick, measured N/Nm, exceeded flags), trigger zones (fired, inside), triggerEvents (enter/stay/exit of the latest tick), the last trigger messages, npcs (placement, behavior, mode idle/patrol/chase/search/return, feet, yawDegrees, sees, touching, pathPoints) with navigation (cellMeters, width, depth, walkable cells) and, for a level with rules, logic (outcome playing/won/lost, outcomeText, values, timers, hud lines, notices, hidden placements, overflowed).", empty);
    const auto anyObject = obj({{"type", str("object")}});
    add("logic_get", "Read the game rules of the level: variables (id, initial, label, hud, min, max), timers (id, seconds, "
        "repeat, autostart, hud, label), rules (id, when {event, source}, if [conditions], then [actions], once) and a German "
        "sentence per rule in ruleTexts.", empty);
    add("logic_set_variable", "Add or replace (same id) a number variable, e.g. {\"id\":\"coins\",\"initial\":0,"
        "\"label\":\"Münzen\",\"hud\":true,\"min\":0}. hud shows it on screen while playing. Undoable.",
        schema(obj({{"variable", anyObject}}), arr({str("variable")})));
    add("logic_set_timer", "Add or replace (same id) a countdown: {\"id\":\"clock\",\"seconds\":60,\"autostart\":true,"
        "\"hud\":true,\"label\":\"Zeit\",\"repeat\":false}. Running out fires the event timer. Undoable.",
        schema(obj({{"timer", anyObject}}), arr({str("timer")})));
    add("logic_set_rule", "Add or replace (same id) a rule. when.event: start, zone_enter, zone_exit, zone_stay (every tick "
        "inside), zone_use (E inside), npc_touch (source = trigger or NPC placement), timer (source = timer), variable (source = "
        "variable, runs when it changes), item (source = item, its count changed), item_use (source = usable item, keys 1-9), cinematic_event (source = name of an event of a scene), cinematic_end (source = the scene that is over). "
        "Game-wide variables and timers of game.json are named game.<id>. if: up to 8 {variable, compare (== != < <= > >=), "
        "value} or {item, compare, value}. then: 1..16 actions {do, target, value, text, at}: set/add (target "
        "variable, value), message (text), timer_start/timer_stop (target timer), win/lose (optional text, ends the whole game), "
        "hide/show (target placement: look, trigger zones and NPC), teleport (target placement), servo (target joint, value = "
        "degrees or metres), item_give/item_take (target item, value = whole count), level_load (target level ID, optional at = "
        "placement there). once: run at most one time per level visit; cooldown: at most every N seconds. Example: {\"id\":\"coin1\",\"when\":{\"event\":\"zone_enter\","
        "\"source\":\"coin1\"},\"then\":[{\"do\":\"add\",\"target\":\"coins\",\"value\":1},{\"do\":\"hide\","
        "\"target\":\"coin1\"}]}. Undoable.", schema(obj({{"rule", anyObject}}), arr({str("rule")})));
    add("logic_delete", "Delete a logic variable, timer or rule by id (refused while a rule still uses it). Undoable.",
        schema(obj({{"kind", enumOf({str("variable"), str("timer"), str("rule")})}, {"id", id}}), arr({str("kind"), str("id")})));
    add("game_save", "Save the running game (level, player, bodies, zones, doors, rule values and timers, items and game variables) under a slot name "
        "(a-z, 0-9, - _ .) in the user's save folder (FUHGAME_SAVE_DIR overrides it). The level is not changed.",
        schema(obj({{"slot", id}}), arr({str("slot")})));
    add("game_load", "Start a fresh play run of the saved game's level (another level is opened in the editor first) and put "
        "the saved game of a slot into it, with items and game variables. Refused when the level was changed since saving.", schema(obj({{"slot", id}}), arr({str("slot")})));
    add("game_saves", "List the save slots of this project.", empty);
    add("game_restart", "Restart the running play run from the level as it is now (fresh variables, timers and positions).", empty);
    add("game_logic_set", "Set a logic variable of the running game (debugging; the level is not changed).",
        schema(obj({{"variable", id}, {"value", obj({{"type", str("number")}})}}), arr({str("variable"), str("value")})));
    add("game_item_set", "Set how many of an item the player carries in the running game (debugging; clamped to 0..max).",
        schema(obj({{"item", id}, {"count", obj({{"type", str("number")}})}}), arr({str("item"), str("count")})));
    const auto gameKind = enumOf({str("variable"), str("timer"), str("item"), str("rule")});
    add("game_get", "Read the game document (game.json: what lasts across the levels of a game): game-wide variables and "
        "timers (named game.<id> in every rule), items (id, label, initial, max, hud, usable), game rules with a German sentence "
        "per rule in ruleTexts, keepLevels, the file and every playable level (path, id, start, open).", empty);
    add("game_set", "Add or replace (same id) something in game.json and save it at once (no undo; game.json is created and "
        "named in the manifest on first use). kind variable/timer/rule take the same objects as logic_set_variable/timer/rule; "
        "kind item: {\"id\":\"key\",\"label\":\"Schlüssel\",\"initial\":0,\"max\":1,\"hud\":true,\"usable\":false} "
        "(usable puts it on a use key 1-9 for item_use rules). Checked against every level of the project.",
        schema(obj({{"kind", gameKind}, {"value", anyObject}}), arr({str("kind"), str("value")})));
    add("game_delete", "Delete a game-wide variable, timer, item or rule from game.json and save it at once (refused while a "
        "game rule still uses it).", schema(obj({{"kind", gameKind}, {"id", id}}), arr({str("kind"), str("id")})));
    add("game_options", "Game options in game.json, saved at once. keepLevels: a level left by level_load goes on where it was "
        "on the next visit (rule state: values, timers, rule runs, hidden things); false: every visit starts it fresh.",
        schema(obj({{"keepLevels", obj({{"type", str("boolean")}})}}), arr({str("keepLevels")})));
    add("level_create", "Create an empty level levels/<id>.json, add it to the manifest's levels and save both at once "
        "(refused with unsaved changes). Open it with level_open.", schema(obj({{"id", id}}), arr({str("id")})));
    add("level_open", "Open another level of the project (start level or one of levels) by level ID or path for editing; "
        "refused with unsaved changes. Stops a play run; undo starts empty.", schema(obj({{"id", id}}), arr({str("id")})));
    add("project_save", "Explicitly save the manifest (if changed) and the open level.", empty);
    add("project_export", "Export the saved project as a game folder that runs without the editor: the player program, "
        "game/ (project.json, start level, manifest assets), start.sh/start.bat, LIESMICH.txt and the licence texts. "
        "folder: absolute path, new or empty, not inside the project. Refused while there are unsaved changes.",
        schema(obj({{"folder", obj({{"type", str("string")}})}}), arr({str("folder")})));
    return tools;
}
std::string handleMcpLine(Session& session, const std::string& line) {
    Json request;
    std::string error;
    if (line.size() > maxLine || !io::parseJson(line, request, &error) || !uniqueObjectKeys(line, error))
        return errorResponse({}, -32700, "Invalid or oversized JSON");
    const auto& id = request.at("id");
    if (!request.isObject() || request.at("jsonrpc").asString() != "2.0" ||
        !request.at("method").isString() || !(id.isNull() || id.isString() || id.isNumber()))
        return errorResponse({}, -32600, "Invalid request");
    // Notifications never execute a mutating command or return a response.
    if (!request.contains("id")) return {};
    const auto method = request.at("method").str;
    const auto& params = request.at("params");
    Json result;
    if (method == "initialize") {
        result = obj({{"protocolVersion", str("2024-11-05")}, {"capabilities", obj({{"tools", objectValue()}})},
            {"serverInfo", obj({{"name", str("FuhGameEditor")}, {"version", str("0.1.0")}})},
            // Optional hint most MCP clients pass to the model: what tools/list cannot tell.
            {"instructions", str("FuhGameEditor builds levels of a FuhGameEngine project; see tools/list. "
                "For complex NPC and other meshes, FuhGLCore has a ready CSG function (constructive solid geometry) in C++: "
                "#include <fuhgl/render/solid.hpp>, namespace fuhgl::render. Combine makeCube, makeSphere, makeCylinder, "
                "makeCone, makeTorus and translated with a | b (union), a - b (difference), a & b (intersection), then call "
                "buildMeshData(resolution, color). Use it instead of writing triangles by hand. It needs C++ engine or game "
                "code: there is no MCP tool or prefab field for CSG yet. Guide in the engine sources: AGENTS.md and "
                "docs/concepts/csg-meshes.md. "
                "Sounds and music: audio_get shows what the game plays, audio_generate makes new ones from a recipe, audio_play lets the person hear them. "
                "To reduce the polygons of a detailed mesh, use reduceMesh(meshData) from <fuhgl/render/simplify.hpp> (C++): it keeps "
                "shape, colours and hard edges and finds the triangle count itself. For placed period props use the tool prop_set_detail, for all other meshes of the project mesh_list and mesh_set. "
                "Level of detail (LOD) also exists, in C++: for meshes makeLodMesh or buildLodChain "
                "(#include <fuhgl/render/simplify.hpp>) with MeshComponent::addLodMesh; for landscapes physics::StreamedScene "
                "(#include <fuhgame/physics/streamed_scene.hpp>), which the player already uses: terrain LOD is on by default, "
                "player option --object-lod 2|3 adds buildings and plants (experimental). Do not write another LOD system. "
                "There is no MCP tool or prefab field for LOD. Guide: docs/concepts/lod.md.")}});
    } else if (method == "ping") result = objectValue();
    else if (method == "tools/list") result = obj({{"tools", toolCatalog()}});
    else if (method == "tools/call") {
        if (!params.isObject() || !params.at("name").isString())
            return errorResponse(id, -32602, "Expected tool name");
        const auto arguments = params.contains("arguments") ? params.at("arguments") : objectValue();
        Json response;
        const bool ok = session.call(params.at("name").str, arguments, response, error);
        result = obj({{"isError", boolean(!ok)}, {"content", arr({obj({{"type", str("text")},
            {"text", str(ok ? io::writeJson(response, 0) : error)}})})}});
    } else return errorResponse(id, -32601, "Method not found");
    return io::writeJson(rpc(id, "result", std::move(result)), 0);
}
void serveMcp(Session& session, std::istream& input, std::ostream& output) {
    // Limit memory even if a client supplies a line without a newline.
    std::string line;
    bool oversized = false;
    auto reply = [&] {
        const auto response = oversized ? errorResponse({}, -32700, "Request too large") : handleMcpLine(session, line);
        if (!response.empty()) output << response << '\n' << std::flush;
        line.clear(); oversized = false;
    };
    for (char ch; input.get(ch);) {
        if (ch == '\n') reply();
        else if (line.size() < maxLine) line.push_back(ch);
        else oversized = true;
    }
    if (!line.empty() || oversized) reply();
}
} // namespace fuhgame::editor
