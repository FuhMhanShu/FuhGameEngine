// QE-05C.2 to QE-10: value sources, events, triggers, delayed consequences,
// dialogue, decisions, parallel branches, subquests, snapshot and migration.
#include <fuhgame/runtime/quest_runtime.hpp>

#include <algorithm>
#include <iostream>

using namespace fuhgame;
using fuhglgraphics::io::Json;
using runtime::QuestStatus;

namespace {

std::string error;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << " (" << error << ")\n"; return false; } } while (false)

Json json(const std::string& text) { Json value; std::string reason; if (!fuhglgraphics::io::parseJson(text, value, &reason)) std::cerr << reason << '\n'; return value; }
Json text(const std::string& value) { Json result; result.type = Json::Type::String; result.str = value; return result; }
Json number(double value) { Json result; result.type = Json::Type::Number; result.number = value; return result; }
std::string edge(const std::string& from, const std::string& port, const std::string& to) {
    return R"({"id":")" + from + "-" + port + R"(","from":{"node":")" + from + R"(","port":")" + port + R"("},"to":{"node":")" + to + R"(","port":"in"}})";
}
std::string document(const std::string& id, const std::string& nodes, const std::string& edges, const std::string& more = {}) {
    return R"({"formatVersion":1,"id":")" + id + R"(","revision":1,"nodes":[{"id":"start","kind":"start"},{"id":"done","kind":"complete"},)" +
        nodes + R"(],"edges":[)" + edges + "]" + more + "}";
}
bool load(const std::string& source, project::QuestCatalog& catalog) {
    project::QuestGraph graph, again;
    std::string encoded, first, second;
    if (!project::decodeQuestGraph(source, graph, error) || !project::encodeQuestGraph(graph, encoded, error) ||
        !project::decodeQuestGraph(encoded, again, error) || !project::questGraphFingerprint(graph, first, error) ||
        !project::questGraphFingerprint(again, second, error) || first != second) return false;
    catalog[graph.id] = std::move(graph);
    return true;
}
bool rejected(const std::string& source, const std::string& reason) {
    project::QuestGraph graph;
    std::string why;
    const bool valid = project::decodeQuestGraph(source, graph, why) && project::validateQuestExtensions(graph, {}, why);
    if (valid || why.find(reason) == std::string::npos) { error = "expected '" + reason + "', got '" + why + "'"; return false; }
    error.clear();
    return true;
}
bool saw(const runtime::QuestRuntime& run, const std::string& event) {
    return std::any_of(run.trace().begin(), run.trace().end(), [&](const auto& entry) { return entry.event == event; });
}
std::string state(const runtime::QuestRuntime& run) { return fuhglgraphics::io::writeJson(run.snapshot()); }

/// Save, load into a fresh runtime, go on in both: every tick must agree.
bool resumesAlike(runtime::QuestRuntime& run, const project::QuestCatalog& catalog, const runtime::ActionRegistry* actions,
                  const runtime::FactReader& facts, const runtime::ConditionTypeLookup& types, int ticks) {
    runtime::QuestRuntime other;
    CHECK(other.configure(catalog, error, std::nullopt, {}, {}, actions));
    CHECK(other.restore(json(state(run)), error) && state(other) == state(run));
    for (int i = 0; i < ticks; ++i) {
        CHECK(run.step({}, error, facts, types) && other.step({}, error, facts, types));
        CHECK(state(other) == state(run));
    }
    return true;
}

const std::string eventNodes = R"(
 {"id":"hear","kind":"wait-event","config":{"event":{"id":"engine.zone.entered","version":1},"where":{"placement":{"parameter":"place"}},"store":{"level":"level"},"timeoutTicks":5}},
 {"id":"count","kind":"assign","config":{"local":"visits","value":{"literal":2},"add":true}},
 {"id":"tell","kind":"emit-event","config":{"event":{"id":"project.bell","version":1},"payload":{"level":{"local":"level"},"times":{"local":"visits"}}}},
 {"id":"late","kind":"fail"})";
const std::string bell = R"(,"events":[{"id":"project.bell","version":1,"fields":{"level":"string","times":"integer"}}])";

bool events() {
    project::QuestCatalog catalog;
    CHECK(load(document("listen", eventNodes, edge("start", "next", "hear") + "," + edge("hear", "event", "count") + "," +
        edge("hear", "timeout", "late") + "," + edge("count", "next", "tell") + "," + edge("count", "error", "late") + "," +
        edge("tell", "next", "done") + "," + edge("tell", "error", "late"),
        R"(,"parameters":[{"id":"place","type":"string","default":"gate"}],"locals":[{"id":"level","type":"string","default":""},{"id":"visits","type":"integer","default":1}])" + bell), catalog));
    // A global rule is a graph with a trigger: it starts on the event of the other quest.
    CHECK(load(document("echo", R"({"id":"hold","kind":"wait-ticks","ticks":1})", edge("start", "next", "hold") + "," + edge("hold", "next", "done"),
        R"(,"parameters":[{"id":"where","type":"string"},{"id":"times","type":"number","default":0}],"triggers":[{"id":"ring","event":{"id":"project.bell","version":1},"where":{"times":{"literal":3}},"bindings":{"where":{"event":"level"},"times":{"event":"times"}},"once":false,"cooldownTicks":4}])" + bell), catalog));
    runtime::QuestRuntime run;
    CHECK(run.configure(catalog, error));
    std::uint64_t first = 0, second = 0;
    CHECK(run.start("listen", {}, first, error) && run.start("listen", {{"place", text("mill")}}, second, error));
    CHECK(run.step({}, error) && run.find(first)->status == QuestStatus::Waiting);
    CHECK(!run.post({"engine.zone.entered", 1, {{"level", text("adorf")}}}, error));        // incomplete payload
    CHECK(!run.post({"engine.zone.exploded", 1, {}}, error));                                // unknown event
    CHECK(run.post({"engine.zone.left", 1, {{"level", text("adorf")}, {"placement", text("gate")}}}, error) && run.pendingEvents() == 0);
    CHECK(run.post({"engine.zone.entered", 1, {{"level", text("adorf")}, {"placement", text("gate")}}}, error) && run.pendingEvents() == 1);
    CHECK(run.step({}, error));
    CHECK(run.find(first)->status == QuestStatus::Completed && run.find(first)->locals.at("visits").number == 3);
    CHECK(run.find(second)->status == QuestStatus::Waiting); // another place
    CHECK(run.history().count("echo") == 0 && run.pendingEvents() == 1); // causes its effect in the next tick, never recursively
    CHECK(run.step({}, error) && run.history().at("echo").started == 1);
    CHECK(run.find(3)->parameters.at("where").str == "adorf" && run.find(3)->parameters.at("times").number == 3);
    for (int i = 0; i < 4; ++i) CHECK(run.step({}, error));
    CHECK(run.find(second)->status == QuestStatus::Failed && run.find(3)->status == QuestStatus::Completed);
    return true;
}

bool consequences() {
    unsigned paid = 0, refused = 0;
    bool open = false;
    runtime::ActionRegistry actions;
    project::QuestNodeRegistry metadata;
    CHECK(actions.add(*metadata.actionSchemas().find("engine.legacy.item.give"), [&](const project::ActionArguments& arguments) {
        if (!open) { ++refused; return runtime::ActionResult{runtime::ActionOutcome::Rejected, "closed"}; }
        paid += unsigned(arguments.at("value").number);
        return runtime::ActionResult{runtime::ActionOutcome::Applied, {}};
    }, error));
    const std::string give = R"("action":{"id":"engine.legacy.item.give","version":1,"arguments":{"id":"coin"}},"bindings":{"value":{"local":"reward"}})";
    const std::string locals = R"(,"locals":[{"id":"reward","type":"integer","default":7}])";
    project::QuestCatalog catalog;
    CHECK(load(document("debt", R"({"id":"later","kind":"schedule","config":{"name":"payday","ticks":3,"retryTicks":2,"retries":5,)" + give + R"(}},{"id":"bad","kind":"fail"})",
        edge("start", "next", "later") + "," + edge("later", "next", "done") + "," + edge("later", "error", "bad"), locals), catalog));
    CHECK(load(document("timed", R"({"id":"rest","kind":"wait-time","config":{"seconds":0.5}},{"id":"now","kind":"action",)" + give + R"(},{"id":"bad","kind":"fail"})",
        edge("start", "next", "rest") + "," + edge("rest", "next", "now") + "," + edge("now", "applied", "done") + "," + edge("now", "rejected", "bad") + "," + edge("now", "error", "bad"), locals), catalog));
    runtime::QuestRuntime run;
    CHECK(run.configure(catalog, error, std::nullopt, metadata, {}, &actions));
    std::uint64_t id = 0;
    CHECK(run.start("debt", {}, id, error) && run.step({}, error));
    CHECK(run.find(id)->status == QuestStatus::Completed && run.jobs().size() == 1); // outlives its quest
    CHECK(run.discard(id, error));
    CHECK(resumesAlike(run, catalog, &actions, {}, {}, 2) && refused == 0 && paid == 0);
    CHECK(run.step({}, error) && refused == 1 && run.jobs().size() == 1);
    open = true;
    CHECK(run.step({}, error) && paid == 0 && run.step({}, error) && paid == 7 && run.jobs().empty());
    for (int i = 0; i < 20; ++i) CHECK(run.step({}, error));
    CHECK(paid == 7); // never twice
    CHECK(run.start("timed", {}, id, error));
    for (int i = 0; i < 5; ++i) CHECK(run.step({}, error, {}, {}, 0.1)); // entered in tick 1 of five
    CHECK(run.find(id)->status == QuestStatus::Waiting && run.step({}, error, {}, {}, 0.1) && run.find(id)->status == QuestStatus::Completed && paid == 14);
    return true;
}

const std::string brave = R"({"formatVersion":1,"root":{"kind":"compare","type":"boolean","operator":"eq","left":{"fact":{"namespace":"narrative","query":"boolean","scope":{"kind":"game","id":"","level":"","placement":"","owner":""},"subject":"brave"}},"right":{"literal":true}}})";

bool dialogue() {
    bool isBrave = false, readable = true;
    const runtime::FactReader facts = [&](const runtime::FactAddress&) {
        Json value; value.type = Json::Type::Bool; value.boolean = isBrave;
        return readable ? runtime::FactResult::known(value) : runtime::FactResult::missing(runtime::FactStatus::Unloaded);
    };
    const runtime::ConditionTypeLookup types = [](const runtime::FactAddress&) { return std::optional<project::QuestValueKind>{project::QuestValueKind::Boolean}; };
    project::QuestCatalog catalog;
    CHECK(load(document("talk", R"(
      {"id":"hello","kind":"line","config":{"speaker":"warden","text":"Halt, {name}!","arguments":{"name":{"parameter":"name"}}}},
      {"id":"ask","kind":"choice","config":{"strategy":"player","speaker":"warden","text":"What now?","options":[{"id":"fight","text":"Fight","condition":)" + brave + R"(},{"id":"leave","text":"Leave"}]}},
      {"id":"note","kind":"journal","config":{"entry":"gate","state":"active","title":"The gate","text":"{name} went.","arguments":{"name":{"parameter":"name"}}}},
      {"id":"won","kind":"journal","config":{"entry":"gate","state":"done"}})",
      edge("start", "next", "hello") + "," + edge("hello", "next", "ask") + "," + edge("ask", "fight", "won") + "," + edge("ask", "leave", "note") + "," +
      edge("note", "next", "ask") + "," + edge("won", "next", "done"), R"(,"parameters":[{"id":"name","type":"string"}])"), catalog));
    runtime::QuestRuntime run;
    CHECK(run.configure(catalog, error));
    std::uint64_t id = 0;
    CHECK(run.start("talk", {{"name", text("Rico")}}, id, error) && run.step({}, error, facts, types));
    CHECK(run.offers().size() == 1 && run.offers()[0].audience == "line" && run.offers()[0].speaker == "warden" && run.offers()[0].arguments.at("name").str == "Rico");
    auto offer = run.offers()[0];
    CHECK(!run.decide({id, "hello", offer.activation + 1, ""}, error) && !run.decide({id, "hello", offer.activation, "fight"}, error));
    CHECK(run.decide({id, "hello", offer.activation, ""}, error) && !run.decide({id, "hello", offer.activation, ""}, error));
    CHECK(run.step({}, error, facts, types) && run.offers().size() == 1 && run.offers()[0].options.size() == 2);
    offer = run.offers()[0];
    CHECK(!offer.options[0].available && offer.options[1].available);
    CHECK(run.decide({id, "ask", offer.activation, "fight"}, error)); // locked: refused when it counts
    CHECK(run.step({}, error, facts, types) && saw(run, "decision-rejected") && run.find(id)->activeNode == "ask");
    CHECK(run.decide({id, "ask", offer.activation, "leave"}, error) && run.step({}, error, facts, types));
    CHECK(run.journal().at("gate").state == project::QuestJournalState::Active && run.journal().at("gate").arguments.at("name").str == "Rico");
    CHECK(resumesAlike(run, catalog, nullptr, facts, types, 3)); // in the middle of a conversation
    isBrave = true;
    CHECK(run.step({}, error, facts, types));
    offer = run.offers()[0];
    CHECK(offer.options[0].available && run.decide({id, "ask", offer.activation, "fight"}, error) && run.step({}, error, facts, types));
    CHECK(run.find(id)->status == QuestStatus::Completed && run.offers().empty());
    CHECK(run.journal().at("gate").state == project::QuestJournalState::Done && run.journal().at("gate").title == "The gate");
    readable = false;
    return true;
}

bool decisions() {
    const auto choose = [](const std::string& config) {
        return document("npc", R"({"id":"pick","kind":"choice","config":)" + config + R"(},{"id":"b","kind":"fail"},{"id":"c","kind":"cancel"})",
            edge("start", "next", "pick") + "," + edge("pick", "a", "done") + "," + edge("pick", "b", "b") + "," + edge("pick", "timeout", "c"));
    };
    const auto weighted = [](const std::string& strategy) {
        return document("npc", R"({"id":"pick","kind":"choice","config":)" + strategy + R"(},{"id":"b","kind":"fail"})",
            edge("start", "next", "pick") + "," + edge("pick", "a", "done") + "," + edge("pick", "b", "b"));
    };
    project::QuestCatalog catalog;
    std::uint64_t id = 0;
    // Same seed, same decisions; roughly the wanted share.
    CHECK(load(weighted(R"({"strategy":"weighted","options":[{"id":"a","weight":3},{"id":"b","weight":1}]})"), catalog));
    std::vector<int> counts;
    for (int pass = 0; pass < 2; ++pass) {
        runtime::QuestRuntime run;
        CHECK(run.configure(catalog, error));
        run.seed(42);
        for (int i = 0; i < 400; ++i) CHECK(run.start("npc", {}, id, error) && run.step({}, error) && run.step({}, error));
        counts.push_back(int(run.history().at("npc").completed));
        CHECK(run.history().at("npc").completed + run.history().at("npc").failed == 400 && run.instances().size() == runtime::QuestRuntime::maxInstances);
    }
    CHECK(counts[0] == counts[1] && counts[0] > 260 && counts[0] < 340);
    CHECK(load(weighted(R"({"strategy":"utility","options":[{"id":"a","utility":{"literal":1}},{"id":"b","utility":{"literal":2}}]})"), catalog));
    runtime::QuestRuntime run;
    CHECK(run.configure(catalog, error) && run.start("npc", {}, id, error) && run.step({}, error) && run.step({}, error) && run.find(id)->status == QuestStatus::Failed);
    // An external service that never answers cannot block the game.
    CHECK(load(choose(R"({"strategy":"external","timeoutTicks":3,"options":[{"id":"a"},{"id":"b"}]})"), catalog));
    CHECK(run.configure(catalog, error) && run.start("npc", {}, id, error) && run.step({}, error));
    CHECK(run.offers().size() == 1 && run.offers()[0].audience == "external" && !run.decide({id, "pick", run.offers()[0].activation, "nonsense"}, error));
    for (int i = 0; i < 3; ++i) CHECK(run.step({}, error));
    CHECK(run.find(id)->status == QuestStatus::Cancelled && saw(run, "decision-timeout"));
    // Native strategies are named in the project and bound by the host.
    CHECK(load(weighted(R"({"strategy":"native.demo.mood","options":[{"id":"a"},{"id":"b"}]})"), catalog));
    project::QuestNodeRegistry registry;
    CHECK(!run.configure(catalog, error, std::nullopt, registry));
    CHECK(registry.addStrategy("native.demo.mood", error) && !run.configure(catalog, error, std::nullopt, registry));
    int asked = 0;
    CHECK(run.configure(catalog, error, std::nullopt, registry, {}, nullptr, {{"native.demo.mood",
        [&](const runtime::QuestDecisionContext& context) { return ++asked < 3 ? std::nullopt : std::optional<std::string>{context.options.front().id}; }}}));
    CHECK(run.start("npc", {}, id, error));
    for (int i = 0; i < 4; ++i) CHECK(run.step({}, error));
    CHECK(asked == 3 && run.find(id)->status == QuestStatus::Completed);
    return true;
}

bool parallel() {
    // start -> fork(left: wait 2, right: fork(x: wait 4, y: wait 6) join any) join all -> done
    const auto graph = [](const std::string& innerCount) {
        return document("crew", R"(
          {"id":"split","kind":"fork","config":{"branches":["left","right"]}},{"id":"a","kind":"wait-ticks","ticks":2},
          {"id":"again","kind":"fork","config":{"branches":["x","y"]}},{"id":"b","kind":"wait-ticks","ticks":4},{"id":"c","kind":"wait-ticks","ticks":6},
          {"id":"some","kind":"join","config":{"fork":"again")" + innerCount + R"(}},{"id":"all","kind":"join","config":{"fork":"split"}})",
          edge("start", "next", "split") + "," + edge("split", "left", "a") + "," + edge("split", "right", "again") + "," + edge("again", "x", "b") + "," +
          edge("again", "y", "c") + "," + edge("b", "next", "some") + "," + edge("c", "next", "some") + "," + edge("some", "next", "all") + "," +
          edge("a", "next", "all") + "," + edge("all", "next", "done"));
    };
    for (const bool any : {true, false}) {
        project::QuestCatalog catalog;
        CHECK(load(graph(any ? R"(,"count":1)" : ""), catalog));
        runtime::QuestRuntime run;
        std::uint64_t id = 0;
        CHECK(run.configure(catalog, error) && run.start("crew", {}, id, error) && run.step({}, error));
        CHECK(run.find(id)->forked && run.find(id)->branches.size() == 4); // two branches, one of them split again
        CHECK(resumesAlike(run, catalog, nullptr, {}, {}, 3) && run.find(id)->status == QuestStatus::Waiting);
        CHECK(run.step({}, error) && (run.find(id)->status == QuestStatus::Completed) == any);
        CHECK(run.step({}, error) && run.step({}, error) && run.find(id)->status == QuestStatus::Completed && run.find(id)->branches.empty());
    }
    // Attached subquests report back and end with their parent.
    project::QuestCatalog catalog;
    CHECK(load(document("errand", R"({"id":"goal","kind":"objective"},{"id":"bad","kind":"fail"})",
        edge("start", "next", "goal") + "," + edge("goal", "success", "done") + "," + edge("goal", "failure", "bad"),
        R"(,"parameters":[{"id":"what","type":"string"}])"), catalog));
    const auto parent = [](const std::string& more) {
        return document("journey", R"({"id":"sub","kind":"subquest","config":{"quest":"errand","bindings":{"what":{"literal":"bread"}})" + more + R"(}},{"id":"bad","kind":"fail"})",
            edge("start", "next", "sub") + "," + edge("sub", "success", "done") + (more.empty() ? "," + edge("sub", "failure", "bad") : std::string{}) + "," + edge("sub", "error", "bad"));
    };
    CHECK(load(parent(""), catalog));
    runtime::QuestRuntime run;
    std::uint64_t id = 0;
    CHECK(run.configure(catalog, error) && run.start("journey", {}, id, error) && run.step({}, error));
    CHECK(run.find(id)->child == 2 && run.find(2)->parameters.at("what").str == "bread");
    CHECK(resumesAlike(run, catalog, nullptr, {}, {}, 2));
    CHECK(run.step({{2, "goal", run.find(2)->activation, true}}, error) && run.step({}, error) && run.find(id)->status == QuestStatus::Completed);
    CHECK(run.start("journey", {}, id, error) && run.step({}, error) && run.cancel(id, error));
    CHECK(run.find(4)->status == QuestStatus::Cancelled && run.history().at("errand").cancelled == 1);
    CHECK(load(parent(R"(,"detached":true)"), catalog));
    CHECK(run.configure(catalog, error) && run.start("journey", {}, id, error) && run.step({}, error));
    CHECK(run.find(id)->status == QuestStatus::Completed && run.find(2)->status == QuestStatus::Waiting);
    return true;
}

bool dependencies() {
    // The second quest starts by itself when the first one has been completed.
    const std::string after = R"({"formatVersion":1,"root":{"kind":"compare","type":"integer","operator":"ge","left":{"fact":{"namespace":"quest","query":"completed","scope":{"kind":"game","id":"","level":"","placement":"","owner":""},"subject":"one"}},"right":{"literal":1}}})";
    project::QuestCatalog catalog;
    CHECK(load(document("one", R"({"id":"w","kind":"wait-ticks","ticks":2})", edge("start", "next", "w") + "," + edge("w", "next", "done")), catalog));
    CHECK(load(document("two", R"({"id":"w","kind":"wait-ticks","ticks":1})", edge("start", "next", "w") + "," + edge("w", "next", "done"),
        R"(,"triggers":[{"id":"after","condition":)" + after + R"(,"once":false}])"), catalog));
    runtime::QuestRuntime run;
    std::uint64_t id = 0;
    CHECK(run.configure(catalog, error) && run.start("one", {}, id, error));
    for (int i = 0; i < 12; ++i) CHECK(run.step({}, error));
    CHECK(run.history().at("one").completed == 1 && run.history().at("two").started == 1); // once per change, not per tick
    return true;
}

bool cascades() {
    // Two quests that wake each other for ever stay bounded and keep the game running.
    const auto ping = [](const std::string& id, const std::string& hears, const std::string& says) {
        return document(id, R"({"id":"say","kind":"emit-event","config":{"event":{"id":")" + says + R"(","version":1}}},{"id":"bad","kind":"fail"})",
            edge("start", "next", "say") + "," + edge("say", "next", "done") + "," + edge("say", "error", "bad"),
            R"(,"triggers":[{"id":"t","event":{"id":")" + hears + R"(","version":1},"once":false,"maxActive":64}],"events":[{"id":"project.ping","version":1,"fields":{}},{"id":"project.pong","version":1,"fields":{}}])");
    };
    project::QuestCatalog catalog;
    CHECK(load(ping("ping", "project.pong", "project.ping"), catalog) && load(ping("pong", "project.ping", "project.pong"), catalog));
    runtime::QuestRuntime run;
    std::uint64_t id = 0;
    CHECK(run.configure(catalog, error) && run.start("ping", {}, id, error));
    for (int i = 0; i < 1000; ++i) CHECK(run.step({}, error) && run.lastSteps() <= 8 && run.pendingEvents() <= 2);
    CHECK(run.history().at("ping").started > 300);
    return true;
}

bool invalid() {
    const auto one = [](const std::string& node, const std::string& more = {}) {
        return document("bad", node, edge("start", "next", "x") + "," + edge("x", "next", "done"), more);
    };
    CHECK(rejected(one(R"({"id":"x","kind":"assign"})"), "needs a config"));
    CHECK(rejected(one(R"({"id":"x","kind":"wait-time","config":{"seconds":0}})"), "play time"));
    CHECK(rejected(one(R"({"id":"x","kind":"wait-time","config":{"seconds":1,"extra":1}})"), "play time"));
    CHECK(rejected(one(R"({"id":"x","kind":"line","config":{"text":"Hi","arguments":{"n":{"local":"nobody"}}}})"), "Undeclared"));
    CHECK(rejected(one(R"({"id":"x","kind":"wait-ticks","ticks":1,"config":{}})"), "Unexpected"));
    CHECK(rejected(one(R"({"id":"x","kind":"choice","config":{"strategy":"player","options":[{"id":"next"},{"id":"next"}]}})"), "option"));
    CHECK(rejected(one(R"({"id":"x","kind":"choice","config":{"strategy":"guess","options":[{"id":"next"}]}})"), "strategy"));
    CHECK(rejected(one(R"({"id":"x","kind":"choice","config":{"strategy":"player","timeoutTicks":3,"options":[{"id":"next"}]}})"), "Missing quest output: x.timeout"));
    CHECK(rejected(document("bad", R"({"id":"x","kind":"wait-event","config":{"event":{"id":"engine.zone.entered","version":1}}})",
        edge("start", "next", "x") + "," + edge("x", "event", "done") + "," + edge("x", "timeout", "done")), "port"));
    CHECK(rejected(document("bad", R"({"id":"x","kind":"wait-event","config":{"event":{"id":"engine.zone.entered","version":1},"where":{"colour":{"literal":"red"}}}})",
        edge("start", "next", "x") + "," + edge("x", "event", "done")), "Unknown quest event field"));
    CHECK(rejected(document("bad", R"({"id":"x","kind":"emit-event","config":{"event":{"id":"engine.zone.entered","version":1}}})",
        edge("start", "next", "x") + "," + edge("x", "next", "done") + "," + edge("x", "error", "done")), "only publish project events"));
    // A branch may not leave its region, and a join belongs to one fork.
    const std::string fork = R"({"id":"f","kind":"fork","config":{"branches":["l","r"]}},{"id":"j","kind":"join","config":{"fork":"f"}},{"id":"x","kind":"wait-ticks","ticks":1},{"id":"y","kind":"wait-ticks","ticks":1})";
    CHECK(rejected(document("bad", fork, edge("start", "next", "f") + "," + edge("f", "l", "x") + "," + edge("f", "r", "y") + "," + edge("x", "next", "j") + "," +
        edge("y", "next", "f") + "," + edge("j", "next", "done")), "back to its fork"));
    CHECK(rejected(document("bad", R"({"id":"f","kind":"fork","config":{"branches":["l","r"]}})", edge("start", "next", "f") + "," + edge("f", "l", "done") + "," + edge("f", "r", "done")), "needs a join"));
    CHECK(rejected(one(R"({"id":"x","kind":"wait-ticks","ticks":1})", R"(,"parameters":[{"id":"p","type":"string"}],"triggers":[{"id":"t","event":{"id":"engine.level.entered","version":1}}])"), "does not bind"));
    CHECK(rejected(one(R"({"id":"x","kind":"wait-ticks","ticks":1})", R"(,"triggers":[{"id":"t"}])"), "trigger"));
    // Across graphs.
    project::QuestCatalog catalog;
    const auto nest = [](const std::string& id, const std::string& child) {
        return document(id, R"({"id":"s","kind":"subquest","config":{"quest":")" + child + R"("}},{"id":"bad","kind":"fail"})",
            edge("start", "next", "s") + "," + edge("s", "success", "done") + "," + edge("s", "failure", "bad") + "," + edge("s", "error", "bad"));
    };
    CHECK(load(nest("p", "q"), catalog) && !project::validateQuestCatalog(catalog, error) && error.find("Unknown subquest") != std::string::npos);
    CHECK(load(nest("q", "p"), catalog) && !project::validateQuestCatalog(catalog, error) && error.find("contain themselves") != std::string::npos);
    return true;
}

bool migration() {
    const auto version = [](const std::string& revision, const std::string& wait, const std::string& extra) {
        auto source = document("story", R"({"id":")" + wait + R"(","kind":"wait-ticks","ticks":9})" , edge("start", "next", wait) + "," + edge(wait, "next", "done"),
            R"(,"locals":[{"id":"gold","type":"integer","default":5})" + extra + "]");
        source.replace(source.find("\"revision\":1"), 12, "\"revision\":" + revision);
        return source;
    };
    project::QuestCatalog old, renamed, moved;
    CHECK(load(version("1", "hold", ""), old) && load(version("2", "hold", R"(,{"id":"fame","type":"integer","default":1})"), renamed) && load(version("3", "elsewhere", ""), moved));
    runtime::QuestRuntime run, next;
    std::uint64_t id = 0;
    CHECK(run.configure(old, error) && run.start("story", {}, id, error) && run.step({}, error));
    const auto saved = run.snapshot();
    std::vector<std::string> report;
    CHECK(next.configure(renamed, error) && !next.restore(saved, error) && next.instances().empty());
    CHECK(next.restore(saved, error, &report) && report.size() == 1 && next.find(id)->locals.at("gold").number == 5 && next.find(id)->locals.at("fame").number == 1);
    for (int i = 0; i < 9; ++i) CHECK(next.step({}, error));
    CHECK(next.find(id)->status == QuestStatus::Completed);
    CHECK(next.configure(moved, error) && next.restore(saved, error, &report) && report.size() == 1 && next.instances().empty());
    CHECK(next.history().at("story").cancelled == 1);
    // Damaged data never reaches the running game.
    const auto before = state(next);
    for (const auto* field : {"tick", "instances", "jobs", "random", "events", "history"}) {
        auto broken = saved;
        broken.obj[field] = text("-1");
        CHECK(!next.restore(broken, error, &report) && state(next) == before);
        broken.obj.erase(field);
        CHECK(!next.restore(broken, error, &report) && state(next) == before);
    }
    return true;
}
} // namespace

int main() {

    int failed = 0;
    for (const auto& [name, test] : std::initializer_list<std::pair<const char*, bool (*)()>>{{"events", events}, {"consequences", consequences},
        {"dialogue", dialogue}, {"decisions", decisions}, {"parallel", parallel}, {"dependencies", dependencies}, {"cascades", cascades},
        {"invalid", invalid}, {"migration", migration}}) {
        const bool passed = test();
        std::cout << name << (passed ? " OK\n" : " FAILED\n");
        failed += !passed;
    }
    return failed;
}
