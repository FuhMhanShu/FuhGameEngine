#include <fuhgame/editor/session.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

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
    std::cout << "Effect console/MCP operations passed\n";
}
