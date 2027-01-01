#pragma once

// Renderer-independent condition-tree commands. A path is a temporary UI
// selection, never a persisted ID. Every change builds a complete candidate
// node_replace batch, then the existing QuestDraft validates the selected
// module schemas, manifest assets, graph structure and history transaction.
#include "quest_inspector.hpp"
#include <algorithm>
#include <cstddef>
#include <array>
#include <limits>

namespace editor_condition {
using editor_quest::Json;
using editor_quest::object;
using editor_quest::array;
using editor_quest::string;
using Path = std::vector<std::size_t>;
struct Row { Path path; std::string label; };

inline const Json* at(const Json& root, const Path& path) {
    const auto* current=&root;
    for (auto index:path) {
        const auto& children=current->at("children");
        if (!children.isArray() || index>=children.size()) return nullptr;
        current=&children.arr[index];
    }
    return current;
}
inline Json* at(Json& root,const Path& path) {
    auto* current=&root;
    for (auto index:path) {
        auto children=current->obj.find("children");
        if (children==current->obj.end() || !children->second.isArray() || index>=children->second.size()) return nullptr;
        current=&children->second.arr[index];
    }
    return current;
}

inline void collect(const Json& node,Path path,std::vector<Row>& rows) {
    const auto kind=node.at("kind").str;
    std::string label=kind=="all"?"UND":kind=="any"?"ODER":kind=="not"?"NICHT":
        kind=="compare"?"Vergleich "+node.at("type").str+" "+node.at("operator").str:
        kind=="status"?"Status "+node.at("expected").str:"Prädikat "+node.at("id").str;
    // Keep deep trees legible in the narrow inspector, while retaining paths.
    rows.push_back({path,std::string(std::min<std::size_t>(path.size(),6)*2,' ')+label});
    const auto& children=node.at("children");
    for (std::size_t index=0;index<children.size();++index) {
        auto childPath=path; childPath.push_back(index);
        collect(children.arr[index],std::move(childPath),rows);
    }
}
inline std::vector<Row> rows(const Json& root) {
    std::vector<Row> result;
    if (root.isObject()) collect(root,{},result);
    return result;
}

/// Exact fact address entry format: eight pipe-separated fields, in the
/// documented order. Empty scope fields are retained; no implicit defaults.
inline std::string factText(const Json& fact) {
    const auto& scope=fact.at("scope");
    return "fact:"+fact.at("namespace").str+"|"+fact.at("query").str+"|"+
        scope.at("kind").str+"|"+scope.at("id").str+"|"+scope.at("level").str+"|"+
        scope.at("placement").str+"|"+scope.at("owner").str+"|"+fact.at("subject").str;
}
inline bool parseFact(const std::string& text,Json& output) {
    if (text.compare(0,5,"fact:")!=0 || text.size()>4096) return false;
    std::vector<std::string> fields; std::size_t start=5;
    for (;;) {
        const auto end=text.find('|',start);
        fields.push_back(text.substr(start,end==std::string::npos?end:end-start));
        if (fields.size()>8) return false;
        if (end==std::string::npos) break;
        start=end+1;
    }
    if (fields.size()!=8) return false;
    auto scope=object(); scope.obj={{"kind",string(fields[2])},{"id",string(fields[3])},
        {"level",string(fields[4])},{"placement",string(fields[5])},{"owner",string(fields[6])}};
    auto fact=object(); fact.obj={{"namespace",string(fields[0])},{"query",string(fields[1])},
        {"scope",std::move(scope)},{"subject",string(fields[7])}};
    output=std::move(fact); return true;
}
inline std::string operandText(const Json& operand) {
    return operand.contains("fact")?factText(operand.at("fact")):
        fuhglgraphics::io::writeJson(operand.at("literal"),0);
}
inline bool parseOperand(const std::string& text,Json& output) {
    if (text.size()>4096) return false;
    auto candidate=object(); Json value;
    if (text.compare(0,5,"fact:")==0) {
        if (!parseFact(text,value)) return false;
        candidate.obj["fact"]=std::move(value);
    } else {
        if (!fuhglgraphics::io::parseJson(text,value) ||
            (!value.isBool() && !value.isNumber() && !value.isString())) return false;
        candidate.obj["literal"]=std::move(value);
    }
    output=std::move(candidate); return true;
}
inline bool comparison(const std::string& type,const std::string& op,const std::string& left,
                       const std::string& right,Json& output) {
    Json lhs,rhs;
    if (!parseOperand(left,lhs) || !parseOperand(right,rhs)) return false;
    auto candidate=object();
    candidate.obj={{"kind",string("compare")},{"type",string(type)},{"operator",string(op)},
                   {"left",std::move(lhs)},{"right",std::move(rhs)}};
    output=std::move(candidate); return true;
}
inline bool status(const std::string& address,const std::string& expected,Json& output) {
    Json fact; if (!parseFact(address,fact)) return false;
    auto candidate=object();
    candidate.obj={{"kind",string("status")},{"fact",std::move(fact)},{"expected",string(expected)}};
    output=std::move(candidate); return true;
}
/// Address form preserves all eight fields, using the existing condition
/// codec for authoritative scope/ID validation. Templates may be incomplete
/// until the author supplies the subject and required scope identifiers.
using FactFields=std::array<std::string,8>;
inline FactFields factFields(const Json& fact) {
    const auto& scope=fact.at("scope");
    return {fact.at("namespace").str,fact.at("query").str,scope.at("kind").str,
        scope.at("id").str,scope.at("level").str,scope.at("placement").str,scope.at("owner").str,fact.at("subject").str};
}
inline bool factAddress(const FactFields& fields,std::string& output,std::string& error) {
    std::string text="fact:";
    for (std::size_t n=0;n<fields.size();++n) {
        if (fields[n].find('|')!=std::string::npos) {error="Ungültiges Trennzeichen in Faktadresse";return false;}
        if (n) text+='|';
        text+=fields[n];
    }
    Json leaf;
    if (!status(text,"value",leaf)) {error="Ungültige Faktadresse";return false;}
    auto document=editor_quest::conditionDocument(); document.obj["root"]=std::move(leaf);
    fuhgame::project::ConditionDocument validated;
    if (!fuhgame::project::decodeConditionStructure(document,validated,error)) return false;
    output=std::move(text); error.clear(); return true;
}
inline std::optional<fuhgame::project::QuestValueKind> scalarType(const std::string& token) {
    using K=fuhgame::project::QuestValueKind;
    if (token=="boolean") return K::Boolean;
    if (token=="integer") return K::Integer;
    if (token=="number") return K::Number;
    if (token=="string") return K::String;
    if (token=="asset-id") return K::AssetId;
    return std::nullopt;
}
using ArgumentTexts=std::map<std::string,std::string>;
inline std::string initialArgument(const std::string& type) {
    if (type=="boolean") return "true";
    if (type=="integer" || type=="number") return "0";
    if (type=="string") return "\"\"";
    return {}; // Asset IDs have no safe implicit default.
}
/// Author only exact metadata from the selected catalog. No execution: the
/// same strict ConditionDocument codec checks the constructed leaf and types.
inline bool predicate(const Json& metadata,const ArgumentTexts& values,const std::set<std::string>& assets,
                      Json& output,std::string& error) {
    using namespace fuhgame::project;
    const auto& version=metadata.at("version");
    const auto& parameters=metadata.at("parameters");
    if (!metadata.at("id").isString() || !version.isNumber() || !std::isfinite(version.number) ||
        version.number<1 || version.number>std::numeric_limits<int>::max() || std::trunc(version.number)!=version.number ||
        !parameters.isObject() || parameters.size()!=values.size()) {error="Prädikat-Metadaten oder Argumente ungültig";return false;}
    ConditionPredicateDescriptor descriptor{metadata.at("id").str,static_cast<int>(version.number),{}};
    auto arguments=object();
    for (const auto& [name,type]:parameters.obj) {
        const auto kind=scalarType(type.str);
        const auto found=values.find(name);
        Json operand;
        if (!kind || found==values.end() || !parseOperand(found->second,operand)) {
            error="Ungültiges Prädikat-Argument: "+name;return false;
        }
        descriptor.parameters.emplace(name,*kind);
        arguments.obj.emplace(name,std::move(operand));
    }
    ConditionPredicateSchemas schemas;
    if (!schemas.add(std::move(descriptor),error)) return false;
    auto leaf=object();
    leaf.obj={{"kind",string("predicate")},{"id",metadata.at("id")},{"version",version},{"arguments",std::move(arguments)}};
    auto document=editor_quest::conditionDocument(); document.obj["root"]=leaf;
    ConditionDocument validated;
    if (!decodeConditionValue(document,validated,error,schemas,&assets)) return false;
    output=std::move(leaf); error.clear(); return true;
}

enum class Edit { Replace, And, Or, Not, Append, Remove };
/// Wrap/append/remove only where arity remains valid. No subtree is dropped
/// implicitly except the explicit Replace/Remove operations.
/// The condition document behind a form path such as "condition",
/// "config.options.1.condition" or "quest.triggers.0.condition"; null: none.
inline Json* document(Json& graph,const std::string& nodeId,const std::string& field) {
    Json* here=nullptr; auto path=field;
    if (path.compare(0,6,"quest.")==0) {here=&graph; path.erase(0,6);}
    else for (auto& node:graph.obj["nodes"].arr) if (node.at("id").str==nodeId) here=&node;
    while (here && !path.empty()) {
        const auto dot=std::min(path.find('.'),path.size()); const auto part=path.substr(0,dot);
        path.erase(0,std::min(dot+1,path.size()));
        if (here->isArray()) {
            const auto index=std::size_t(std::strtoul(part.c_str(),nullptr,10));
            here=index<here->arr.size()?&here->arr[index]:nullptr;
        } else here=here->contains(part)?&here->obj[part]:nullptr;
    }
    return here && here->at("root").isObject()?here:nullptr;
}
inline bool edit(const Json& source,const std::string& guardId,const Path& path,
                 Edit operation,const Json& replacement,Json& args,std::string& error,const std::string& field="condition") {
    auto graph=source;
    auto* found=document(graph,guardId,field);
    if (!found) {error="Bedingung fehlt";return false;}
    auto& document=*found; auto& root=document.obj.at("root");
    auto* selected=at(root,path);
    if (!selected) {error="Bedingung fehlt";return false;}
    const auto kind=selected->at("kind").str;
    switch (operation) {
    case Edit::Replace: *selected=replacement; break;
    case Edit::And: case Edit::Or: case Edit::Not: {
        auto wrapper=object(), children=array();
        children.arr.push_back(*selected);
        if (operation!=Edit::Not) children.arr.push_back(editor_quest::constantCondition());
        wrapper.obj={{"kind",string(operation==Edit::And?"all":operation==Edit::Or?"any":"not")},
                     {"children",std::move(children)}};
        *selected=std::move(wrapper); break;
    }
    case Edit::Append:
        if (kind!="all" && kind!="any") {error="Nur UND/ODER können weitere Kinder aufnehmen";return false;}
        selected->obj.at("children").arr.push_back(editor_quest::constantCondition()); break;
    case Edit::Remove: {
        if (path.empty()) {error="Wurzel kann nicht entfernt werden";return false;}
        auto parentPath=path; const auto index=parentPath.back(); parentPath.pop_back();
        auto* parent=at(root,parentPath);
        auto& children=parent->obj.at("children").arr;
        if (children.size()<2) {error="Mindestens ein Kind ist erforderlich";return false;}
        children.erase(children.begin()+static_cast<std::ptrdiff_t>(index)); break;
    }
    }
    fuhgame::project::ConditionDocument validated;
    if (!fuhgame::project::decodeConditionStructure(document,validated,error)) return false;
    args=editor_quest::batch({field.compare(0,6,"quest.")==0?editor_quest::operation("set_triggers","values",graph.at("triggers")):
        editor_quest::operation("node_replace","node",*editor_quest::find(graph.at("nodes"),guardId))});
    return true;
}
} // namespace editor_condition
