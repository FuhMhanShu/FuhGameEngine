#include "../tools/editor/quest_inspector.hpp"
#include <fuhgame/editor/quest_draft.hpp>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>

namespace fs=std::filesystem;
using namespace fuhgame;
using fuhglgraphics::io::Json;
namespace {
int failures=0;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << " (" << error << ")\n"; ++failures; } } while(false)
struct TemporaryDirectory {
    fs::path path;
    ~TemporaryDirectory() { std::error_code ignored; fs::remove_all(path,ignored); }
};
}
int main() {
    std::string error;
    TemporaryDirectory directory{fs::temp_directory_path()/("fuhgame-quest-inspector-"+std::to_string(std::random_device{}()))};
    if (!fs::create_directory(directory.path)) return 1;
    project::Manifest manifest, staged;
    manifest.projectId="test"; manifest.name="Test"; manifest.engineVersion="1"; manifest.game="game.json";
    std::ofstream(directory.path/manifest.game) << R"({"formatVersion":1})";
    project::QuestNodeRegistry registry;
    CHECK(project::saveManifest(directory.path,manifest,error));
    CHECK(editor::QuestDraft::createTemplate(directory.path,manifest,registry,"inspector",staged,error));
    manifest=staged;
    CHECK(project::saveManifest(directory.path,manifest,error));
    editor::QuestDraft draft;
    Json response, args;
    const auto call=[&](const std::string& command,const Json& parameters=editor_quest::object()) {
        return draft.call(directory.path,manifest,registry,command,parameters,response,error);
    };
    auto open=editor_quest::object(); open.obj["asset"]=editor_quest::string("inspector");
    if (!call("quest_open",open)) return 1;
    const auto graph=[&]() -> const Json& { return response.at("definition"); };
    CHECK(!editor_quest::insert(graph(),"missing","wait-ticks",args));
    CHECK(!editor_quest::insert(graph(),"next","unknown",args));
    CHECK(editor_quest::insert(graph(),"next","wait-ticks",args) && call("quest_batch",args));
    CHECK(graph().at("nodes").size()==3 && graph().at("edges").size()==2);
    CHECK(editor_quest::find(graph().at("nodes"),"wait-1")->at("ticks").number==60);
    CHECK(!editor_quest::fieldEdit(graph(),"wait-1","1.5",args));
    CHECK(!editor_quest::fieldEdit(graph(),"wait-1","1000001",args));
    CHECK(!editor_quest::fieldEdit(graph(),"wait-1","0",args));
    CHECK(editor_quest::fieldEdit(graph(),"wait-1","120",args) && call("quest_batch",args));
    CHECK(editor_quest::find(graph().at("nodes"),"wait-1")->at("ticks").number==120);
    CHECK(call("quest_undo") && editor_quest::find(graph().at("nodes"),"wait-1")->at("ticks").number==60);
    CHECK(call("quest_redo") && editor_quest::find(graph().at("nodes"),"wait-1")->at("ticks").number==120);
    // Retargeting to Complete bypasses the wait, so strict validation rejects it.
    CHECK(editor_quest::retarget(graph(),"next","complete",args));
    CHECK(!call("quest_batch",args));
    CHECK(call("quest_inspect") && editor_quest::find(graph().at("edges"),"next")->at("to").at("node").str=="wait-1");
    CHECK(editor_quest::removeWait(graph(),"wait-1",args) && call("quest_batch",args));
    CHECK(graph().at("nodes").size()==2 && graph().at("edges").size()==1 && !draft.dirty());
    CHECK(editor_quest::insert(graph(),"next","branch",args) && call("quest_batch",args));
    CHECK(graph().at("nodes").size()==4 && graph().at("edges").size()==3);
    CHECK(editor_quest::booleanVariable(graph(),"decision-1"));
    CHECK(!editor_quest::fieldEdit(graph(),"branch-1","missing",args));
    CHECK(editor_quest::fieldEdit(graph(),"branch-1","decision-1",args) && call("quest_batch",args));
    CHECK(editor_quest::insert(graph(),"continuation-1","objective",args) && call("quest_batch",args));
    CHECK(graph().at("nodes").size()==6 && graph().at("edges").size()==5);
    CHECK(editor_quest::find(graph().at("nodes"),"failure-2")!=nullptr);
    CHECK(!editor_quest::removeWait(graph(),"branch-1",args));
    CHECK(!editor_quest::retarget(graph(),"next","start",args));
    // A single undo removes the entire objective insertion including its
    // alternative endpoint; redo restores exactly the validated graph.
    const auto edited=fuhglgraphics::io::writeJson(graph(),0);
    CHECK(call("quest_undo") && graph().at("nodes").size()==4);
    CHECK(call("quest_redo") && fuhglgraphics::io::writeJson(graph(),0)==edited);
    CHECK(call("quest_save") && !draft.dirty());
    CHECK(call("quest_open",open) && fuhglgraphics::io::writeJson(graph(),0)==edited);
    return failures?1:0;
}
