#pragma once

// GL-free command builder for the Quest inspector. It never mutates the
// definition; the Session/QuestDraft validates and commits the entire batch.
#include <fuhgame/project/quest_graph.hpp>
#include <fuhgame/project/condition.hpp>
#include <cmath>
#include <initializer_list>
#include <utility>

namespace editor_quest {
using fuhglgraphics::io::Json;
inline Json string(const std::string& value) { Json out; out.type=Json::Type::String; out.str=value; return out; }
inline Json object() { Json out; out.type=Json::Type::Object; return out; }
inline Json array() { Json out; out.type=Json::Type::Array; return out; }
inline Json number(double value) { Json out; out.type=Json::Type::Number; out.number=value; return out; }
inline const Json* find(const Json& entries, const std::string& id) {
    for (const auto& entry : entries.arr) if (entry.at("id").str==id) return &entry;
    return nullptr;
}
inline Json endpoint(const std::string& node, const std::string& port) {
    auto out=object(); out.obj={{"node",string(node)},{"port",string(port)}}; return out;
}
inline Json edge(const std::string& id, const Json& from, const Json& to) {
    auto out=object(); out.obj={{"id",string(id)},{"from",from},{"to",to}}; return out;
}
inline Json node(const std::string& id, const std::string& kind) {
    auto out=object(); out.obj={{"id",string(id)},{"kind",string(kind)}}; return out;
}
inline Json operation(const std::string& op, const std::string& field, const Json& value) {
    auto out=object(); out.obj={{"op",string(op)},{field,value}}; return out;
}
inline Json batch(std::initializer_list<Json> operations) {
    auto out=object(); out.obj["operations"]=array(); out.obj["operations"].arr=operations; return out;
}
inline std::string uniqueId(const Json& entries, const std::string& prefix) {
    for (std::size_t n=1; n<=entries.size()+1; ++n) {
        auto id=prefix+"-"+std::to_string(n);
        if (!find(entries,id)) return id;
    }
    return {};
}
inline bool booleanVariable(const Json& graph, const std::string& id) {
    for (const auto* key : {"parameters","locals"}) {
        const auto* declaration=find(graph.at(key),id);
        if (declaration && declaration->at("type").str=="boolean") return true;
    }
    return false;
}
/// Replace only the declared field, preserving native extension metadata.
inline bool fieldEdit(const Json& graph, const std::string& nodeId, const std::string& value, Json& args) {
    const auto* original=find(graph.at("nodes"),nodeId);
    if (!original) return false;
    auto replacement=*original;
    if (original->at("kind").str=="wait-ticks") {
        Json ticks;
        if (!fuhglgraphics::io::parseJson(value,ticks) || !ticks.isNumber() ||
            ticks.number<1 || ticks.number>fuhgame::project::QuestGraph::maxWaitTicks ||
            std::trunc(ticks.number)!=ticks.number) return false;
        replacement.obj["ticks"]=ticks;
    } else if (original->at("kind").str=="branch" && booleanVariable(graph,value))
        replacement.obj["variable"]=string(value);
    else return false;
    args=batch({operation("node_replace","node",replacement)});
    return true;
}
/// A new guard is immediately valid, with a transparent constant comparison.
inline Json constantCondition() {
    Json result;
    fuhglgraphics::io::parseJson(R"({"kind":"compare","type":"boolean","operator":"eq","left":{"literal":true},"right":{"literal":true}})",result);
    return result;
}
inline Json conditionDocument() {
    auto result=object();
    result.obj={{"formatVersion",number(1)},{"root",constantCondition()}};
    return result;
}
/// Split an existing edge, preserving its ID and original destination. For a
/// branching node, create explicit terminal endpoints instead of publishing an
/// incomplete graph. A new branch gets a boolean local; a guard gets a
/// constant comparison and separate false/error paths.
inline bool insert(const Json& graph, const std::string& edgeId, const std::string& kind, Json& args) {
    const auto* original=find(graph.at("edges"),edgeId);
    if (!original || (kind!="wait-ticks" && kind!="objective" && kind!="branch" && kind!="guard")) return false;
    const auto id=uniqueId(graph.at("nodes"),kind=="wait-ticks"?"wait":kind);
    auto inserted=node(id,kind);
    const auto nextId=uniqueId(graph.at("edges"),"continuation");
    const auto output=kind=="wait-ticks"?"next":(kind=="branch" || kind=="guard")?"true":"success";
    if (kind=="wait-ticks") inserted.obj["ticks"]=number(60);
    if (kind=="guard") inserted.obj["condition"]=conditionDocument();
    auto changed=*original; changed.obj["to"]=endpoint(id,"in");
    auto operations=batch({operation("node_add","node",inserted),operation("edge_replace","edge",changed),
        operation("edge_add","edge",edge(nextId,endpoint(id,output),original->at("to")))});
    auto& list=operations.obj["operations"].arr;
    if (kind=="branch") {
        auto declarations=graph.at("locals").isArray()?graph.at("locals"):array();
        auto all=declarations;
        for (const auto& parameter : graph.at("parameters").arr) all.arr.push_back(parameter);
        const auto variable=uniqueId(all,"decision");
        auto declaration=object(); auto initial=Json{}; initial.type=Json::Type::Bool; initial.boolean=true;
        declaration.obj={{"id",string(variable)},{"type",string("boolean")},{"default",initial}};
        declarations.arr.push_back(declaration);
        list[0].obj["node"].obj["variable"]=string(variable);
        list.push_back(operation("set_locals","values",declarations));
    }
    if (kind!="wait-ticks") {
        const auto failId=uniqueId(graph.at("nodes"),"failure");
        const auto failEdge=uniqueId(graph.at("edges"),"alternative");
        list.push_back(operation("node_add","node",node(failId,"fail")));
        list.push_back(operation("edge_add","edge",edge(failEdge,endpoint(id,(kind=="branch" || kind=="guard")?"false":"failure"),endpoint(failId,"in"))));
    }
    if (kind=="guard") {
        const auto errorId=uniqueId(graph.at("nodes"),"guard-error");
        const auto errorEdge=uniqueId(graph.at("edges"),"guard-diagnostic");
        list.push_back(operation("node_add","node",node(errorId,"cancel")));
        list.push_back(operation("edge_add","edge",edge(errorEdge,endpoint(id,"error"),endpoint(errorId,"in"))));
    }
    args=std::move(operations);
    return true;
}
/// Retarget an edge to a selected node. The Core rejects invalid ports,
/// unreachable nodes and cycles; the original draft stays intact on failure.
inline bool retarget(const Json& graph, const std::string& edgeId, const std::string& nodeId, Json& args) {
    const auto* original=find(graph.at("edges"),edgeId);
    const auto* target=find(graph.at("nodes"),nodeId);
    if (!original || !target || target->at("kind").str=="start") return false;
    auto replacement=*original; replacement.obj["to"]=endpoint(nodeId,"in");
    args=batch({operation("edge_replace","edge",replacement)});
    return true;
}
/// Remove a simple linear wait node only, reconnecting its predecessor to its
/// successor. Other deletions require the general graph editor (QE-11).
inline bool removeWait(const Json& graph, const std::string& id, Json& args) {
    const auto* selected=find(graph.at("nodes"),id);
    if (!selected || selected->at("kind").str!="wait-ticks") return false;
    const Json* incoming=nullptr; const Json* outgoing=nullptr;
    for (const auto& connection : graph.at("edges").arr) {
        if (connection.at("to").at("node").str==id) { if (incoming) return false; incoming=&connection; }
        if (connection.at("from").at("node").str==id) { if (outgoing) return false; outgoing=&connection; }
    }
    if (!incoming || !outgoing || incoming==outgoing) return false;
    auto replacement=*incoming; replacement.obj["to"]=outgoing->at("to");
    args=batch({operation("edge_remove","id",outgoing->at("id")),operation("edge_replace","edge",replacement),
        operation("node_remove","id",selected->at("id"))});
    return true;
}
} // namespace editor_quest
