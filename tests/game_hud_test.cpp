#include <fuhgame/hud/game_hud.hpp>

#include <cmath>
#include <iostream>

using namespace fuhgame::hud;

int main(int argc, char** argv) {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { std::cerr << "FAIL " << what << '\n'; ++failures; } };
    // Pictures: ink outside, colour inside, nothing around.
    HudPainter painter(64);
    painter.ellipse({.5f, .5f}, {.3f, .3f}, {1.f, 0.f, 0.f});
    const auto picture = painter.picture("ball");
    const auto at = [&](float x, float y) { return &picture.rgba[std::size_t(int(y * 64.f) * 64 + int(x * 64.f)) * 4]; };
    check(picture.name == "ball" && picture.size == 64 && picture.rgba.size() == 64u * 64u * 4u, "picture size");
    check(at(.5f, .5f)[0] > 200 && at(.5f, .5f)[3] == 255, "filled");
    check(at(.815f, .5f)[0] < 60 && at(.815f, .5f)[3] > 200, "ink outline");
    check(at(.05f, .05f)[3] == 0, "transparent around");
    HudPainter roof(64);
    roof.polygon({{.2f, .8f}, {.5f, .2f}, {.8f, .8f}}, {0.f, 1.f, 0.f});
    const auto triangle = roof.picture("roof");
    check(triangle.rgba[std::size_t(38 * 64 + 32) * 4 + 1] > 200 && triangle.rgba[std::size_t(14 * 64 + 12) * 4 + 3] == 0, "polygon");

    const HudFont font = pixelHudFont();
    check(font.valid() && !HudFont{}.valid(), "built-in font");
    const char* const packed[] = {"//", "Dw=="};
    check(unpackHudCoverage(packed, 2) == std::vector<unsigned char>{255, 255, 255, 0, 255, 0}, "unpack a font");
    GameHud hud;
    hud.stocks = {{"game.wood", 0, {{0, "one"}, {10, "few"}, {30, "pile"}}, ""}, {"", 4, {{0, "gold"}}, "/5"}};
    hud.clock = HudClock{"sun", "Tag 1", "7 Uhr", 0.5f};
    hud.corner = {{"night", "moon", "Nacht"}};
    hud.modes = {{"build", "hammer", "Bauen", "B"}, {"hero", "sword", "Held", "H"}};
    hud.info = HudInfo{"hammer", "Platz 1", "Wähle etwas aus", 0.5f, "5/10"};
    for (int i = 0; i < 11; ++i) hud.actions.push_back({"card-" + std::to_string(i), "sword", "Karte"});
    hud.details = {"Schwert: +10 % Schaden", "Wams: +4 Leben"};
    hud.guide = HudGuide{"star", "Los geht es", "Klicke auf den Platz und baue etwas, das länger ist als eine einzige Zeile in diesem Feld.", 1, 5};
    hud.meters = {{"star", "Schwung", "7/10", 0.7f}, {"star", "Voll", "", 1.f, std::nullopt, {{"power-0", "star", "Eins"}, {"power-1", "star", "Zwei"}, {"power-2", "star", "Drei"}}}};
    hud.actions[0].cost = {{"game.wood", "one", 12.0}, {"game.iron", "bar", 1.0}};
    hud.actions[1].enabled = false;
    resolveHud(hud, [](const std::string& id) { return id == "game.wood" ? std::optional<double>(12.0) : std::nullopt; });
    check(hud.stocks[0].amount == 12.0 && hud.stocks[0].picture() == "few" && hud.stocks[1].amount == 4.0, "amounts choose the picture");
    check(hud.actions[0].cost[0].enough && !hud.actions[0].cost[1].enough, "what one can afford");

    for (const auto& [width, height] : {std::pair{960, 540}, {1920, 1080}, {1280, 1024}, {640, 480}, {2560, 1080}}) {
        const auto layout = layoutGameHud(hud, font, width, height);
        check(layout.actions.size() == HudStyle::mostCards, "as many cards as fit");
        std::vector<HudRect> all = layout.actions;
        for (const auto* list : {&layout.stocks, &layout.counters, &layout.corner}) all.insert(all.end(), list->begin(), list->end());
        all.insert(all.end(), layout.meters.begin(), layout.meters.end());
        for (const auto& rows : layout.meterButtons) all.insert(all.end(), rows.begin(), rows.end());
        check(layout.meterButtons[1].size() == 3, "a row per button of a meter");
        all.push_back(layout.info);
        all.push_back(layout.clock);
        all.push_back(layout.details);
        all.push_back(layout.guide);
        for (std::size_t i = 0; i < all.size(); ++i) {
            check(all[i].x >= 0.f && all[i].y >= 0.f && all[i].x + all[i].w <= float(width) + .5f && all[i].y + all[i].h <= float(height) + .5f, "inside the window");
            for (std::size_t k = i + 1; k < all.size(); ++k)
                check(all[i].x + all[i].w <= all[k].x || all[k].x + all[k].w <= all[i].x || all[i].y + all[i].h <= all[k].y || all[k].y + all[k].h <= all[i].y, "nothing overlaps");
        }
        const auto middle = [](const HudRect& r) { return std::pair{r.x + r.w * .5f, r.y + r.h * .5f}; };
        const auto [mx, my] = middle(layout.meterButtons[1][2]);
        const auto [px, py] = middle(layout.meters[0]);
        check(hudButtonAt(hud, layout, mx, my) == hudButton(hud, "power-2") && hudButton(hud, "power-2") && hudCovers(hud, layout, px, py), "click on the button of a meter");
        const auto [x, y] = middle(layout.actions[2]);
        const auto* hit = hudButtonAt(hud, layout, x, y);
        check(hit && hit->id == "card-2" && hudCovers(hud, layout, x, y), "click on a card");
        const auto [tx, ty] = middle(layout.modes[1]);
        check(hudButtonAt(hud, layout, tx, ty) == &hud.modes[1], "click on a tab");
        const auto [ix, iy] = middle(layout.info);
        check(!hudButtonAt(hud, layout, ix, iy) && hudCovers(hud, layout, ix, iy), "panels keep clicks from the world");
        const auto [gx, gy] = middle(layout.guide);
        check(hudCovers(hud, layout, gx, gy), "the guide keeps clicks too");
        check(!hudCovers(hud, layout, float(width) * .5f, float(height) * .5f), "the middle belongs to the world");
    }
    const auto normal = layoutGameHud(hud, font, 1920, 1080);
    hud.style.size = 1.5f;
    check(layoutGameHud(hud, font, 1920, 1080).info.w > normal.info.w * 1.4f, "style scales the layout");
    check(hudButton(hud, "hero") == &hud.modes[1] && !hudButton(hud, "nobody"), "find by id");
    check(font.textWidth("Holz", 20.f) > 20.f && std::fabs(font.textWidth("Holz", 40.f) - 2.f * font.textWidth("Holz", 20.f)) < 1e-3f, "text width scales");
    check(font.textWidth("ä", 20.f) == font.textWidth("ä", 20.f) && font.textWidth("ä", 20.f) < font.textWidth("ää", 20.f) && font.textWidth("\xF0\x9F\x90\x84", 20.f) == font.textWidth("?", 20.f), "UTF-8");
    const auto lines = font.wrap("Wähle etwas aus, es wird sofort gebaut.", 12.f, 100.f);
    check(lines.size() >= 3, "wraps");
    for (const auto& line : lines) check(font.textWidth(line, 12.f) <= 100.f, "lines fit");

    // A board covers everything: only its own marks and buttons answer.
    HudBoard board;
    board.title = "Karte";
    board.aspect = 1.5f;
    for (int i = 0; i < 3; ++i) board.marks.push_back({{"mark-" + std::to_string(i), "star", "Ort"}, .2f + .3f * float(i), .1f + .4f * float(i), "Dorf", i == 2});
    board.links = {{"mark-0", "mark-1", true}, {"mark-1", "nobody"}};
    board.info = HudInfo{"star", "Ort", "Ein Dorf am Fluss."};
    for (int i = 0; i < 5; ++i) board.buttons.push_back({"row-" + std::to_string(i), "star", "Los"});
    board.buttons[0].cost = {{"game.wood", "one", 12.0}};
    hud.board = board;
    hud.style.size = 1.f;
    resolveHud(hud, [](const std::string&) { return std::optional<double>(3.0); });
    check(!hud.board->buttons[0].cost[0].enough, "costs on a board");
    for (const auto& [width, height] : {std::pair{960, 540}, {1920, 1080}, {1280, 1024}, {640, 480}, {2560, 1080}}) {
        const auto layout = layoutGameHud(hud, font, width, height);
        check(layout.boardMarks.size() == 3 && layout.boardButtons.size() == 4, "three marks, at most four rows");
        const auto& r = layout.board;
        check(r.x >= 0.f && r.y >= 0.f && r.x + r.w <= float(width) && r.y + r.h <= float(height), "the board fits the window");
        check(std::fabs(layout.boardPicture.w / layout.boardPicture.h - 1.5f) < .01f, "the picture keeps its shape");
        check(layout.boardPicture.x + layout.boardPicture.w < layout.boardSide.x && layout.boardSide.x + layout.boardSide.w < r.x + r.w, "text beside the picture");
        const auto& mark = layout.boardMarks[1];
        check(hudButtonAt(hud, layout, mark.x + mark.w * .5f, mark.y + mark.h * .5f) == &hud.board->marks[1].button, "click on a mark");
        const auto& row = layout.boardButtons[3];
        check(hudButtonAt(hud, layout, row.x + 5.f, row.y + 5.f) == &hud.board->buttons[3], "click on a row");
        check(hudCovers(hud, layout, 1.f, 1.f) && !hudButtonAt(hud, layout, 1.f, 1.f), "no click gets past a board");
        const auto& card = layout.actions[0];
        const auto* below = hudButtonAt(hud, layout, card.x + 4.f, card.y + 4.f);
        check(!below || below->id.rfind("card-", 0) != 0, "cards under a board are dead");
    }
    check(hudButton(hud, "mark-2") && hudButton(hud, "row-4") && !hudButton(hud, "hero"), "find by id on a board");
    check(!loadHudPicture("missing.png", "map"), "missing picture");
    const auto photo = loadHudPicture(argc > 1 ? argv[1] : "docs/images/tutorial/native-linked-player.png", "photo");
    check(photo && photo->height > 0 && photo->rgba.size() == std::size_t(photo->size) * std::size_t(photo->height) * 4, "large picture from a file");
    std::cout << "game hud: " << (failures ? "failed" : "passed") << '\n';
    return failures;
}
