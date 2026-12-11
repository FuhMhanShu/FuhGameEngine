#pragma once

// Internal helpers shared by project document loaders. Not part of the SDK.
#include <fuhglgraphics/io/json.hpp>
#include <initializer_list>
#include <set>
#include <string_view>
#include <vector>

namespace fuhgame::project::detail {
using fuhglgraphics::io::Json;

inline bool fail(std::string& error, const std::string& message) {
    error = message;
    return false;
}

// Lowercase ASCII identifiers deliberately avoid platform-dependent case folding.
inline bool validId(std::string_view value) {
    if (value.empty() || value.size() > 128) return false;
    for (const char c : value) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
              c == '-' || c == '_' || c == '.')) return false;
    }
    return value != "." && value != "..";
}

inline bool validText(const std::string& value, std::size_t limit) {
    if (value.empty() || value.size() > limit) return false;
    bool visible = false;
    for (std::size_t index = 0; index < value.size();) {
        const auto first = static_cast<unsigned char>(value[index++]);
        if (first < 32 || first == 127) return false;
        if (first != ' ') visible = true;
        if (first < 128) continue;
        // Reject malformed UTF-8, overlong encodings, surrogates and
        // values outside the Unicode scalar range.
        int continuationCount = 0;
        unsigned char lower = 0x80, upper = 0xbf;
        if (first >= 0xc2 && first <= 0xdf) continuationCount = 1;
        else if (first >= 0xe0 && first <= 0xef) {
            continuationCount = 2;
            if (first == 0xe0) lower = 0xa0;
            if (first == 0xed) upper = 0x9f;
        } else if (first >= 0xf0 && first <= 0xf4) {
            continuationCount = 3;
            if (first == 0xf0) lower = 0x90;
            if (first == 0xf4) upper = 0x8f;
        } else return false;
        for (int count = 0; count < continuationCount; ++count) {
            if (index == value.size()) return false;
            const auto next = static_cast<unsigned char>(value[index++]);
            if (next < lower || next > upper) return false;
            lower = 0x80;
            upper = 0xbf;
        }
    }
    return visible;
}

inline Json stringValue(const std::string& value) {
    Json result;
    result.type = Json::Type::String;
    result.str = value;
    return result;
}

inline Json objectValue() { Json result; result.type = Json::Type::Object; return result; }
inline Json arrayValue() { Json result; result.type = Json::Type::Array; return result; }

inline bool exactFields(const Json& value, std::initializer_list<const char*> fields) {
    if (!value.isObject() || value.size() != fields.size()) return false;
    for (const auto* field : fields) if (!value.contains(field)) return false;
    return true;
}

// The upstream JSON parser accepts duplicate object keys (last value wins).
// On already parsed, syntactically valid JSON, examine only quoted member
// names and object boundaries. Decode escapes with the same parser so e.g.
// "name" and "\u006eame" cannot silently overwrite one another.
inline bool uniqueObjectKeys(const std::string& json, std::string& error) {
    std::vector<std::set<std::string>> objects;
    for (std::size_t index = 0; index < json.size(); ++index) {
        if (json[index] == '{') objects.emplace_back();
        else if (json[index] == '}') objects.pop_back();
        else if (json[index] == '"') {
            const auto begin = index++;
            while (index < json.size() && json[index] != '"') {
                if (json[index] == '\\') ++index;
                ++index;
            }
            auto next = index + 1;
            while (next < json.size() && (json[next] == ' ' || json[next] == '\t' ||
                   json[next] == '\r' || json[next] == '\n')) ++next;
            if (next < json.size() && json[next] == ':') {
                Json key;
                if (objects.empty() ||
                    !fuhglgraphics::io::parseJson(json.substr(begin, index - begin + 1), key, &error))
                    return fail(error, "Invalid project JSON member name");
                if (!objects.back().insert(key.str).second)
                    return fail(error, "Duplicate project JSON member: " + key.str);
            }
        }
    }
    return true;
}

inline Json numberValue(double value) {
    Json result;
    result.type = Json::Type::Number;
    result.number = value;
    return result;
}

} // namespace fuhgame::project::detail
