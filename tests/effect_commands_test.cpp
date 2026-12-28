#include <fuhgame/editor/session.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>

using namespace fuhgame;
using fuhglgraphics::io::Json;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const auto root = std::filesystem::path(argv[1]);
    const auto readLevel = [&] {
        std::ifstream input(root / "levels/workshop.json", std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input), {});
    };
    const auto authored = readLevel();
    editor::Session session;
    Json reply;
    std::string error;
    if (!session.open(root, error)) { std::cerr << error << '\n'; return 1; }
    const auto historySize = session.replayLog().size();
    const auto call = [&](const std::string& command) { return session.console(command, reply, error); };
    const auto startViaMcp = [&] {
        Json rpc;
        return fuhglgraphics::io::parseJson(editor::handleMcpLine(session,
            R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"game_effect_start","arguments":{"asset":"magic","position":[0,1,0]}}})"), rpc) &&
            !rpc.at("result").at("isError").asBool(true) &&
            fuhglgraphics::io::parseJson(rpc.at("result").at("content")[0].at("text").str, reply);
    };
    const auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << '\n';
        return ok;
    };
    if (!check(!call(R"(game_effect_start {"asset":"embers","position":[0,1,0]})"), "No effect outside play") ||
        !check(call("game_play") && call(R"(game_pause {"paused":true})"), "Start paused") ||
        !check(!call(R"(game_effect_start {"asset":"missing","position":[0,1,0]})") &&
               !call(R"(game_effect_start {"asset":"embers","position":[0,1,10000000]})"), "Reject invalid effect arguments") ||
        !check(call(R"(game_effect_start {"asset":"embers","position":[0,1,0]})"), "Start effect")) return 1;
    const auto handle = reply.at("effectHandle");
    const auto slot = std::to_string(int(handle.at("slot").number));
    const auto generation = handle.at("generation").str;
    const auto arguments = "\"slot\":" + slot + ",\"generation\":\"" + generation + "\"";
    if (!check(reply.at("effectsActive").number == 1 &&
               call("game_effect_move {" + arguments + ",\"position\":[2,1,-1]}") &&
               call(R"(game_step {"ticks":10})"), "Move and single-step") ||
        !check(session.play().effects()->activeCount() == 1, "Logical effect survives pause") ||
        !check(call("game_effect_stop {" + arguments + "}") && reply.at("effectsActive").number == 0, "Stop effect") ||
        !check(startViaMcp() &&
               reply.at("effectHandle").at("generation").str != generation &&
               !call("game_effect_stop {" + arguments + "}"), "Reject stale generation") ||
        !check(call("game_stop") && reply.at("effectsActive").number == 0 &&
               !session.dirty() && session.replayLog().size() == historySize && readLevel() == authored,
               "Stop leaves document and history unchanged")) return 1;
    // Authoring tests use a disposable real project; never write to examples.
    namespace fs = std::filesystem;
    const auto temp = fs::temp_directory_path() / ("fuhgame-effect-draft-" + std::to_string(std::random_device{}()));
    std::error_code ec;
    if (!fs::create_directory(temp, ec)) return 1;
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ignored; fs::remove_all(path, ignored); } } cleanup{temp};
    const auto copy = temp / "game";
    fs::copy(root, copy, fs::copy_options::recursive, ec);
    if (ec) { std::cerr << ec.message() << '\n'; return 1; }
    const auto recipePath = copy / "effects/embers.vfx.json";
    const auto read = [](const fs::path& path) {
        std::ifstream input(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input), {});
    };
    const auto before = read(recipePath), manifestBefore = read(copy / "project.json");
    if (!check(session.open(copy, error) && !before.empty() &&
               call(R"(effect_open {"asset":"embers"})") && !session.dirty(), "Open recipe without editing")) return 1;
    const auto originalDefinition = fuhglgraphics::io::writeJson(reply.at("definition"), 0);
    // Preview uses the unsaved draft, not the on-disk catalog or gameplay.
    Json previewRpc;
    if (!check(fuhglgraphics::io::parseJson(editor::handleMcpLine(session,
        R"({"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"effect_preview_start","arguments":{}}})"),previewRpc) &&
        !previewRpc.at("result").at("isError").asBool(true) && session.effectPreview().open() &&
        !session.play().running(), "MCP preview starts in isolation") ||
        !check(!call(R"(effect_preview_pause {"paused":1})") && !call(R"(effect_preview_step {"ticks":1})") &&
               call(R"(effect_preview_pause {"paused":true})") &&
               !call(R"(effect_preview_step {"ticks":601})") && call(R"(effect_preview_step {"ticks":15})") &&
               reply.at("elapsed").number > 0 && reply.at("paused").asBool(), "Validated preview ticks") ||
        !check(call(R"(effect_patch_layer {"layer":"sparks","changes":{"color":[0.12,1,0.12,0.65]}})") &&
               session.effectPreview().elapsed() == 0 && session.effectPreview().paused() &&
               session.dirty() && read(recipePath) == before, "Unsaved change restarts paused preview") ||
        !check(call(R"(effect_preview_step {"ticks":15})") &&
               !call(R"(effect_patch_layer {"layer":"sparks","changes":{"size":0}})") &&
               session.effectPreview().elapsed() > 0 && call("effect_undo") &&
               session.effectPreview().elapsed() == 0 && !session.dirty(), "Invalid edit keeps preview; undo replays") ||
        !check(call("effect_redo") && session.dirty() && session.effectPreview().paused() &&
               call("effect_undo") && !session.dirty() && call("game_play") &&
               !session.effectPreview().open() && !call("effect_preview_start") && call("game_stop"),
               "Play and preview cannot share the presentation sink simultaneously") ||
        !check(call("effect_preview_start") && call("effect_preview_stop") &&
               !session.effectPreview().open() && call("effect_preview_start") &&
               call(R"(effect_close {"discard":false})") && !session.effectPreview().open() &&
               read(recipePath) == before && read(copy/"project.json") == manifestBefore &&
               read(copy/"levels/workshop.json") == authored && session.replayLog().empty() &&
               call(R"(effect_open {"asset":"embers"})"), "Preview cleanup and unchanged project")) return 1;

    // Actual session preview exercises exclusive layer windows and a one-shot
    // end using the same clock as Player; no file changes before explicit save.
    Json timelineRpc, seekRpc;
    if (!check(!call(R"(effect_set_timeline {"duration":4,"loop":false})") && !session.dirty(),
               "Reject shortening outside existing windows") ||
        !check(fuhglgraphics::io::parseJson(editor::handleMcpLine(session,
        R"({"jsonrpc":"2.0","id":10,"method":"tools/call","params":{"name":"effect_set_timeline","arguments":{"duration":10,"loop":false}}})"),timelineRpc) &&
               !timelineRpc.at("result").at("isError").asBool(true), "MCP changes timing") ||
        !check(call(R"(effect_patch_layer {"layer":"sparks","changes":{"start":2,"end":4}})") &&
               call(R"(effect_patch_layer {"layer":"glow","changes":{"start":0,"end":1}})") &&
               call("effect_preview_start") && call(R"(effect_preview_pause {"paused":true})") &&
               reply.at("layers").size() == 1 && reply.at("layers")[0].at("id").str == "glow",
               "Only first phase active at zero") ||
        !check(call(R"(effect_preview_step {"ticks":90})") && reply.at("layers").size() == 0 &&
               call(R"(effect_preview_step {"ticks":60})") && reply.at("layers").size() == 1 &&
               reply.at("layers")[0].at("id").str == "sparks", "Gap then delayed particles") ||
        !check(call(R"(effect_preview_step {"ticks":600})") && reply.at("open").asBool() &&
               !reply.at("active").asBool() && reply.at("layers").size() == 0,
               "Completed one-shot remains open without active layers") ||
        !check(call(R"(effect_preview_seek {"seconds":2.5})") && reply.at("seeking").asBool() &&
               reply.at("paused").asBool() && !call(R"(effect_preview_seek {"seconds":11})") &&
               !call(R"(effect_preview_seek {"seconds":0,"extra":true})") &&
               call(R"(effect_preview_step {"ticks":600})") && !reply.at("seeking").asBool() &&
               reply.at("layers").size() == 1 && reply.at("layers")[0].at("id").str == "sparks",
               "Seek backwards from expired preview, no overshoot") ||
        !check(fuhglgraphics::io::parseJson(editor::handleMcpLine(session,
        R"({"jsonrpc":"2.0","id":11,"method":"tools/call","params":{"name":"effect_preview_seek","arguments":{"seconds":0.5}}})"),seekRpc) &&
               !seekRpc.at("result").at("isError").asBool(true) &&
               call(R"(effect_preview_step {"ticks":600})") && !reply.at("seeking").asBool() &&
               reply.at("layers").size() == 1 && reply.at("layers")[0].at("id").str == "glow",
               "Seek earlier phase via shared session") ||
        !check(call("effect_preview_stop") && call("effect_undo") && call("effect_undo") && call("effect_undo") &&
               fuhglgraphics::io::writeJson(reply.at("definition"),0) == originalDefinition &&
               !session.dirty() && read(recipePath) == before && read(copy/"project.json") == manifestBefore &&
               read(copy/"levels/workshop.json") == authored, "Undo timing without project mutations")) return 1;

    Json structuralRpc;
    if (!check(fuhglgraphics::io::parseJson(editor::handleMcpLine(session,
        R"({"jsonrpc":"2.0","id":8,"method":"tools/call","params":{"name":"effect_add_layer","arguments":{"id":"extra","kind":"particles"}}})"), structuralRpc) &&
        !structuralRpc.at("result").at("isError").asBool(true), "MCP appends layer") ||
        !check(call(R"(effect_move_layer {"layer":"extra","index":0})") &&
            reply.at("definition").at("layers")[0].at("id").str == "extra", "Console moves MCP layer") ||
        !check(call(R"(effect_remove_layer {"layer":"extra"})") &&
            fuhglgraphics::io::writeJson(reply.at("definition"),0) == originalDefinition &&
            read(recipePath) == before && !session.dirty(), "Remove layer without changing disk") ||
        !check(call("effect_undo") && session.dirty() && call("effect_redo") && !session.dirty(),
            "Structure undo/redo uses the same draft")) return 1;
    if (!check(fuhglgraphics::io::parseJson(editor::handleMcpLine(session,
        R"({"jsonrpc":"2.0","id":12,"method":"tools/call","params":{"name":"effect_add_layer","arguments":{"id":"beam","kind":"trail"}}})"), structuralRpc) &&
        !structuralRpc.at("result").at("isError").asBool(true), "MCP appends visible trail") ||
        !check(call("effect_undo") && !session.dirty() && call("effect_redo") &&
            reply.at("definition").at("layers")[2].at("ribbon").at("points").size() == 2 &&
            call("effect_undo") && !session.dirty() && read(recipePath) == before,
            "Trail creation is one reversible draft edit")) return 1;
    if (!check(call(R"(effect_patch_layer {"layer":"sparks","changes":{"color":[0.12,1,0.12,0.65],"size":1.75,"emitter":{"rate":150}}})") &&
               session.dirty() && read(recipePath) == before && reply.at("canUndo").asBool(false),
               "Patch is validated and transient") ||
        !check(!call(R"(effect_patch_layer {"layer":"sparks","changes":{"size":0}})") &&
               !call(R"(effect_patch_layer {"layer":"sparks","changes":{"asset":"missing"}})") &&
               !call(R"(effect_patch_layer {"layer":"sparks","changes":{"id":"renamed"}})") &&
               !call(R"(effect_patch_layer {"layer":"sparks","changes":{"emitter":{"rate":1,"unknown":true}}})") &&
               !call("project_save") && !call(R"(effect_close {"discard":false})") &&
               !call(R"(effect_open {"asset":"magic"})") && !session.open(root, error) &&
               read(recipePath) == before, "Reject bad edits and implicit draft loss")) return 1;
    if (!check(call("effect_undo") && !session.dirty() &&
               fuhglgraphics::io::writeJson(reply.at("definition"), 0) == originalDefinition &&
               reply.at("canRedo").asBool(false), "Undo restores original") ||
        !check(call("effect_redo") && session.dirty() && read(recipePath) == before, "Redo is transient")) return 1;
    Json rpc;
    if (!check(fuhglgraphics::io::parseJson(editor::handleMcpLine(session,
        R"({"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"effect_patch_layer","arguments":{"layer":"glow","changes":{"color":[0.1,1,0.2,1]}}}})"), rpc) &&
        !rpc.at("result").at("isError").asBool(true), "MCP uses the same draft")) return 1;
    if (!check(call("effect_inspect"), "Read edited draft")) return 1;
    auto entire = reply.at("definition");
    entire.obj["name"].str = "Green sparks";
    Json request; request.type = Json::Type::Object; request.obj["definition"] = entire;
    if (!check(session.call("effect_replace", request, reply, error), "Expert recipe replacement") ||
        !check(call("effect_save") && !session.dirty() && read(recipePath) != before &&
               read(copy / "project.json") == manifestBefore && read(copy / "levels/workshop.json") == authored &&
               session.replayLog().empty(), "Explicit save only writes the recipe")) return 1;
    const auto saved = read(recipePath);
    if (!check(call(R"(effect_close {"discard":false})") && call(R"(effect_open {"asset":"embers"})") &&
               reply.at("definition").at("name").str == "Green sparks" && !reply.at("canUndo").asBool(true),
               "Reopen saved recipe") ||
        !check(call(R"(effect_patch_layer {"layer":"sparks","changes":{"size":2}})"), "Edit again")) return 1;
    { std::ofstream out(recipePath, std::ios::binary | std::ios::app); out << '\n'; }
    if (!check(!call("effect_save") && read(recipePath) == saved + "\n" && session.dirty(),
               "Refuse external file change") ||
        !check(call(R"(effect_close {"discard":true})") && !session.dirty(), "Explicit discard")) return 1;
    // Template creation stages an undoable asset registration, not a level edit.
    const auto create = R"(effect_create {"id":"my-fire","name":"My fire","template":"fire"})";
    const auto newFile = copy / "effects/my-fire.vfx.json";
    const auto preCreateManifest = read(copy / "project.json");
    if (!check(!call(R"(effect_create {"id":"embers","name":"Collision","template":"fire"})") &&
               !call(R"(effect_create {"id":"../escape","name":"Bad","template":"sparks"})") &&
               call(create) && session.dirty() && read(copy/"project.json") == preCreateManifest &&
               !read(newFile).empty() && !call(R"(effect_open {"asset":"my-fire"})"),
               "Stage new effect; reject duplicates and unpersisted opening")) return 1;
    const auto newBytes = read(newFile);
    if (!check(call("command_undo") && !session.dirty() && read(newFile) == newBytes &&
               call("command_redo") && session.dirty() && call("project_save") &&
               !session.dirty() && read(copy/"levels/workshop.json") == authored &&
               call(R"(effect_open {"asset":"my-fire"})") && reply.at("definition").at("loop").asBool(),
               "Undo/redo registration, save only manifest, open persisted recipe")) return 1;
    if (!check(call(R"(effect_patch_layer {"layer":"flame","changes":{"size":2}})") &&
               !call("command_undo") && session.dirty() &&
               call(R"(effect_close {"discard":true})") &&
               call("command_undo") && call("command_redo") && !session.dirty(),
               "Dirty draft protects registration from undo; retry after discard")) return 1;
    // The MCP route uses the same validated staging command.
    if (!check(fuhglgraphics::io::parseJson(editor::handleMcpLine(session,
        R"({"jsonrpc":"2.0","id":11,"method":"tools/call","params":{"name":"effect_create","arguments":{"id":"my-sparks","name":"My sparks","template":"sparks"}}})"),rpc) &&
        !rpc.at("result").at("isError").asBool(true), "Create sparks through MCP")) return 1;
    // Reject an independent valid manifest change rather than overwriting it.
    auto disk = session.manifest();
    disk.assets.pop_back(); disk.name = "Changed elsewhere";
    if (!check(project::saveManifest(copy,disk,error) && !call("project_save") &&
               read(copy/"project.json").find("Changed elsewhere") != std::string::npos,
               "Registration save rejects external manifest change")) return 1;
    // Restore exact previous on-disk manifest to complete the staged save.
    disk.name = session.manifest().name;
    if (!check(project::saveManifest(copy,disk,error) && call("project_save") && !session.dirty() &&
               session.open(copy,error) && call("game_play") &&
               call(R"(game_effect_start {"asset":"my-fire","position":[0,1,0]})") &&
               call(R"(game_effect_start {"asset":"my-sparks","position":[2,1,0]})") &&
               reply.at("effectsActive").number == 2 && call("game_stop") &&
               read(copy/"levels/workshop.json") == authored,
               "Reload both registered recipes and play them without level changes")) return 1;
    std::cout << "Effect console/MCP operations and transactional authoring passed\n";
}
