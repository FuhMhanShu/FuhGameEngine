#include <fuhgame/editor/session.hpp>
#include "../project/document_validation.hpp"

namespace fuhgame::editor {
using namespace project::detail;
namespace io = fuhglgraphics::io;

namespace {
constexpr std::size_t maxLine = 65536;
Json obj(std::initializer_list<std::pair<const std::string, Json>> members) {
    auto value = objectValue(); value.obj = members; return value;
}
Json boolean(bool b) { Json value; value.type = Json::Type::Bool; value.boolean = b; return value; }
Json arr(std::initializer_list<Json> members) { auto value = arrayValue(); value.arr = members; return value; }
Json str(const std::string& value) { return stringValue(value); }
Json rpc(const Json& id, const char* field, Json value) {
    return obj({{"jsonrpc", str("2.0")}, {"id", id}, {field, std::move(value)}});
}
std::string errorResponse(const Json& id, int code, const std::string& message) {
    return io::writeJson(rpc(id, "error", obj({{"code", numberValue(code)}, {"message", str(message)}})), 0);
}
Json schema(Json properties, Json required) {
    return obj({{"type", str("object")}, {"properties", properties}, {"required", required},
                {"additionalProperties", boolean(false)}});
}
}
Json toolCatalog() {
    auto tools = arrayValue();
    const auto empty = schema(objectValue(), arrayValue());
    const auto id = obj({{"type", str("string")}});
    const auto idSchema = schema(obj({{"id", id}}), arr({str("id")}));
    const auto triple = obj({{"type", str("array")}, {"items", obj({{"type", str("number")}})},
        {"minItems", numberValue(3)}, {"maxItems", numberValue(3)}});
    const auto transform = schema(obj({{"id", id}, {"translation", triple}, {"rotation-degrees", triple},
        {"scale", triple}}), arr({str("id"), str("translation"), str("rotation-degrees"), str("scale")}));
    auto add = [&](const char* name, const char* description, const Json& input) {
        tools.arr.push_back(obj({{"name", str(name)}, {"description", str(description)}, {"inputSchema", input}}));
    };
    add("project_info", "Read manifest metadata, asset availability and dirty state.", empty);
    add("level_list", "List resolved placements and current selection.", empty);
    add("level_select", "Select an existing placement by stable ID.", idSchema);
    add("level_inspect", "Read a placement and its native prefab entity IDs.", idSchema);
    add("level_set_transform", "Replace a placement's complete local TRS; generated content becomes a hybrid override.", transform);
    const auto step = obj({{"type", str("object")}, {"properties", obj({{"tool", obj({{"type", str("string")},
        {"enum", arr({str("level_set_transform")})}})}, {"arguments", obj({{"type", str("object")}})}})},
        {"required", arr({str("tool")})}, {"additionalProperties", boolean(false)}});
    const auto batch = schema(obj({{"label", obj({{"type", str("string")}, {"maxLength", numberValue(128)}})},
        {"commands", obj({{"type", str("array")}, {"items", step}, {"minItems", numberValue(1)}, {"maxItems", numberValue(64)}})}}),
        arr({str("commands")}));
    add("command_batch", "Apply several edit tools as one transaction: all succeed and form one undo step, or nothing changes.", batch);
    add("command_undo", "Undo one document edit (a batch counts as one).", empty);
    add("command_redo", "Redo one document edit (a batch counts as one).", empty);
    add("command_history", "Read undo depth, the execute/undo/redo log and the replay records of applied edits.", empty);
    add("project_save", "Explicitly save the current authored start level to its manifest path.", empty);
    return tools;
}
std::string handleMcpLine(Session& session, const std::string& line) {
    Json request;
    std::string error;
    if (line.size() > maxLine || !io::parseJson(line, request, &error) || !uniqueObjectKeys(line, error))
        return errorResponse({}, -32700, "Invalid or oversized JSON");
    const auto& id = request.at("id");
    if (!request.isObject() || request.at("jsonrpc").asString() != "2.0" ||
        !request.at("method").isString() || !(id.isNull() || id.isString() || id.isNumber()))
        return errorResponse({}, -32600, "Invalid request");
    // Notifications never execute a mutating command or return a response.
    if (!request.contains("id")) return {};
    const auto method = request.at("method").str;
    const auto& params = request.at("params");
    Json result;
    if (method == "initialize") {
        result = obj({{"protocolVersion", str("2024-11-05")}, {"capabilities", obj({{"tools", objectValue()}})},
            {"serverInfo", obj({{"name", str("FuhGameEditor")}, {"version", str("0.1.0")}})}});
    } else if (method == "ping") result = objectValue();
    else if (method == "tools/list") result = obj({{"tools", toolCatalog()}});
    else if (method == "tools/call") {
        if (!params.isObject() || !params.at("name").isString())
            return errorResponse(id, -32602, "Expected tool name");
        const auto arguments = params.contains("arguments") ? params.at("arguments") : objectValue();
        Json response;
        const bool ok = session.call(params.at("name").str, arguments, response, error);
        result = obj({{"isError", boolean(!ok)}, {"content", arr({obj({{"type", str("text")},
            {"text", str(ok ? io::writeJson(response, 0) : error)}})})}});
    } else return errorResponse(id, -32601, "Method not found");
    return io::writeJson(rpc(id, "result", std::move(result)), 0);
}
void serveMcp(Session& session, std::istream& input, std::ostream& output) {
    // Limit memory even if a client supplies a line without a newline.
    std::string line;
    bool oversized = false;
    auto reply = [&] {
        const auto response = oversized ? errorResponse({}, -32700, "Request too large") : handleMcpLine(session, line);
        if (!response.empty()) output << response << '\n' << std::flush;
        line.clear(); oversized = false;
    };
    for (char ch; input.get(ch);) {
        if (ch == '\n') reply();
        else if (line.size() < maxLine) line.push_back(ch);
        else oversized = true;
    }
    if (!line.empty() || oversized) reply();
}
} // namespace fuhgame::editor
