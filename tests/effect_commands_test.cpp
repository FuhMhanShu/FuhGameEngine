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
    std::cout << "Effect console/MCP operations and transactional authoring passed\n";
}
