#include <fuhgame/hud/game_hud.hpp>
#include <fuhgame/hud/mesh_picture.hpp>
#include <fuhgame/runtime/loading_progress.hpp>

#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>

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
    // The opt-in reticle stays centred at every aspect ratio, does not intercept
    // clicks and disappears behind modal HUDs. Empty and invalid values are inert.
    {
        GameHud aiming;
        check(layoutGameHud(aiming, font, 960, 540).reticle.w == 0.f, "reticle is opt-in");
        aiming.reticle = HudReticle{"sight", 28.f};
        for (const auto& [width, height] : {std::pair{960, 540}, {1280, 1024}, {2560, 1080}, {641, 481}}) {
            const auto layout = layoutGameHud(aiming, font, width, height);
            const auto& r = layout.reticle;
            check(r.w > 0.f && r.w == r.h && std::fabs(r.x + r.w * .5f - float(width) * .5f) < .001f &&
                  std::fabs(r.y + r.h * .5f - float(height) * .5f) < .001f, "reticle is centred");
            check(!hudCovers(aiming, layout, float(width) * .5f, float(height) * .5f) &&
                  !hudButtonAt(aiming, layout, float(width) * .5f, float(height) * .5f), "reticle is non-interactive");
        }
        // Both independently optional HUD features may coexist. The map
        // keeps its own rectangle and click target while aiming stays inert.
        aiming.map.emplace();
        aiming.map->button.id = "map-expand";
        const auto together = layoutGameHud(aiming, font, 1280, 720);
        auto mapOnly = aiming;
        mapOnly.reticle.reset();
        const auto withoutMarker = layoutGameHud(mapOnly, font, 1280, 720);
        check(together.map.w > 0.f && together.map.x == withoutMarker.map.x &&
              together.map.y == withoutMarker.map.y && together.map.w == withoutMarker.map.w &&
              together.map.h == withoutMarker.map.h, "reticle does not move minimap");
        check(hudButtonAt(aiming, together, together.map.x + together.map.w * .5f,
                          together.map.y + together.map.h * .5f) == &aiming.map->button,
              "minimap keeps its own click target");
        check(together.reticle.w > 0.f && !hudButtonAt(aiming, together, 640.f, 360.f),
              "reticle remains non-interactive with minimap");
        aiming.map.reset();
        auto modal = aiming;
        modal.board.emplace();
        check(layoutGameHud(modal, font, 960, 540).reticle.w == 0.f, "reticle hidden by board");
        modal.board.reset();
        modal.inventory.emplace();
        check(layoutGameHud(modal, font, 960, 540).reticle.w == 0.f, "reticle hidden by inventory");
        modal.inventory.reset();
        modal.dialog.emplace();
        check(layoutGameHud(modal, font, 960, 540).reticle.w == 0.f, "reticle hidden by dialog");
        aiming.reticle->size = std::numeric_limits<float>::quiet_NaN();
        check(layoutGameHud(aiming, font, 960, 540).reticle.w == 0.f, "invalid reticle size");
        aiming.reticle->size = -2.f;
        check(layoutGameHud(aiming, font, 960, 540).reticle.w == 0.f, "negative reticle size");
        aiming.reticle = HudReticle{"", 28.f};
        check(layoutGameHud(aiming, font, 960, 540).reticle.w == 0.f, "empty reticle name");
    }

    // The optional model viewport is independent of the reticle and clicks.
    // Test unusual aspect ratios, malformed parameters and modal suppression.
    {
        GameHud equipment;
        check(layoutGameHud(equipment, font, 960, 540).viewModel.w == 0.f, "view model is opt-in");
        equipment.viewModel = HudViewModel{"demo-model", 1, .2f, 1.f, .4f, 1.25f};
        equipment.reticle = HudReticle{"sight", 28.f};
        for (const auto& [width, height] : {std::pair{960, 540}, {2560, 1080}, {400, 800}, {641, 481}}) {
            const auto layout = layoutGameHud(equipment, font, width, height);
            const auto& p = layout.viewModel;
            check(p.w > 0.f && p.h > 0.f && p.x >= width * .52f - .01f && p.y >= height * .55f - .01f &&
                  std::abs(p.x + p.w - width) < .01f && std::abs(p.y + p.h - height) < .01f &&
                  std::abs(p.w / p.h - 1.25f) < .001f, "view model stays in lower right and retains aspect");
            check(!hudCovers(equipment, layout, p.x + p.w * .5f, p.y + p.h * .5f) &&
                  !hudButtonAt(equipment, layout, p.x + p.w * .5f, p.y + p.h * .5f), "view model is non-interactive");
            check(layout.reticle.w > 0.f, "view model and reticle coexist");
        }
        auto modal = equipment;
        modal.board.emplace();
        check(layoutGameHud(modal, font, 960, 540).viewModel.w == 0.f, "view model hidden by board");
        modal.board.reset();
        modal.inventory.emplace();
        check(layoutGameHud(modal, font, 960, 540).viewModel.w == 0.f, "view model hidden by inventory");
        modal.inventory.reset();
        modal.dialog.emplace();
        check(layoutGameHud(modal, font, 960, 540).viewModel.w == 0.f, "view model hidden by dialog");
        auto invalid = equipment;
        invalid.viewModel->tall = 0.f;
        check(layoutGameHud(invalid, font, 960, 540).viewModel.w == 0.f, "view model rejects zero model height");
        invalid = equipment;
        invalid.viewModel->aspect = std::numeric_limits<float>::quiet_NaN();
        check(layoutGameHud(invalid, font, 960, 540).viewModel.w == 0.f, "view model rejects invalid aspect");
        invalid = equipment;
        invalid.viewModel->turn = std::numeric_limits<float>::infinity();
        check(layoutGameHud(invalid, font, 960, 540).viewModel.w == 0.f, "view model rejects invalid turn");
        invalid = equipment;
        invalid.viewModel->model.clear();
        check(layoutGameHud(invalid, font, 960, 540).viewModel.w == 0.f, "view model rejects empty name");
    }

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
    hud.style.size = 1.3f; // read more easily: still nothing on top of each other
    for (const auto& [width, height] : {std::pair{1280, 720}, {1280, 800}, {1920, 1080}, {3840, 2160}}) {
        auto busy = hud;
        busy.corner = {{"a", "moon", "Ein Knopf"}, {"b", "moon", "Noch ein Knopf"}, {"c", "moon", "Ein langer Knopf"}, {"d", "moon", "Nacht"}};
        const auto layout = layoutGameHud(busy, font, width, height);
        std::vector<HudRect> top = layout.corner;
        for (const auto& r : layout.corner) check(r.x >= layout.clock.x + layout.clock.w || r.y >= layout.clock.y + layout.clock.h, "the corner makes way for the clock");
        top.insert(top.end(), layout.meters.begin(), layout.meters.end());
        for (const auto& r : top) check(r.x + r.w <= layout.guide.x || layout.guide.x + layout.guide.w <= r.x || r.y + r.h <= layout.guide.y || layout.guide.y + layout.guide.h <= r.y, "the guide makes way");
        check(layout.guide.x >= 0.f && layout.guide.x + layout.guide.w <= float(width), "and stays inside");
    }
    hud.style.size = 1.5f;
    check(layoutGameHud(hud, font, 1920, 1080).info.w > normal.info.w * 1.4f, "style scales the layout");
    check(hudButton(hud, "hero") == &hud.modes[1] && !hudButton(hud, "nobody"), "find by id");
    check(font.textWidth("Holz", 20.f) > 20.f && std::fabs(font.textWidth("Holz", 40.f) - 2.f * font.textWidth("Holz", 20.f)) < 1e-3f, "text width scales");
    check(font.textWidth("ä", 20.f) == font.textWidth("ä", 20.f) && font.textWidth("ä", 20.f) < font.textWidth("ää", 20.f) && font.textWidth("\xF0\x9F\x90\x84", 20.f) == font.textWidth("?", 20.f), "UTF-8");
    const auto lines = font.wrap("Wähle etwas aus, es wird sofort gebaut.", 12.f, 100.f);
    check(lines.size() >= 3, "wraps");
    for (const auto& line : lines) check(font.textWidth(line, 12.f) <= 100.f, "lines fit");

    // Any button may explain itself: the card stands above or below it and never covers it.
    {
        HudTip tip;
        tip.card = {"", "sword", "Karte", "Turm", std::nullopt, {{"Schaden", "12"}, {"Reichweite", "9 m"}}, "Ein Satz dazu, der über mehrere Zeilen geht und umbrochen wird."};
        for (const auto& [width, height] : {std::pair{960, 540}, {1280, 800}, {3840, 2160}}) {
            const auto layout = layoutGameHud(hud, font, width, height);
            for (const auto* list : {&layout.actions, &layout.corner})
                for (const auto& r : *list) {
                    HudRect where;
                    check(hudButtonAt(hud, layout, r.x + r.w * .5f, r.y + r.h * .5f, &where) && where.x == r.x && where.w == r.w, "the rectangle of the button");
                    const auto card = layoutHudTip(tip, font, where, layout.scale, width, height, true).all;
                    check(card.x >= 0.f && card.y >= 0.f && card.x + card.w <= float(width) && card.y + card.h <= float(height), "the card stays inside");
                    check(card.y + card.h <= r.y || card.y >= r.y + r.h, "and leaves the button free");
                }
        }
    }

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

    // An inventory: a figure with slots, a bag in cells, a card beside what the mouse rests on.
    hud.board.reset();
    HudInventory bag;
    bag.title = "Ausrüstung";
    bag.slots = {{"sword", "Waffe", .05f, .3f, .22f, .3f}, {"star", "Kopf", .4f, .02f, .22f, .16f}};
    bag.slots[0].item = HudInventory::Item{{"worn-0", "sword", "Schwert"}};
    bag.items = {{{"bag-0", "sword", "Axt"}, 0, 0, 1, 3}, {{"bag-1", "star", "Ring"}, 9, 5, 1, 1}};
    bag.totals.assign(9, {"star", "Leben", "60"});
    bag.text = "Klick: anlegen";
    bag.buttons = {{"sort", "star", "Ordnen"}, {"close", "star", "Zu"}};
    auto& tip = bag.items[0].tip;
    tip.card = {"Im Beutel", "sword", "Axt", "Seltene Waffe", std::nullopt, {{"Schaden", "+20 %", 1}, {"Tempo", "-5 %", -1}}, "Schwer, aber gründlich, und schon viele Winter alt."};
    tip.other = tip.card;
    tip.changes.assign(9, {"Schaden", "4,0", "5,1", "+1,1", 1, .4f, .5f});
    tip.summary = "Besser";
    tip.hint = "Linksklick: anlegen";
    hud.inventory = bag;
    for (const auto& [width, height] : {std::pair{960, 540}, {1920, 1080}, {1280, 1024}, {640, 480}, {2560, 1080}}) {
        const auto layout = layoutGameHud(hud, font, width, height);
        const auto within = [](const HudRect& a, const HudRect& b) { return a.x >= b.x - .5f && a.y >= b.y - .5f && a.x + a.w <= b.x + b.w + .5f && a.y + a.h <= b.y + b.h + .5f; };
        const HudRect window{0.f, 0.f, float(width), float(height)};
        check(within(layout.inventory, window) && within(layout.inventoryFigure, layout.inventory) && within(layout.inventoryBag, layout.inventory), "the inventory fits the window");
        check(layout.inventoryFigure.x + layout.inventoryFigure.w < layout.inventoryBag.x && layout.inventoryBag.y + layout.inventoryBag.h < layout.inventoryTotals.y &&
              layout.inventoryTotals.y + layout.inventoryTotals.h <= layout.inventoryButtons[0].y + .5f, "figure, bag, totals and buttons do not overlap");
        for (const auto& r : layout.inventoryItems) check(within(r, layout.inventoryBag), "items inside the bag");
        check(std::fabs(layout.inventoryItems[0].h - 3.f * layout.inventoryItems[0].w) < .5f, "a long item takes three cells");
        for (const char* id : {"worn-0", "bag-0", "bag-1", "sort"}) {
            float x = 0.f, y = 0.f;
            check(hudPlaceOf(hud, layout, id, x, y) && hudButtonAt(hud, layout, x, y) == hudButton(hud, id) && hudCovers(hud, layout, x, y), "click on an item, a slot and a button");
            HudRect beside;
            const auto* item = hudItemAt(hud, layout, x, y, &beside);
            check((item != nullptr) == (std::string(id) != "sort"), "items are told from buttons");
            if (!item) continue;
            const auto at = layoutHudTip(tip, font, beside, layout.scale, width, height);
            check(within(at.all, window), "the card stays inside the window");
            check(at.other.x + at.other.w <= at.card.x && at.card.y + at.card.h <= at.changes.y + .5f && at.changes.y + at.changes.h <= at.summary.y + .5f, "both cards, then the changes, then the verdict");
        }
        const auto& empty = layout.inventorySlots[1];
        check(!hudButtonAt(hud, layout, empty.x + 3.f, empty.y + 3.f) && hudCovers(hud, layout, 1.f, 1.f), "an empty slot is no button, the world stays out of reach");
    }
    hud.inventory.reset();
    // Somebody speaks: above the cards, every answer can be clicked, locked ones too.
    hud.dialog = HudDialog{{}, "Warden", "Nobody passes the gate after dark, and nobody has ever come back from the quarry.", {}};
    for (const char* id : {"quest.pay", "quest.fight", "quest.leave"}) {
        HudButton option;
        option.id = id, option.title = id, option.enabled = std::string(id) != "quest.fight";
        hud.dialog->options.push_back(option);
    }
    for (const auto& [width, height] : {std::pair<int, int>{1280, 720}, {1920, 1080}, {960, 540}}) {
        const auto layout = layoutGameHud(hud, font, width, height);
        check(layout.dialog.x >= 0.f && layout.dialog.x + layout.dialog.w <= float(width) && layout.dialog.y >= 0.f, "the dialogue stays inside the window");
        for (const auto& card : layout.actions) check(layout.dialog.y + layout.dialog.h <= card.y + .5f, "the dialogue stands above the cards");
        check(layout.dialogOptions.size() == 3 && layout.notesBottom <= layout.dialog.y, "answers in rows, notes above them");
        for (const char* id : {"quest.pay", "quest.fight", "quest.leave"}) {
            float x = 0.f, y = 0.f;
            check(hudPlaceOf(hud, layout, id, x, y) && hudButtonAt(hud, layout, x, y) == hudButton(hud, id) && hudCovers(hud, layout, x, y), "click on an answer");
        }
    }
    // The small version covers clearly less, keeps everything inside and leaves short buttons their place.
    auto small = hud;
    small.style.compact = true;
    small.dialog.reset();
    auto large = small;
    large.style.compact = false;
    for (const auto& [width, height] : {std::pair<int, int>{1280, 720}, {1920, 1080}, {960, 540}}) {
        const auto before = layoutGameHud(large, font, width, height), after = layoutGameHud(small, font, width, height);
        check(hudShare(after, width, height) < hudShare(before, width, height) * .88f && hudShare(after, width, height) > 0.f, "the small HUD covers less");
        check(after.actions.size() == before.actions.size() && after.corner.size() == before.corner.size(), "nothing is missing");
        for (const auto& card : after.actions) check(card.y + card.h <= float(height) && card.w > 0.f, "cards inside the window");
        for (std::size_t i = 0; i + 1 < after.corner.size(); ++i) check(after.corner[i].x + after.corner[i].w <= after.corner[i + 1].x, "corner buttons side by side");
    }
    // At the lower edge the dialogue takes the place of the cards; short answers stand in a row.
    auto talk = hud;
    talk.dialog->bottom = talk.dialog->row = true;
    talk.dialog->options.resize(2);
    resolveHud(talk, [](const std::string&) { return std::optional<double>{}; });
    check(talk.actions.empty() && talk.modes.empty() && !talk.info && talk.dialog, "the cards make room");
    for (const auto& [width, height] : {std::pair<int, int>{1280, 720}, {1920, 1080}, {960, 540}}) {
        const auto layout = layoutGameHud(talk, font, width, height);
        check(layout.dialog.y + layout.dialog.h > float(height) * .97f && layout.dialog.y > float(height) * .7f, "at the lower edge");
        check(layout.dialogOptions.size() == 2 && layout.dialogOptions[0].y == layout.dialogOptions[1].y && layout.dialogOptions[0].x + layout.dialogOptions[0].w <= layout.dialogOptions[1].x, "answers side by side");
        for (const auto& option : layout.dialogOptions) check(option.x > layout.dialog.x && option.x + option.w < layout.dialog.x + layout.dialog.w && option.y + option.h <= layout.dialog.y + layout.dialog.h, "inside the panel");
        check(layout.notesBottom <= layout.dialog.y, "notes above it");
    }
    hud.dialog.reset();
    {   // A picture of a mesh: fills the square, outlined, both sides seen, the near part in front.
        fuhgl::render::MeshData mesh;
        const auto quad = [&](float x0, float x1, float y0, float y1, float z, float red, bool away) {
            const auto first = unsigned(mesh.vertexCount());
            for (const auto& [x, y] : {std::pair{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}) for (const float v : {x, y, z, 0.f, 0.f, away ? -1.f : 1.f, red, .2f, .2f, 0.f, 0.f}) mesh.vertices.push_back(v);
            for (const unsigned k : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(first + k);
        };
        quad(-50.f, 50.f, -50.f, 50.f, 0.f, .2f, true);
        quad(-10.f, 10.f, -10.f, 10.f, 1.f, .9f, false);
        HudShot shot;
        shot.from = {0.f, 0.f, 1.f};
        const auto picture = meshPicture(mesh, "thing", 64, shot);
        const auto at = [&](int x, int y, int channel) { return int(picture.rgba[std::size_t(y * 64 + x) * 4 + std::size_t(channel)]); };
        check(picture.name == "thing" && picture.size == 64 && picture.height == 0 && picture.rgba.size() == 64u * 64u * 4u, "a square picture");
        check(at(0, 0, 3) == 0 && at(32, 32, 3) == 255 && at(10, 32, 3) == 255, "the mesh fills it, the border stays free");
        check(at(32, 32, 0) > at(10, 32, 0) + 60 && at(10, 32, 0) > 15, "what is near covers what is behind, backs are lit too");
        bool dark = false;
        for (int x = 0; x < 10; ++x) dark = dark || (at(x, 32, 3) == 255 && at(x, 32, 0) < 40 && at(x, 32, 1) < 30);
        check(dark, "an outline of ink");
        check(meshPicture({}, "none", 64).rgba[3] == 0 && meshPicture({}, "none", 9999).size == 128, "nothing to see, never too large");
        mesh.indices.back() = 999;
        check(meshPicture(mesh, "broken", 64).rgba[std::size_t(32 * 64 + 32) * 4 + 3] == 0, "a broken mesh is not drawn");
    }
    { // The small map: placements are found, a horde becomes as many dots as there is room, alerts stay at the edge.
        HudMap map;
        map.at = "base";
        map.radius = 50.f;
        map.marks.push_back({"tower", {}, {1.f, 1.f, 1.f}, 5.f, HudMap::Shape::Square});
        map.marks.push_back({"nowhere"});
        for (int i = 0; i < 3000; ++i) map.marks.push_back({"", {100.f + .002f * float(i), 0.f, 20.f}, {1.f, 0.f, 0.f}});
        map.marks.push_back({"", {400.f, 0.f, 0.f}, {1.f, 0.f, 0.f}});
        map.marks.push_back({"", {400.f, 0.f, 0.f}, {1.f, 0.f, 0.f}, 6.f, HudMap::Shape::Dot, 0.f, 0.f, false, true});
        resolveMap(map, [](const std::string& id, fuhgl::math::Vec3& at) {
            if (id == "base") at = {100.f, 0.f, 20.f};
            else if (id == "tower") at = {125.f, 0.f, -5.f};
            else return false;
            return true;
        });
        check(map.middle.x == 100.f && map.marks.front().at == "tower" && map.marks.size() >= 3 && map.marks.size() < 10, "only what there is room for");
        const auto p = map.place(map.marks.front().point);
        check(std::fabs(p.x - .75f) < 1e-4f && std::fabs(p.y - .25f) < 1e-4f, "north is up, east to the right");
        check(map.marks.back().alert, "an alert outside stays");
        const auto ground = mapGround(map, 64, [](float x, float) -> std::optional<bool> { if (x > 140.f) return std::nullopt; return x < 100.f; });
        const auto red = [&](int x) { return int(ground.rgba[std::size_t(32 * 64 + x) * 4]); };
        check(ground.size == 64 && ground.height == 64 && red(5) > red(62) && red(62) > red(40), "open, unknown, closed");
        HudMap fog;
        fog.fit = {"west", "east", "nowhere"};
        fog.marks.push_back({"west", {}, {1.f, 1.f, 1.f}});
        fog.marks.back().sight = 15.f;
        for (const float x : {-35.f, 0.f}) {
            fog.marks.push_back({"", {x, 0.f, 0.f}, {1.f, 0.f, 0.f}});
            fog.marks.back().unseen = true;
        }
        resolveMap(fog, [](const std::string& id, fuhgl::math::Vec3& at) { at = {id == "west" ? -40.f : 60.f, 0.f, 0.f}; return id != "nowhere"; });
        check(fog.marks.size() == 2 && fog.marks.back().point.x == -35.f, "only who is seen is on the map");
        check(fog.middle.x == 10.f && fog.place({-40.f, 0.f, 0.f}).x > 0.f && fog.place({60.f, 0.f, 0.f}).x < 1.f, "everything that has to fit is on it");
        HudMap horde; // what a picture costs with very many
        horde.marks.push_back({"", {}, {1.f, 1.f, 1.f}, 5.f, HudMap::Shape::Dot, 0.f, 40.f});
        for (int i = 0; i < 2000; ++i) horde.marks.push_back({"", {90.f * std::sin(1.3f * float(i)), 0.f, 12.f * std::cos(.7f * float(i))}, {1.f, 0.f, 0.f}, 3.f, HudMap::Shape::Dot, 0.f, 0.f, true});
        const auto from = std::chrono::steady_clock::now();
        for (int i = 0; i < 100; ++i) { auto one = horde; resolveMap(one, [](const std::string&, fuhgl::math::Vec3&) { return false; }); }
        std::cout << "map with 2000 marks: " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / 100.0 << " ms\n";
        GameHud hud;
        hud.map = map;
        hud.map->button.id = "map-size";
        hud.map->side = 200.f;
        hud.info = HudInfo{"star", "Platz", "", -1.f, ""};
        const auto font = pixelHudFont();
        const auto free = layoutGameHud(hud, font, 1280, 720).map;
        check(free.w > 60.f && free.x + free.w < 1280.f && free.y + free.h < 720.f && free.x > 900.f && free.y > 400.f, "at the bottom right");
        for (int i = 0; i < int(HudStyle::mostCards); ++i) hud.actions.push_back({"c" + std::to_string(i), "star", "Karte"});
        bool clear = true, above = false;
        for (const int width : {700, 900, 1100, 1280, 1920}) {
            const auto at = layoutGameHud(hud, font, width, 620);
            for (const auto& card : at.actions) clear = clear && (card.x + card.w <= at.map.x || at.map.y + at.map.h <= card.y);
            above = above || at.map.y + at.map.h <= at.actions.front().y;
        }
        check(clear && above, "never over a card, above them where they reach that far");
        const auto crowded = layoutGameHud(hud, font, 1100, 620);
        check(hudCovers(hud, crowded, crowded.map.x + 5.f, crowded.map.y + 5.f) && hudButtonAt(hud, crowded, crowded.map.x + 5.f, crowded.map.y + 5.f) == &hud.map->button, "a click on it does not reach the world");
    }
    check(!loadHudPicture("missing.png", "map"), "missing picture");
    const auto photo = loadHudPicture(argc > 1 ? argv[1] : "docs/images/tutorial/native-linked-player.png", "photo");
    check(photo && photo->height > 0 && photo->rgba.size() == std::size_t(photo->size) * std::size_t(photo->height) * 4, "large picture from a file");
    // Loading: steps by the time they take, never backwards.
    fuhgame::runtime::LoadingProgress loading;
    loading.start({{"world", 3.f}, {"town", 1.f}, {"nothing", 0.f}, {"people", 4.f}});
    check(loading.share() == 0.f && loading.text() == "world", "loading starts empty");
    loading.part(1, 2);
    check(std::fabs(loading.share() - 1.5f / 8.f) < 1e-4f, "half of the first step");
    loading.step(3);
    check(std::fabs(loading.share() - .5f) < 1e-4f && loading.text() == "people", "steps before are done");
    loading.step(1);
    check(std::fabs(loading.share() - .5f) < 1e-4f && loading.text() == "town", "the bar never goes back");
    loading.part(9, 0);
    loading.step(9);
    check(loading.share() == 1.f && loading.text().empty(), "full at the end");
    loading.start({});
    check(loading.share() == 0.f, "no steps, no share");
    std::cout << "game hud: " << (failures ? "failed" : "passed") << '\n';
    return failures;
}
