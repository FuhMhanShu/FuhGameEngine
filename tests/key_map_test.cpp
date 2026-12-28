// Keys the player chooses: names, swapping, the page in the menu, the file, and what texts say.
#include <fuhgame/project/game_definition.hpp>
#include <fuhgame/runtime/key_map.hpp>
#include <fuhgame/runtime/play_hud.hpp>
#include <fuhgame/runtime/play_menu.hpp>
#include <fuhgame/runtime/texts.hpp>

#include <fuhglgraphics/io/json.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>

using namespace fuhgame::runtime;
using fuhgl::Key;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { ++failures; std::cerr << "FAIL: " << what << '\n'; }
}
} // namespace

int main() {
    check(keyId(Key::N) == "n" && keyId(Key::F5) == "f5" && keyId(Key::Digit7) == "7" && keyFromId("pageup") == Key::PageUp && keyFromId("f12") == Key::F12, "names in files");
    check(keyId(Key::Escape).empty() && keyId(Key::Enter).empty() && keyId(Key::F11).empty() && !keyFromId("") && !keyFromId("nonsense"), "keys that stay");
    check(keyName(Key::N) == "N" && keyName(Key::Space) == "Leertaste" && keyName(Key::Tab) == "Tab", "names on the key");
    for (int key = 1; key <= int(Key::F12); ++key)
        if (const auto id = keyId(Key(key)); !id.empty()) check(keyFromId(id) == Key(key) && !keyName(Key(key)).empty(), "there and back");

    KeyMap keys;
    keys.add("n", "Nacht");
    keys.add("m", "Karte");
    keys.add("f5", "Speichern");
    keys.add("n", "noch einmal");
    keys.add("nonsense", "nie");
    check(keys.controls().size() == 3, "unknown and repeated ones are left out");
    check(keys.meaning(Key::N) == Key::N && keys.meaning(Key::P) == Key::P, "at first");
    check(text("Starte mit {key:n}, dann {key:q}") == "Starte mit N, dann Q", "texts without a choice");
    check(keys.choose(0, Key::P) && keys.meaning(Key::P) == Key::N && keys.meaning(Key::N) == Key::Unknown, "moved, the old key is free");
    keys.announce();
    check(text("Starte mit {key:n}") == "Starte mit P" && text("{key:n} {count}", {{"count", 2}}) == "P 2", "texts follow");
    check(keys.choose(1, Key::P) && keys.meaning(Key::P) == Key::M && keys.meaning(Key::M) == Key::N, "taken: the two swap");
    check(!keys.choose(0, Key::Escape) && !keys.choose(9, Key::Q), "not this one");
    keys.choose(2, Key::Space);
    const auto unique = [&] { std::set<int> all; for (const auto& one : keys.controls()) all.insert(int(one.chosen)); return all.size() == keys.controls().size(); };
    check(unique(), "never two on one key");

    const auto folder = std::filesystem::temp_directory_path() / "fuhgame_key_map_test";
    std::filesystem::remove_all(folder);
    check(keys.save(folder), "saved");
    KeyMap again;
    for (const char* key : {"n", "m", "f5"}) again.add(key, key);
    again.load(folder);
    check(again.meaning(Key::P) == Key::M && again.meaning(Key::M) == Key::N && again.meaning(Key::Space) == Key::F5, "read back");
    { std::ofstream file(folder / "controls.cfg"); file << "n q\nm q\nold x\nf5 escape\nf5"; }
    keys.reset();
    keys.load(folder);
    check(unique() && keys.meaning(Key::Q) == Key::M && keys.meaning(Key::F5) == Key::F5, "a broken file gives no key twice");
    std::filesystem::remove_all(folder);
    keys.reset();
    keys.announce();

    PlayMenu menu;
    menu.openPause(true);
    const auto plain = menu.items().size();
    menu.setControls(keys.controls());
    menu.openPause(true);
    check(menu.items().size() == plain + 1 && menu.select(int(plain) - 1) && menu.activate() == MenuAction::None && menu.onControlsPage() && !menu.onGraphicsPage(), "opens the page");
    check(menu.items().size() == 5 && menu.items()[0].label == "Nacht: N" && menu.items()[2].label == "Speichern: F5", "one item each");
    check(menu.activate() == MenuAction::Assign && menu.assigning() == 0 && menu.items()[0].label == "Nacht: ...", "waits for a key");
    check(menu.back() == MenuAction::None && menu.onControlsPage() && menu.assigning() < 0 && menu.items()[0].label == "Nacht: N", "Esc cancels only that");
    menu.activate();
    check(menu.select(1) && menu.assigning() < 0, "so does another item");
    menu.select(0);
    menu.activate();
    keys.choose(0, Key::P);
    menu.stopAssigning();
    menu.setControls(keys.controls());
    check(menu.items()[0].label == "Nacht: P", "shows the new one");
    check(menu.select(3) && menu.activate() == MenuAction::Defaults && menu.onControlsPage(), "reset stays there");
    check(menu.back() == MenuAction::None && menu.open() && !menu.onControlsPage() && menu.title() == "Pause", "back");

    std::vector<Control> many(28, Control{"Wetter durchschalten", Key::Space, Key::RightControl});
    menu.setControls(many);
    menu.openPause(true);
    menu.openControlsPage();
    for (const auto [w, h] : {std::pair{960, 540}, {1280, 720}, {1280, 800}}) {
        const auto rects = menuItemRects(menu, w, h, float(h) / 540.f);
        bool fits = rects.size() == 30 && rects.back().y + rects.back().h <= float(h) - 20.f;
        for (std::size_t i = 0; i < rects.size(); ++i)
            for (std::size_t k = 0; k < i; ++k)
                fits = fits && (rects[i].y >= rects[k].y + rects[k].h || rects[k].y >= rects[i].y + rects[i].h || rects[i].x >= rects[k].x + rects[k].w || rects[k].x >= rects[i].x + rects[i].w);
        check(fits, "a long list fits");
    }

    using namespace fuhgame::project;
    const auto read = [](const std::string& controls, GameDefinition& game, std::string& error) {
        fuhglgraphics::io::Json json;
        return fuhglgraphics::io::parseJson("{\"formatVersion\":1,\"controls\":" + controls + "}", json, &error) && parseGameDefinition(json, game, error);
    };
    GameDefinition game;
    std::string error;
    check(read(R"([{"key":"n","title":"Nacht"},{"key":"f5","title":"Speichern"}])", game, error) && game.controls.size() == 2 && game.controls[1].key == "f5", "from game.json");
    check(!read(R"([{"key":"n","title":"Nacht"},{"key":"n","title":"Tag"}])", game, error) && error.find("twice") != std::string::npos, "one key twice");
    check(!read(R"([{"key":"n"}])", game, error), "without a title");

    if (failures == 0) std::cout << "key map: ok\n";
    return failures == 0 ? 0 : 1;
}
