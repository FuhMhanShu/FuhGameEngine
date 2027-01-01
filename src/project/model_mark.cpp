#include <fuhgame/project/model_mark.hpp>
#include "document_validation.hpp"

#include <algorithm>
#include <cmath>

namespace fuhgame::project {
using namespace detail;

bool ModelMark::valid() const noexcept {
    if (!std::isfinite(at) || at < 0.0 || at >= 1.0 || (effect.empty() && sound.empty())) return false;
    for (const auto* name : {&effect, &sound, &socket}) if (name->size() > 128) return false;
    return std::all_of(offset.begin(), offset.end(), [](double v) { return std::isfinite(v) && std::abs(v) <= maxOffset; });
}

bool ModelMark::operator==(const ModelMark& other) const {
    return at == other.at && effect == other.effect && sound == other.sound && socket == other.socket && offset == other.offset && follow == other.follow;
}

bool decodeModelMarks(const Json& value, std::vector<ModelMark>& output, std::string& error) {
    if (!value.isArray() || value.size() > ModelMark::maxPerModel) return fail(error, "Marks are a list of at most 16 entries");
    std::vector<ModelMark> marks;
    for (const auto& item : value.arr) {
        ModelMark mark;
        bool good = item.isObject() && item.at("at").isNumber();
        if (good) for (const auto& [name, field] : item.obj) {
            if (name == "at") mark.at = field.number;
            else if (name == "effect" && field.isString()) mark.effect = field.str;
            else if (name == "sound" && field.isString()) mark.sound = field.str;
            else if (name == "socket" && field.isString()) mark.socket = field.str;
            else if (name == "follow" && field.isBool()) mark.follow = field.boolean;
            else if (name == "offset" && field.isArray() && field.size() == 3 && field[0].isNumber() && field[1].isNumber() && field[2].isNumber())
                mark.offset = {{field[0].number, field[1].number, field[2].number}};
            else good = false;
        }
        if (!good || !mark.valid()) return fail(error, "A mark takes at (0 to below 1), effect and/or sound, socket, offset (three metres) and follow");
        marks.push_back(std::move(mark));
    }
    std::stable_sort(marks.begin(), marks.end(), [](const auto& a, const auto& b) { return a.at < b.at; });
    output = std::move(marks);
    return true;
}

Json encodeModelMarks(const std::vector<ModelMark>& marks) {
    auto list = arrayValue();
    for (const auto& mark : marks) {
        auto item = objectValue();
        item.obj["at"] = numberValue(mark.at);
        if (!mark.effect.empty()) item.obj["effect"] = stringValue(mark.effect);
        if (!mark.sound.empty()) item.obj["sound"] = stringValue(mark.sound);
        if (!mark.socket.empty()) item.obj["socket"] = stringValue(mark.socket);
        if (mark.offset != ModelMark{}.offset) {
            auto offset = arrayValue();
            for (double part : mark.offset) offset.arr.push_back(numberValue(part));
            item.obj["offset"] = std::move(offset);
        }
        if (mark.follow) { Json yes; yes.type = Json::Type::Bool; yes.boolean = true; item.obj["follow"] = yes; }
        list.arr.push_back(std::move(item));
    }
    return list;
}

} // namespace fuhgame::project
