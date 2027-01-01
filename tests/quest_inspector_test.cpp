#include "../tools/editor/quest_inspector.hpp"
#include "../tools/editor/condition_inspector.hpp"
#include <fuhgame/editor/quest_draft.hpp>
#include "../src/editor/quest_fact_catalog.hpp"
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
    // Insert the complete three-way guard in one history entry.
    CHECK(editor_quest::insert(graph(),"next","guard",args) && call("quest_batch",args));
    const auto root=[&]() -> const Json& {
        return editor_quest::find(graph().at("nodes"),"guard-1")->at("condition").at("root");
    };
    CHECK(root().at("kind").str=="compare");
    CHECK(editor_quest::find(graph().at("nodes"),"guard-error-1")->at("kind").str=="cancel");
    CHECK(graph().at("edges").size()==8);
    using Edit=editor_condition::Edit;
    CHECK(editor_condition::edit(graph(),"guard-1",{},Edit::And,{},args,error) && call("quest_batch",args));
    CHECK(root().at("children").size()==2 && editor_condition::rows(root()).size()==3);
    Json comparison;
    const std::string address="fact:narrative|integer|game|||||reputation";
    CHECK(editor_condition::comparison("integer","ge",address,"5",comparison));
    CHECK(editor_condition::operandText(comparison.at("left"))==address);
    CHECK(editor_condition::edit(graph(),"guard-1",{0},Edit::Replace,comparison,args,error) && call("quest_batch",args));
    CHECK(root().at("children").arr[0].at("operator").str=="ge");
    const auto valid=fuhglgraphics::io::writeJson(graph(),0);
    CHECK(editor_condition::comparison("boolean","gt","true","false",comparison));
    CHECK(!editor_condition::edit(graph(),"guard-1",{0},Edit::Replace,comparison,args,error));
    CHECK(!editor_condition::edit(graph(),"guard-1",{99},Edit::Not,{},args,error));
    CHECK(fuhglgraphics::io::writeJson(graph(),0)==valid);
    CHECK(editor_condition::edit(graph(),"guard-1",{1},Edit::Not,{},args,error) && call("quest_batch",args));
    CHECK(!editor_condition::edit(graph(),"guard-1",{1,0},Edit::Remove,{},args,error));
    Json status;
    CHECK(!editor_condition::status("fact:bad","unknown",status));
    CHECK(editor_condition::status("fact:narrative|boolean|game|||||ready","unknown",status));
    CHECK(editor_condition::edit(graph(),"guard-1",{1,0},Edit::Replace,status,args,error) && call("quest_batch",args));
    CHECK(editor_condition::edit(graph(),"guard-1",{},Edit::Append,{},args,error) && call("quest_batch",args));
    CHECK(editor_condition::edit(graph(),"guard-1",{2},Edit::Remove,{},args,error) && call("quest_batch",args));
    const auto completed=fuhglgraphics::io::writeJson(graph(),0);
    CHECK(call("quest_undo") && root().at("children").size()==3);
    CHECK(call("quest_redo") && fuhglgraphics::io::writeJson(graph(),0)==completed);
    CHECK(editor_condition::edit(graph(),"guard-1",{},Edit::Or,{},args,error) && call("quest_batch",args));
    CHECK(root().at("kind").str=="any" && root().at("children").arr[0].at("kind").str=="all");
    CHECK(call("quest_undo") && fuhglgraphics::io::writeJson(graph(),0)==completed);
    CHECK(call("quest_save") && call("quest_open",open) && fuhglgraphics::io::writeJson(graph(),0)==completed);
    // Discovery uses selected metadata only: neither reader nor predicate runs.
    project::NativeModuleCatalog catalog;
    project::NativeModule module; module.id="native.demo";
    unsigned calls=0;
    using K=project::QuestValueKind; using S=project::FactScopeKind;
    module.worldQueries.push_back({{module.id,"score",S::Game,K::Integer},
        [&](const project::NativeFactContext&) { ++calls; return project::FactResult::missing(); }});
    module.narrativeFacts={{{"narrative","integer",{S::Level,"town",{},{},{}},"reputation"},std::nullopt}};
    const project::ConditionPredicateDescriptor descriptor{"native.demo.check",1,{{"count",K::Integer},{"reward",K::AssetId}}};
    module.conditionPredicates.push_back({descriptor,[&](const auto&) { ++calls; return true; }});
    CHECK(catalog.add(module,error));
    Json choices;
    CHECK(editor::quest_authoring::factChoices(catalog,manifest,choices,error) && choices.size()==18); // 13 of the game, 5 of its quests
    auto selected=manifest; selected.modules={module.id};
    CHECK(editor::quest_authoring::factChoices(catalog,selected,choices,error) && choices.size()==20);
    CHECK(choices.arr[18].at("address").at("namespace").str==module.id);
    CHECK(choices.arr[19].at("address").at("scope").at("id").str=="town" && calls==0);
    const auto choicesBefore=fuhglgraphics::io::writeJson(choices,0);
    selected.modules={"native.missing"};
    CHECK(!editor::quest_authoring::factChoices(catalog,selected,choices,error));
    CHECK(fuhglgraphics::io::writeJson(choices,0)==choicesBefore);
    std::string addressText;
    auto fields=editor_condition::factFields(choices.arr[19].at("address"));
    CHECK(editor_condition::factAddress(fields,addressText,error));
    CHECK(addressText=="fact:narrative|integer|level|town||||reputation");
    const auto beforeAddress=addressText;
    fields[3].clear();
    CHECK(!editor_condition::factAddress(fields,addressText,error) && addressText==beforeAddress);
    fields[3]="town"; fields[7]="bad|subject";
    CHECK(!editor_condition::factAddress(fields,addressText,error) && addressText==beforeAddress);
    fields={"native.demo","score","dynamic-entity","incarnation","town","","native.demo","self"};
    CHECK(editor_condition::factAddress(fields,addressText,error));
    fields[6].clear();
    CHECK(!editor_condition::factAddress(fields,addressText,error));
    Json metadata, predicate;
    CHECK(fuhglgraphics::io::parseJson(R"({"id":"native.demo.check","version":1,"parameters":{"count":"integer","reward":"asset-id"}})",metadata));
    const std::set<std::string> assets={"inspector"};
    editor_condition::ArgumentTexts values={{"count","5"},{"reward",R"("inspector")"}};
    CHECK(editor_condition::predicate(metadata,values,assets,predicate,error));
    const auto predicateBefore=fuhglgraphics::io::writeJson(predicate,0);
    values["count"]="1.5";
    CHECK(!editor_condition::predicate(metadata,values,assets,predicate,error));
    values["count"]="5"; values["reward"]=R"("missing")";
    CHECK(!editor_condition::predicate(metadata,values,assets,predicate,error));
    values.erase("reward");
    CHECK(!editor_condition::predicate(metadata,values,assets,predicate,error));
    CHECK(fuhglgraphics::io::writeJson(predicate,0)==predicateBefore);
    values={{"count","fact:legacy|item|game|||||key"},{"reward",R"("inspector")"}};
    CHECK(editor_condition::predicate(metadata,values,assets,predicate,error));
    CHECK(registry.addPredicate(descriptor,error));
    CHECK(editor_condition::edit(graph(),"guard-1",{0},Edit::Replace,predicate,args,error) && call("quest_batch",args));
    const auto predicateGraph=fuhglgraphics::io::writeJson(graph(),0);
    CHECK(call("quest_undo") && fuhglgraphics::io::writeJson(graph(),0)==completed);
    CHECK(call("quest_redo") && fuhglgraphics::io::writeJson(graph(),0)==predicateGraph);
    CHECK(call("quest_save") && call("quest_open",open) && fuhglgraphics::io::writeJson(graph(),0)==predicateGraph);
    CHECK(calls==0);
    return failures?1:0;
}
