// The switches of the picture: list, text, file and the page "Grafik" of the menu.
#include <fuhgame/runtime/graphics_options.hpp>
#include <fuhgame/runtime/play_hud.hpp>
#include <fuhgame/hud/comfort.hpp>
#include <fuhgame/runtime/play_menu.hpp>

#include <cmath>
#include <fstream>
#include <iostream>
#include <set>

int main() {
    using namespace fuhgame::runtime;
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { std::cerr << "FAILED: " << what << '\n'; ++failures; } };
    for (const bool high : {false, true}) {
        const auto options = graphicsOptions(high);
        std::set<std::string> ids;
        for (const auto& option : options) { ids.insert(option.id); check(option.on == !(!high && option.id == "smoothing") && !option.label.empty(), "on at first, but for the dear one of the standard picture"); }
        check(ids.size() == options.size() && ids.count("shadows") && ids.count("particles") && ids.count("automatic"), "each id once");
    }
    auto options = graphicsOptions(false);
    std::string error;
    check(changeGraphics(options, "all=off,sky=on", error) && isOn(options, "sky") && !isOn(options, "shadows") && !isOn(options, "nothing"), "from a text");
    check(changeGraphics(options, "effects=30", error) && shareOf(options, "effects") == 0.3f && !changeGraphics(options, "effects=45", error), "the amount of particles in steps");
    const auto before = options;
    check(!changeGraphics(options, "shadows=on,moon=on", error) && options == before && error.find("haze") != std::string::npos, "unknown names change nothing");
    check(!changeGraphics(options, "shadows=maybe", error) && !changeGraphics(options, "shadows", error), "only on or off");

    const auto folder = std::filesystem::temp_directory_path() / "fuhgame-graphics-test";
    std::filesystem::remove_all(folder);
    auto read = graphicsOptions(false);
    loadGraphics(folder, false, read);
    check(read == graphicsOptions(false), "no file yet");
    check(saveGraphics(folder, false, options), "saved");
    std::ofstream(folder / "graphics.cfg", std::ios::app) << "standard.later off\nstandard.haze broken\n";
    auto high = graphicsOptions(true);
    changeGraphics(high, "grass=off", error);
    check(saveGraphics(folder, true, high), "saved for the other renderer");
    loadGraphics(folder, false, read);
    check(isOn(read, "sky") && !isOn(read, "shadows") && isOn(read, "haze"), "read again, a broken line counts as nothing");
    auto again = graphicsOptions(true);
    loadGraphics(folder, true, again);
    check(!isOn(again, "grass") && isOn(again, "shadows"), "each renderer keeps its own");
    std::ifstream file(folder / "graphics.cfg");
    const std::string all{std::istreambuf_iterator<char>(file), {}};
    check(all.find("standard.later off") != std::string::npos, "lines of other versions stay");
    check(!wantsSimpleGraphics(folder), "the game chooses the renderer until the player does");
    high.push_back(simpleGraphics(true));
    check(changeGraphics(high, "all=off", error) && isOn(high, "simple"), "all= leaves the renderer alone");
    check(saveGraphics(folder, true, high) && wantsSimpleGraphics(folder), "one choice for both renderers");
    check(!wantsFullscreen(folder), "a window until the player chooses");
    high.push_back(fullscreenOption(true));
    check(changeGraphics(high, "all=off", error) && isOn(high, "fullscreen") && saveGraphics(folder, true, high) && wantsFullscreen(folder) &&
          wantsSimpleGraphics(folder), "fullscreen is one choice for both renderers too");
    std::filesystem::remove_all(folder);

    PlayMenu menu;
    menu.openPause(false);
    const auto plain = menu.items().size();
    menu.setGraphics(graphicsOptions(false));
    menu.openPause(false);
    check(menu.items().size() == plain + 1 && menu.items()[plain - 1].action == MenuAction::Graphics, "offered above the last item");
    check(menu.select(int(plain) - 1) && menu.activate() == MenuAction::None && menu.onGraphicsPage() && menu.title() == "Grafik", "opens the page");
    check(menu.items().size() == graphicsOptions(false).size() + 1 && menu.items()[0].label == "Schatten: an" && menu.onSwitch(), "one switch each");
    check(menu.activate() == MenuAction::Toggle && !isOn(menu.graphics(), "shadows") && menu.items()[0].label == "Schatten: aus", "switches");
    menu.setCanLoad(true);
    check(menu.back() == MenuAction::None && menu.open() && !menu.onGraphicsPage() && menu.title() == "Pause" && menu.selected() == int(plain) - 1, "Esc leads back");
    check(menu.items()[2].enabled, "what changed meanwhile counts");
    menu.openGraphicsPage();
    menu.move(-1);
    check(menu.activate() == MenuAction::None && !menu.onGraphicsPage(), "so does the last item");
    auto most = graphicsOptions(true);
    most.push_back(simpleGraphics(false));
    most.push_back(fullscreenOption(false));
    menu.setGraphics(most);
    menu.openTitle("Spiel", false, {"Karte: jemand"});
    menu.openGraphicsPage();
    check(menu.credits().empty(), "no credits on the page");
    for (const auto [w, h] : {std::pair{960, 540}, {1280, 720}, {640, 360}}) {
        const auto rects = menuItemRects(menu, w, h, std::max(1.f, float(h) / 540.f));
        bool fits = rects.size() == menu.items().size() && rects.back().y + rects.back().h < float(h);
        for (std::size_t i = 1; i < rects.size(); ++i) 
            for (std::size_t k = 0; k < i; ++k) fits = fits && (rects[i].y >= rects[k].y + rects[k].h || rects[k].y >= rects[i].y + rects[i].h || std::abs(rects[i].x - rects[k].x) >= rects[k].w);
        check(fits || h < 540, "all switches fit");
    }
    menu.close();
    check(!menu.onGraphicsPage() && !menu.open(), "closed");
    // Reading and seeing: a page of its own, explained, and all settings together once there are many.
    auto comfort = comfortOptions();
    check(shareOf(comfort, "textsize") == 1.f && isOn(comfort, "flashes") && isOn(comfort, "camerareactions") && isOn(comfort, "hitstop") && !isOn(comfort, "clearcolours"), "as before at first");
    check(changeGraphics(comfort, "textsize=130,clearcolours=on,flashes=off,camerareactions=off,hitstop=off", error) && std::abs(shareOf(comfort, "textsize") - 1.3f) < 1e-5f, "by text");
    check(saveComfort(folder, comfort), "kept");
    auto kept = comfortOptions();
    loadComfort(folder, kept);
    check(kept == comfort && !isOn(kept, "camerareactions") && !isOn(kept, "hitstop"), "for the next start, camera option preserved");
    std::filesystem::remove_all(folder);
    PlayMenu grouped;
    grouped.setComfort(comfortOptions());
    grouped.setGraphics(graphicsOptions(false));
    grouped.setVolumes(7, 10);
    grouped.openPause(true);
    const auto settings = grouped.items().size() - 2;
    check(grouped.items().size() == 6 && grouped.items()[settings].action == MenuAction::Settings, "one item for all settings");
    check(grouped.select(int(settings)) && grouped.activate() == MenuAction::None && grouped.onSettingsPage() && grouped.items().size() == 5, "opens them");
    check(grouped.select(2) && grouped.adjust(-1) && grouped.musicVolume() == 6 && grouped.items()[2].label == "Musik: 60 %", "volumes work there");
    check(grouped.select(0) && grouped.activate() == MenuAction::None && grouped.onComfortPage() && !grouped.help().empty() && grouped.items()[0].label == "Größe der Anzeige: 100 %", "a page behind the page, with a sentence");
    check(grouped.activate() == MenuAction::Toggle && shareOf(grouped.comfort(), "textsize") > 1.1f && isOn(grouped.graphics(), "shadows"), "changes that and not the graphics");
    check(grouped.select(3) && grouped.activate() == MenuAction::Toggle && !isOn(grouped.comfort(), "camerareactions") && isOn(grouped.comfort(), "flashes"), "camera reaction is independently switchable");
    check(grouped.select(4) && grouped.activate() == MenuAction::Toggle && !isOn(grouped.comfort(), "hitstop") && isOn(grouped.comfort(), "flashes"), "hitstop independently switchable");
    grouped.select(0);
    grouped.setCanLoad(false);
    grouped.relabel();
    check(grouped.onComfortPage() && grouped.selected() == 0, "written anew in the same place");
    check(grouped.back() == MenuAction::None && grouped.onSettingsPage() && grouped.back() == MenuAction::None && !grouped.onSettingsPage() && !grouped.items()[2].enabled && grouped.selected() == int(settings), "back in two steps");
    {
        using namespace fuhgame::hud;
        setComfort({1.3f, true, true});
        const auto style = comfortable({});
        check(std::abs(style.size - 1.3f) < 1e-5f && style.good.z > style.good.y && style.danger.x > style.danger.z, "bigger, blue and orange");
        check(fitLight(true).z > fitLight(true).y && fitLight(false).x > .3f, "in the world too");
        setComfort({});
        check(fitLight(true).y > fitLight(true).z && comfortable({}).size == 1.f, "and as before");
    }

    // The resolution is a choice, not a switch.
    auto sharp = graphicsOptions(true);
    check(resolutionShare(sharp) == 0.f, "automatic at first");
    check(changeGraphics(sharp, "resolution=75", error) && std::abs(resolutionShare(sharp) - 0.75f) < 1e-5f, "a share of the window");
    check(changeGraphics(sharp, "resolution=150", error) && resolutionShare(sharp) == 1.5f, "more pixels than the window");
    check(changeGraphics(sharp, "resolution=75", error), "and back");
    check(!changeGraphics(sharp, "resolution=33", error) && std::abs(resolutionShare(sharp) - 0.75f) < 1e-5f, "only what is offered");
    check(saveGraphics(folder, true, sharp), "saved");
    auto later = graphicsOptions(true);
    loadGraphics(folder, true, later);
    check(std::abs(resolutionShare(later) - 0.75f) < 1e-5f, "kept for the next start");
    if (failures) std::cerr << failures << " checks failed\n";
    return failures ? 1 : 0;
}
