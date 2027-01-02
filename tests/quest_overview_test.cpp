// QE-12: templates, global rules and the ties between the quests of a game.
#include <fuhgame/editor/quest_overview.hpp>
#include <fuhgame/editor/session.hpp>

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <random>

using namespace fuhgame;
using fuhglgraphics::io::Json;
namespace fs = std::filesystem;

namespace {
int failures = 0;
std::string error;
#define CHECK(condition) do { if (!(condition)) { ++failures; std::cerr << __LINE__ << ": " << #condition << " (" << error << ")\n"; } } while (false)
bool has(const Json& list, const char* key, const std::string& value) {
    return std::any_of(list.arr.begin(), list.arr.end(), [&](const Json& item) { return item.at(key).str == value; });
}
} // namespace

int main(int argc, char** argv) {
    const fs::path source = argc > 1 ? argv[1] : "examples/ferry_market";
    const auto root = fs::temp_directory_path() / ("fuhgame-quest-overview-" + std::to_string(std::random_device{}()));
    fs::copy(source, root, fs::copy_options::recursive);
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ignored; fs::remove_all(path, ignored); } } cleanup{root};
    editor::Session session;
    Json reply;
    const auto call = [&](const std::string& line) { return session.console(line, reply, error); };
    CHECK(session.open(root, error));

    // The example: the crossing later sets off the letter.
    CHECK(call("quest_overview"));
    CHECK(reply.at("rules").arr.size() >= 2 && has(reply.at("rules"), "quest", "ferry"));
    const auto tie = [&](const std::string& from, const std::string& to, const std::string& kind) {
        return std::any_of(reply.at("links").arr.begin(), reply.at("links").arr.end(), [&](const Json& link) {
            return link.at("from").str == from && link.at("to").str == to && link.at("kind").str == kind; });
    };
    CHECK(tie("ferry", "letter", "event"));
    CHECK(reply.at("picture").at("nodes").size() == reply.at("places").size());
    CHECK(reply.at("places").at("letter").arr[0].number > reply.at("places").at("ferry").arr[0].number);

    // Every template is a complete quest that the simulator can play to an end.
    CHECK(call("quest_templates") && has(reply.at("templates"), "id", "quest:ferry"));
    std::vector<std::string> choices;
    for (const auto& item : reply.at("templates").arr) choices.push_back(item.at("id").str);
    int n = 0;
    for (const auto& choice : choices) {
        const auto id = "new-" + std::to_string(++n);
        CHECK(call(R"(quest_create {"id":")" + id + R"(","template":")" + choice + "\"}") && call("project_save") && call(R"(quest_open {"asset":")" + id + "\"}"));
        CHECK(call("quest_validate"));
        if (choice.rfind("quest:", 0) == 0) continue; // a copy may need values from its starter
        CHECK(call(R"(quest_sim {"do":"open"})") && call(R"(quest_sim {"do":"fact","value":1,"fact":{"namespace":"legacy","query":"item","scope":{"kind":"game","id":"","level":"","placement":"","owner":""},"subject":"coin"}})") &&
              call(R"(quest_sim {"do":"explore","quest":")" + id + "\"}"));
        CHECK(std::any_of(reply.at("paths").arr.begin(), reply.at("paths").arr.end(), [](const Json& path) { return path.at("end").str == "completed"; }));
        CHECK(call(R"(quest_sim {"do":"close"})"));
    }
    CHECK(!call(R"(quest_create {"id":"x","template":"nothing"})") && !call(R"(quest_create {"id":"x","template":"talk","event":"engine.zone.entered"})") &&
          !call(R"(quest_create {"id":"x","once":false})") && !call(R"(quest_create {"id":"x","event":"engine.nothing"})"));
    CHECK(!fs::exists(root / "quests/x.quest.json"));

    // A rule is a small quest of its own.
    CHECK(call("quest_close {\"discard\":false}"));
    CHECK(call(R"(quest_create {"id":"gate-bell","event":"engine.zone.entered","action":"engine.legacy.variable.add","once":false})") && call("project_save") && call(R"(quest_open {"asset":"gate-bell"})"));
    CHECK(reply.at("definition").at("triggers").arr.size() == 1 && !reply.at("definition").at("triggers").arr[0].at("once").boolean);
    CHECK(call(R"(quest_batch {"operations":[{"op":"field_set","node":"action","path":"argument.id","value":"trust"},{"op":"field_set","node":"start","path":"quest.triggers.0.where.placement","value":"gate"}]})"));
    // Unsaved changes of the open quest count.
    CHECK(call("quest_overview"));
    CHECK(std::any_of(reply.at("rules").arr.begin(), reply.at("rules").arr.end(), [](const Json& rule) {
        return rule.at("text").str == "Wenn eine Zone betreten wird (placement = gate): gate-bell, immer wieder"; }));
    CHECK(std::any_of(reply.at("unstarted").arr.begin(), reply.at("unstarted").arr.end(), [](const Json& id) { return id.str == "new-1"; }));

    // All kinds of ties, also in a circle; what a quest does to itself is left out.
    editor::quests::Definitions quests;
    const auto add = [&](const std::string& id, const std::string& nodes, const std::string& triggers) {
        CHECK(fuhglgraphics::io::parseJson(R"({"id":")" + id + R"(","nodes":[)" + nodes + R"(],"edges":[],"triggers":[)" + triggers + "]}", quests[id], &error));
    };
    const std::string asks = R"({"id":"g","kind":"guard","condition":{"root":{"kind":"not","child":{"kind":"compare","left":{"fact":{"namespace":"legacy","query":"item","scope":{"kind":"game","level":""},"subject":"coin"}},"right":{"literal":1}}}}})";
    add("a", R"({"id":"s","kind":"subquest","config":{"quest":"b"}},{"id":"i","kind":"action","action":{"id":"engine.legacy.item.give","arguments":{"id":"coin","value":1}}})", "");
    add("b", asks, R"({"id":"t","event":{"id":"engine.quest.finished"},"where":{"quest":{"literal":"c"},"outcome":{"literal":"completed"}}})");
    add("c", R"({"id":"w","kind":"action","action":{"id":"engine.legacy.item.take","arguments":{"id":"coin","value":1}}},)" + asks, R"({"id":"t","condition":{"root":{"left":{"fact":{"namespace":"quest","query":"failed","subject":"b"}}}}})");
    const auto found = editor::quests::links(quests);
    using K = editor::quests::LinkKind;
    const std::vector<editor::quests::Link> expected{{"a", "b", "s", K::Subquest}, {"a", "b", "Gegenstand coin", K::Value}, {"a", "c", "Gegenstand coin", K::Value},
                                                     {"b", "c", "failed", K::State}, {"c", "b", "completed", K::Ending}, {"c", "b", "Gegenstand coin", K::Value}};
    CHECK(found == expected);
    CHECK(editor::quests::unstarted(quests) == std::vector<std::string>{"a"});
    CHECK(editor::quests::pictureLayout(editor::quests::picture(quests)).size() == 3);
    if (!failures) std::cout << "Quest overview passed\n";
    return failures ? 1 : 0;
}
