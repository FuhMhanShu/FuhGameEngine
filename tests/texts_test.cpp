// The texts of a game in two languages, how the menu changes between them, and what happens with broken files.
#include <fuhgame/runtime/play_menu.hpp>
#include <fuhgame/runtime/texts.hpp>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

using namespace fuhgame::runtime;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { ++failures; std::cerr << "FAIL: " << what << '\n'; }
}
void write(const std::filesystem::path& file, const std::string& content) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::trunc) << content;
}
} // namespace

int main() {
    const auto game = std::filesystem::temp_directory_path() / "fuhgame_texts_test";
    std::filesystem::remove_all(game);
    std::string error;
    check(loadTexts(game, error) && languages().empty() && language() == "de", "a game without texts/");
    check(text("engine.menu.play") == "Spielen" && text("Nachtwache") == "Nachtwache", "the engine speaks German, plain words stay");
    check(!setLanguage("en"), "nothing to choose");

    write(game / "texts/languages.json", R"({"default": "de", "names": {"de": "Deutsch", "en": "English", "fr": "Francais"}})");
    write(game / "texts/de.json", R"({"game.name": "Nachtwache", "price": "Kostet {gold} Gold, {gold}!", "wolves.one": "Ein Wolf", "wolves.other": "{count} Wölfe in {place}", "only": "nur hier", "engine.menu.play": "Los"})");
    write(game / "texts/en.json", R"({"game.name": "Night Watch", "price": "Costs {gold} gold, {gold}!", "wolves.one": "One wolf", "wolves.other": "{count} wolves in {place}", "engine.menu.play": "Go"})");
    write(game / "texts/fr.json", R"({"game.name": "Garde"})");
    check(loadTexts(game, error) && languages().size() == 3 && languages()[0].id == "de" && language() == "de", "the default language first");
    check(text("engine.menu.play") == "Los", "a game may replace what the engine says");
    check(text("price", {{"gold", "{count}"}}) == "Kostet {count} Gold, {count}!", "a value is not read again");
    check(text("price", {{"iron", 3}}) == "Kostet {gold} Gold, {gold}!", "what nobody gives stays visible");
    check(textOf("wolves", 1) == "Ein Wolf" && textOf("wolves", 3, {{"place", "Adorf"}}) == "3 Wölfe in Adorf", "one and many");
    check(setLanguage("en") && text("game.name") == "Night Watch" && text("engine.menu.quit") == "Quit", "English, game and engine");
    check(text("only") == "nur hier" && hasText("only") && !hasText("nowhere"), "missing: from the default language");
    check(!setLanguage("xx") && language() == "en", "an unknown language changes nothing");
    check(setLanguage("fr") && text("engine.menu.quit") == "Quit" && text("price") == "Kostet {gold} Gold, {gold}!", "a language the engine does not know");

    constexpr TextKey name{"game.name"};
    setLanguage("en");
    check(std::string(name) == "Night Watch" && text("price", {{"gold", name}}) == "Costs Night Watch gold, Night Watch!" && TextKey().str().empty(), "a key in a table");
    write(game / "texts/en/more.json", R"({"more": "More"})");
    check(loadTexts(game, error) && setLanguage("en") && text("more") == "More" && text("price", {{"gold", 1}}) == "Costs 1 gold, 1!", "several files");
    write(game / "texts/en/more.json", R"({"price": "again"})");
    check(!loadTexts(game, error) && error.find("more.json") != std::string::npos && error.find("price") != std::string::npos, "a key twice");
    error.clear();
    std::filesystem::remove_all(game / "texts/en");
    check(loadTexts(game, error), "and well again");

    // The menu.
    setLanguage("de");
    PlayMenu menu;
    menu.openTitle("game.name", true);
    const auto count = menu.items().size();
    check(menu.title() == "Nachtwache", "the name may be a key");
    menu.setLanguage("Deutsch");
    menu.openTitle("game.name", true);
    check(menu.items().size() == count + 1, "one more item");
    const auto at = std::find_if(menu.items().begin(), menu.items().end(), [](const auto& item) { return item.action == MenuAction::Language; });
    check(at != menu.items().end() && at->label == "Sprache: Deutsch", "names the language");
    const int index = int(at - menu.items().begin());
    check(menu.select(index) && menu.activate() == MenuAction::Language && menu.open(), "stays open");
    setLanguage("en");
    menu.setLanguage("English");
    menu.relabel();
    check(menu.title() == "Night Watch" && menu.items()[0].label == "Go" && menu.items()[std::size_t(index)].label == "Language: English" &&
          menu.selected() == index && menu.items()[1].enabled, "everything anew, same place");
    menu.openPause(false, false);
    setLanguage("de");
    menu.relabel();
    check(menu.title() == "Pause" && menu.items()[1].label == "Speichern" && !menu.items()[1].enabled && !menu.items()[2].enabled, "the pause menu too");

    // The choice of the player.
    check(saveLanguage(game / "saves", "en") && wantedLanguage(game / "saves") == "en", "kept");

    // Reading while the language changes.
    std::atomic<bool> stop{false}, wrong{false};
    std::thread reader([&] {
        while (!stop) {
            const auto name = text("game.name");
            if (name != "Nachtwache" && name != "Night Watch") wrong = true;
        }
    });
    for (int i = 0; i < 500; ++i) setLanguage(i % 2 ? "de" : "en");
    stop = true;
    reader.join();
    check(!wrong, "from another thread");

    // Broken files name themselves.
    write(game / "texts/en.json", R"({"price": 3})");
    check(!loadTexts(game, error) && error.find("en.json") != std::string::npos && error.find("price") != std::string::npos, "no text");
    error.clear();
    std::filesystem::remove(game / "texts/en.json");
    check(!loadTexts(game, error) && error.find("en.json") != std::string::npos, "file missing");
    error.clear();
    write(game / "texts/languages.json", R"({"default": "it", "names": {"de": "Deutsch"}})");
    check(!loadTexts(game, error) && !error.empty(), "default not offered");

    std::filesystem::remove_all(game);
    if (failures == 0) std::cout << "texts: ok\n";
    return failures == 0 ? 0 : 1;
}
