#pragma once

/// @file texts.hpp
/// @brief Every text a player reads, by key and in the language of the player. The engine brings its own texts in
/// German and English; a game adds a folder texts/ with languages.json and one file per language:
///
///     texts/languages.json   {"default": "de", "names": {"de": "Deutsch", "en": "English"}}
///     texts/de.json          {"shop.price": "Kostet {gold} Gold", "wolves.one": "Ein Wolf", "wolves.other": "{count} Wölfe"}
///
/// A key missing in one language is taken from the default language, a key missing everywhere shows itself. GL-free.
/// So the texts in the data of a game (modes, credits, name) may be keys or plain words, the engine shows both.
/// Reading is safe from every thread, also while the language changes.

#include <cstddef>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace fuhgame::runtime {

struct Language { std::string id, name; }; ///< "en", "English"

/// Reads texts/ of a game folder. Without it only the engine's own texts are there and nothing can be chosen.
bool loadTexts(const std::filesystem::path& game, std::string& error);
/// The languages the game offers, the default one first; empty without texts/.
const std::vector<Language>& languages();
/// Unknown ids change nothing and return false.
bool setLanguage(const std::string& id);
std::string language();

/// What stands in for {name}: words or a whole number.
struct TextValue {
    std::string words;
    TextValue(std::string value) : words(std::move(value)) {}
    TextValue(const char* value) : words(value) {}
    template <class Number, std::enable_if_t<std::is_integral_v<Number>, int> = 0>
    TextValue(Number value) : words(std::to_string(value)) {}
};
using TextValues = std::initializer_list<std::pair<const char*, TextValue>>;
std::string text(const std::string& key);
/// Puts the values where {name} stands.
std::string text(const std::string& key, TextValues values);
/// "key.one" or "key.other", with {count}.
std::string textOf(const std::string& key, long count, TextValues values = {});
bool hasText(const std::string& key);

/// What the player chose (language.cfg beside the save games), else the language of the system, else "".
std::string wantedLanguage(const std::filesystem::path& folder);
bool saveLanguage(const std::filesystem::path& folder, const std::string& id);

} // namespace fuhgame::runtime
