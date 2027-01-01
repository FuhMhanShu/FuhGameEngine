// QE-11 to QE-14 without a window: building quests from guided edits, forms,
// layout, the simulator and the search for all ways through a quest.
#include <fuhgame/editor/session.hpp>

#include <filesystem>
#include <iostream>
#include <random>

using namespace fuhgame;
using fuhglgraphics::io::Json;
namespace fs = std::filesystem;

namespace {
std::string error;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << " (" << error << ")\n"; return 1; } } while (false)

Json parse(const std::string& text) { Json value; std::string why; if (!fuhglgraphics::io::parseJson(text, value, &why)) std::cerr << why << ": " << text << '\n'; return value; }
std::string write(const Json& value) { return fuhglgraphics::io::writeJson(value, 0); }

struct Editor {
    editor::Session session;
    Json reply;
    bool call(const std::string& tool, const std::string& args = "{}") { return session.call(tool, parse(args), reply, error); }
    bool op(const std::string& operation) { return call("quest_batch", R"({"operations":[)" + operation + "]}"); }
    bool set(const std::string& node, const std::string& path, const std::string& value) {
        Json text; text.type = Json::Type::String; text.str = value;
        return op(R"({"op":"field_set","node":")" + node + R"(","path":")" + path + R"(","value":)" + write(text) + "}");
    }
    Json graph() { Json out; std::string why; session.call("quest_inspect", parse("{}"), out, why); return out.at("definition"); }
    std::string last() { const auto now = graph(); return now.at("nodes").arr.back().at("id").str; }
    std::string edgeFrom(const std::string& node, const std::string& port) {
        const auto now = graph();
        for (const auto& edge : now.at("edges").arr)
            if (edge.at("from").at("node").str == node && edge.at("from").at("port").str == port) return edge.at("id").str;
        return {};
    }
    std::string leads(const std::string& node, const std::string& port) {
        const auto now = graph();
        for (const auto& edge : now.at("edges").arr)
            if (edge.at("from").at("node").str == node && edge.at("from").at("port").str == port) return edge.at("to").at("node").str;
        return {};
    }
};
} // namespace

int main(int argc, char** argv) {
    const fs::path source = argc > 1 ? argv[1] : "examples/ferry_market";
    const auto root = fs::temp_directory_path() / ("fuhgame-quest-editor-" + std::to_string(std::random_device{}()));
    fs::copy(source, root, fs::copy_options::recursive);
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ignored; fs::remove_all(path, ignored); } } cleanup{root};
    Editor ed;
    CHECK(ed.session.open(root, error));
    CHECK(ed.call("quest_create", R"({"id":"errand"})") && ed.call("project_save") && ed.call("quest_open", R"({"asset":"errand"})"));

    // Start -> line -> choice -> action -> end, only with guided operations.
    CHECK(ed.op(R"({"op":"node_insert","edge":"next","kind":"line"})") && ed.last() == "line");
    CHECK(ed.op(R"({"op":"node_insert","edge":")" + ed.edgeFrom("line", "next") + R"(","kind":"choice"})") && ed.leads("choice", "yes") == "complete" && ed.leads("choice", "no") == "complete");
    CHECK(ed.call("quest_validate") && ed.reply.at("warnings").arr.size() == 1 && ed.reply.at("warnings").arr[0].at("node").str == "choice"); // both answers do the same
    CHECK(ed.op(R"({"op":"node_insert","edge":")" + ed.edgeFrom("choice", "yes") + R"(","kind":"action"})"));
    CHECK(ed.op(R"({"op":"node_insert","edge":")" + ed.edgeFrom("choice", "no") + R"(","kind":"fail"})") && ed.leads("choice", "no") == "fail");
    CHECK(ed.op(R"({"op":"connect","edge":")" + ed.edgeFrom("action", "error") + R"(","target":"fail"})"));
    CHECK(ed.set("action", "argument.id", "coin") && ed.set("action", "argument.value", "3"));
    CHECK(ed.set("choice", "config.options.0.id", "accept") && ed.leads("choice", "accept") == "action" && ed.leads("choice", "yes").empty());
    CHECK(ed.set("line", "id", "hello") && ed.leads("start", "next") == "hello");
    CHECK(ed.op(R"({"op":"entry_add","node":"choice","path":"config.options"})") && ed.leads("choice", "answer") == "action");
    CHECK(ed.op(R"({"op":"entry_remove","node":"choice","path":"config.options.2.id"})") && ed.leads("choice", "answer").empty());
    CHECK(ed.op(R"({"op":"entry_add","node":"start","path":"quest.parameters"})") && ed.set("start", "quest.parameters.0.id", "pay") && ed.set("start", "quest.parameters.0.type", "integer") &&
          ed.set("start", "quest.parameters.0.default", "4") && ed.set("action", "argument.value", "parameter:pay"));
    CHECK(!ed.set("action", "argument.value", "parameter:nobody") && !ed.set("action", "argument.value", "true")); // wrong: nothing changes
    CHECK(ed.op(R"({"op":"entry_add","node":"start","path":"quest.triggers"})") && ed.set("start", "quest.triggers.0.where.level", "market") && ed.set("start", "quest.triggers.0.once", ""));
    CHECK(ed.graph().at("triggers").arr[0].at("once").isBool() && !ed.graph().at("triggers").arr[0].at("once").boolean);
    CHECK(ed.op(R"({"op":"layout_set","places":{"hello":[3,4],"gone":[1,1]}})") && ed.graph().at("layout").size() == 1);
    CHECK(ed.call("quest_layout") && ed.reply.at("hello").arr[0].number == 3);
    for (int i = 0; i < 3; ++i) CHECK(ed.call("quest_undo"));
    for (int i = 0; i < 3; ++i) CHECK(ed.call("quest_redo"));
    const auto built = write(ed.graph());
    CHECK(ed.call("quest_save") && ed.call("quest_close", R"({"discard":false})") && ed.call("quest_open", R"({"asset":"errand"})") && write(ed.graph()) == built);

    // Every kind can be inserted, shows a form whose values can be set again
    // without a change, and can be taken out again.
    CHECK(ed.op(R"({"op":"entry_add","node":"start","path":"quest.locals"})") && ed.op(R"({"op":"entry_add","node":"start","path":"quest.events"})"));
    for (const auto& descriptor : project::questNodeDescriptors()) {
        if (descriptor.kind == "start" || descriptor.kind == "join") continue;
        const auto before = write(ed.graph());
        if (!ed.op(R"({"op":"node_insert","edge":")" + ed.edgeFrom("start", "next") + R"(","kind":")" + descriptor.kind + "\"}")) { std::cerr << descriptor.kind << ": " << error << '\n'; return 1; }
        std::string id = ed.leads("start", "next");
        CHECK(ed.call("quest_form", R"({"node":")" + id + "\"}") && !ed.reply.arr.empty());
        const auto rows = ed.reply;
        const auto now = write(ed.graph());
        for (const auto& row : rows.arr) {
            if (row.at("kind").str == "header" || row.at("kind").str == "condition" || (row.at("value").str.empty() && row.at("required").boolean)) continue;
            if (!ed.set(id, row.at("path").str, row.at("value").str) || write(ed.graph()) != now) { std::cerr << descriptor.kind << "." << row.at("path").str << " = '" << row.at("value").str << "': " << error << '\n'; return 1; }
        }
        if (descriptor.kind != "complete" && descriptor.kind != "fail" && descriptor.kind != "cancel")
            if (!ed.op(R"({"op":"node_delete","id":")" + id + "\"}") || write(ed.graph()) != before) { std::cerr << "delete " << descriptor.kind << ": " << error << '\n'; return 1; }
        if (write(ed.graph()) != before) CHECK(ed.call("quest_undo") && write(ed.graph()) == before);
    }
    CHECK(ed.call("quest_close", R"({"discard":true})"));

    // Nothing overlaps in the picture of the example, and it reads from left to right.
    CHECK(ed.call("quest_open", R"({"asset":"ferry"})") && ed.call("quest_layout"));
    const auto places = ed.reply;
    for (const auto& [a, at] : places.obj) for (const auto& [b, other] : places.obj)
        if (a < b) CHECK(std::abs(at.arr[0].number - other.arr[0].number) > 4.5 || std::abs(at.arr[1].number - other.arr[1].number) >= 1.7);
    CHECK(places.at("start").arr[0].number < places.at("greet").arr[0].number && places.at("greet").arr[0].number < places.at("ask").arr[0].number);

    // A text key is offered, and one that a language lacks is named.
    CHECK(ed.call("quest_form", R"({"node":"greet"})") && write(ed.reply).find("\"ferry.pay\"") != std::string::npos);
    CHECK(ed.set("greet", "config.text", "ferry.nope") && ed.call("quest_validate") && write(ed.reply).find("Der Text ferry.nope fehlt in der Sprache en") != std::string::npos);
    CHECK(ed.set("greet", "config.text", "Hallo.") && ed.call("quest_validate") && write(ed.reply).find("fehlt") == std::string::npos);
    CHECK(ed.call("quest_close", R"({"discard":true})") && ed.call("quest_open", R"({"asset":"ferry"})"));

    // The same conversation in the simulator, unsaved and without a game.
    CHECK(!ed.call("quest_sim", R"({"do":"step"})") && ed.call("quest_sim", R"({"do":"open"})") && ed.call("quest_sim", R"({"do":"start","quest":"ferry"})"));
    CHECK(ed.reply.at("offers").arr.size() == 1 && ed.reply.at("offers").arr[0].at("node").str == "greet");
    CHECK(ed.reply.at("offers").arr[0].at("text").str.find("kostet 2 Münzen") != std::string::npos);
    CHECK(ed.call("quest_sim", R"({"do":"decide","option":""})") && ed.call("quest_sim", R"({"do":"step","ticks":5})"));
    CHECK(!ed.reply.at("offers").arr[0].at("options").arr[0].at("available").boolean);
    CHECK(ed.call("quest_sim", R"({"do":"break","nodes":["ferry/found"]})") && ed.call("quest_sim", R"({"do":"decide","option":"search"})"));
    CHECK(ed.call("quest_sim", R"({"do":"event","event":"engine.zone.entered","payload":{"level":"market","placement":"purse"}})") && ed.reply.at("stoppedAt").str == "ferry/found");
    CHECK(ed.reply.at("facts").at("legacy/item/coin").str == "2" && ed.reply.at("actions").arr.size() == 1);
    const auto tick = ed.reply.at("tick").str;
    CHECK(ed.call("quest_sim", R"({"do":"step","ticks":200})") && ed.reply.at("offers").arr[0].at("options").arr[0].at("available").boolean);
    const auto later = write(ed.reply.at("offers")) + write(ed.reply.at("facts")) + write(ed.reply.at("instances"));
    CHECK(ed.call("quest_sim", R"({"do":"rewind","ticks":200})") && ed.reply.at("tick").str == tick);
    CHECK(ed.call("quest_sim", R"({"do":"step","ticks":200})") && later == write(ed.reply.at("offers")) + write(ed.reply.at("facts")) + write(ed.reply.at("instances")));
    CHECK(ed.call("quest_sim", R"({"do":"outcome","action":"engine.legacy.item.take","outcome":"rejected"})") && ed.call("quest_sim", R"({"do":"decide","option":"pay"})") && ed.call("quest_sim", R"({"do":"step","ticks":3})"));
    CHECK(ed.reply.at("offers").arr[0].at("node").str == "ask"); // refused money: asked again
    CHECK(ed.call("quest_sim", R"({"do":"outcome","action":"engine.legacy.item.take","outcome":"applied"})"));
    CHECK(ed.call("quest_sim", R"({"do":"explore","quest":"ferry"})") && ed.reply.at("unvisited").arr.empty());
    std::set<std::string> ends;
    for (const auto& path : ed.reply.at("paths").arr) ends.insert(path.at("end").str);
    CHECK(ends.count("completed") && ends.count("failed") && ed.reply.at("complete").boolean && ed.reply.at("unvisited").arr.empty());
    CHECK(ed.call("quest_sim", R"({"do":"show"})") && ed.reply.at("offers").arr[0].at("node").str == "ask"); // exploring changed nothing
    CHECK(!ed.session.dirty());

    // The running game answers to the same commands.
    CHECK(!ed.call("game_quests") && ed.call("game_play") && ed.call("game_step", R"({"ticks":3})") && ed.call("game_quests"));
    // Both start by themselves: the example and the quest built above.
    CHECK(ed.reply.at("offers").arr.size() == 2 && ed.call("game_quests", R"({"do":"decide","option":""})"));
    CHECK(ed.call("game_save", R"({"slot":"quest-editor-test"})") && ed.call("game_load", R"({"slot":"quest-editor-test"})") && ed.call("game_quests") && ed.reply.at("instances").arr.size() == 2);
    CHECK(ed.call("game_stop"));
    std::cout << "quest editor: guided edits, forms, layout, simulator and search OK\n";
    return 0;
}
