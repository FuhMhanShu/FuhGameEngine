#include <fuhgame/editor/session.hpp>
#include <fuhglgraphics/scene/node.hpp>
#include <filesystem>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;
namespace ed = fuhgame::editor;
using fuhglgraphics::io::Json;
using fuhglgraphics::io::parseJson;

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    struct Temp {
        fs::path path;
        ~Temp() { if (!path.empty()) { std::error_code ec; fs::remove_all(path, ec); } }
    } temporary;
    for (int i = 0; i < 100; ++i) {
        auto path = fs::temp_directory_path() / ("fuhgame-editor-test-" + std::to_string(i));
        if (fs::create_directory(path)) { temporary.path = path; break; }
    }
    if (temporary.path.empty()) return 1;
    fs::copy(argv[1], temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    ed::Session session;
    Json response;
    std::string error;
    auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << '\n';
        return ok;
    };
    if (!check(session.open(temporary.path, error), "Open fixture") ||
        !check(session.placements().size() == 3 && session.selection() == "beacon" && !session.dirty(), "Initial selection") ||
        !check(session.entityIds("beacon").size() == 2 && session.anchor("beacon")->translation.x == -2.f, "Native graph")) return 1;
    if (!check(session.console("level_select {\"id\":\"platform\"}", response, error), "Select") ||
        !check(session.selection() == "platform", "Shared selection")) return 1;
    const auto request = R"({"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"level_set_transform","arguments":{"id":"platform","translation":[3,1,2],"rotation-degrees":[0,45,0],"scale":[1,2,1]}}})";
    auto reply = ed::handleMcpLine(session, request);
    if (!check(parseJson(reply, response) && !response.at("result").at("isError").asBool(true), "MCP transform") ||
        !check(session.dirty() && session.canUndo() && session.anchor("platform")->translation.x == 3.f, "Native graph updated")) return 1;
    const auto* anchor = session.anchor("platform");
    if (!check(!session.console("level_set_transform {\"id\":\"platform\",\"translation\":[0,0,0],\"rotation-degrees\":[0,0,0],\"scale\":[0,1,1]}", response, error), "Reject invalid TRS") ||
        !check(session.anchor("platform") == anchor && session.dirty(), "Failed edit preserves graph") ||
        !check(!session.console("level_select {\"id\":\"beacon\",\"id\":\"platform\"}", response, error), "Reject duplicate keys") ||
        !check(!session.console("project_save {\"path\":\"../outside\"}", response, error), "No caller-supplied path") ||
        !check(session.console("command_undo", response, error) && !session.dirty() && session.canRedo(), "Undo to saved state") ||
        !check(session.console("command_redo", response, error) && session.dirty(), "Redo") ||
        !check(session.console("project_save", response, error) && !session.dirty(), "Save explicitly")) return 1;
    ed::Session reopened;
    if (!check(reopened.open(temporary.path, error) && reopened.anchor("platform")->translation.x == 3.f, "Reload saved state") ||
        !check(ed::handleMcpLine(session, R"({"jsonrpc":"2.0","method":"tools/call","params":{"name":"command_undo"}})").empty() && !session.dirty(), "Notification does not mutate") ||
        !check(parseJson(ed::handleMcpLine(session, R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})"), response) && response.at("result").at("tools").size() == 10, "Tool discovery")) return 1;
    std::istringstream input(std::string(65537, 'x') + "\n" + R"({"jsonrpc":"2.0","id":2,"method":"ping"})" + "\n");
    std::ostringstream output;
    ed::serveMcp(session, input, output);
    if (!check(output.str().find("Request too large") != std::string::npos && output.str().find("\"id\":2") != std::string::npos, "Bounded stdio recovery")) return 1;
    // Transactions: a batch is one undo step; any invalid step changes nothing.
    const auto depth = session.history().depth();
    if (!check(session.console("level_select {\"id\":\"beacon\"}", response, error), "Select before batch") ||
        !check(session.console(R"(command_batch {"label":"Arrange","commands":[
            {"tool":"level_set_transform","arguments":{"id":"platform","translation":[4,0,0],"rotation-degrees":[0,0,0],"scale":[1,1,1]}},
            {"tool":"level_set_transform","arguments":{"id":"beacon","translation":[0,0,5],"rotation-degrees":[0,90,0],"scale":[2,2,2]}},
            {"tool":"level_set_transform","arguments":{"id":"platform","translation":[6,0,0],"rotation-degrees":[0,0,0],"scale":[1,1,1]}}]})", response, error), "Batch") ||
        !check(response.at("results").size() == 3 && session.history().depth() == depth + 1 && session.dirty(), "Batch is one history entry") ||
        !check(session.anchor("platform")->translation.x == 6.f && session.anchor("beacon")->translation.z == 5.f, "Batch applied")) return 1;
    anchor = session.anchor("platform");
    if (!check(!session.console(R"(command_batch {"commands":[
            {"tool":"level_set_transform","arguments":{"id":"platform","translation":[9,0,0],"rotation-degrees":[0,0,0],"scale":[1,1,1]}},
            {"tool":"level_set_transform","arguments":{"id":"missing","translation":[0,0,0],"rotation-degrees":[0,0,0],"scale":[1,1,1]}}]})", response, error) &&
               error.find("command_batch[1]") != std::string::npos, "Reject batch with invalid step") ||
        !check(session.anchor("platform") == anchor && session.history().depth() == depth + 1, "Failed batch changes nothing") ||
        !check(!session.console(R"(command_batch {"commands":[{"tool":"project_save"}]})", response, error), "Only edit tools in a batch") ||
        !check(!session.console(R"(command_batch {"commands":[]})", response, error), "Reject empty batch") ||
        !check(session.console("level_select {\"id\":\"platform\"}", response, error), "Select after batch") ||
        !check(session.console("command_undo", response, error) && !session.dirty() &&
               session.anchor("platform")->translation.x == 3.f && session.anchor("beacon")->translation.z == 0.f, "Undo whole batch") ||
        !check(session.selection() == "beacon" && response.at("selection").asString() == "beacon", "Undo restores selection") ||
        !check(session.console("command_redo", response, error) && session.anchor("beacon")->translation.z == 5.f, "Redo whole batch")) return 1;
    // Log and replay: the applied records rebuild the same document from disk.
    if (!check(session.console("command_history", response, error) && response.at("canUndo").asBool(false) &&
               response.at("log").size() >= 5 && response.at("replay").size() == session.history().depth(), "History tool")) return 1;
    const auto& lastLog = response.at("log")[response.at("log").size() - 1];
    if (!check(lastLog.at("command").asString() == "command_batch" && lastLog.at("action").asString() == "redo", "Logged redo")) return 1;
    Json expected, actual;
    ed::Session replay;
    // The untouched source project is the base the history started from.
    if (!check(session.console("level_list", expected, error) && replay.open(argv[1], error), "Open replay base")) return 1;
    const auto records = session.replayLog();
    for (std::size_t i = 0; i < records.size(); ++i)
        if (!check(replay.call(records[i].at("cmd").asString(), records[i].at("arguments"), response, error), "Replay record")) return 1;
    if (!check(replay.console("level_list", actual, error) &&
               fuhglgraphics::io::writeJson(actual.at("placements"), 0) == fuhglgraphics::io::writeJson(expected.at("placements"), 0), "Replay reproduces document")) return 1;
    // Bounded history: older entries drop, the newest stay undoable.
    for (int i = 0; i < 40; ++i) {
        const auto line = "level_set_transform {\"id\":\"platform\",\"translation\":[" + std::to_string(i) +
            ",0,0],\"rotation-degrees\":[0,0,0],\"scale\":[1,1,1]}";
        if (!check(replay.console(line, response, error), "History fill")) return 1;
    }
    if (!check(replay.history().depth() == ed::Session::historyLimit, "History limit") ||
        !check(replay.console("level_set_transform {\"id\":\"platform\",\"translation\":[39,0,0],\"rotation-degrees\":[0,0,0],\"scale\":[1,1,1]}", response, error) &&
               replay.history().depth() == ed::Session::historyLimit && !replay.canRedo(), "No-op edit adds no entry")) return 1;
    for (std::size_t i = 0; i < ed::Session::historyLimit; ++i)
        if (!check(replay.console("command_undo", response, error), "Undo bounded history")) return 1;
    if (!check(!replay.canUndo() && replay.anchor("platform")->translation.x == 7.f, "Oldest kept state")) return 1;
    // A native generator's output is never edited in place. The command
    // creates a persisted hybrid replacement and undo restores procedural mode.
    auto procedural = reopened.level();
    procedural.mode = fuhgame::project::LevelMode::Procedural;
    procedural.authored.clear();
    Json parameters; parameters.type = Json::Type::Object;
    procedural.generator = fuhgame::project::LevelGeneratorSpec{"test-generator",1,7,parameters};
    fuhgame::project::LevelGenerators generators;
    if (!check(generators.add("test-generator",1,[](const auto&, auto& output, std::string&) {
        fuhgame::project::LevelPlacement generated;
        generated.id = "generated"; generated.prefabAssetId = "marker";
        output.push_back(generated); return true;
    },error), "Register native generator") ||
        !check(fuhgame::project::saveLevel(temporary.path,reopened.manifest().startLevel,procedural,reopened.manifest(),error), "Write procedural fixture") ||
        !check(reopened.open(temporary.path,error,generators), "Open procedural fixture") ||
        !check(reopened.console(R"(level_set_transform {"id":"generated","translation":[2,0,0],"rotation-degrees":[0,0,0],"scale":[1,1,1]})",response,error), "Generated transform") ||
        !check(reopened.level().mode == fuhgame::project::LevelMode::Hybrid && reopened.level().overrides.size() == 1 &&
               reopened.anchor("generated")->translation.x == 2.f, "Hybrid override") ||
        !check(reopened.console("command_undo",response,error) && reopened.level().mode == fuhgame::project::LevelMode::Procedural &&
               reopened.level().overrides.empty() && reopened.anchor("generated")->translation.x == 0.f && !reopened.dirty(), "Undo generated override")) return 1;
    std::cout << "Editor session: validated shared command, rollback, undo/redo, transactions, history log, replay, save/reload and MCP transport\n";
}
