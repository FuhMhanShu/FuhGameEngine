#include <fuhgame/runtime/play_menu.hpp>

namespace fuhgame::runtime {

const std::vector<std::string>& engineCredits() {
    static const std::vector<std::string> lines{
        "Powered by FuhGameEngine by FuhMhanShu",
        "https://github.com/FuhMhanShu/FuhGameEngine",
        "Grafik: FuhGlGraphics by FuhMhanShu"};
    return lines;
}

std::vector<std::string> PlayMenu::credits() const {
    auto all = credits_;
    all.insert(all.end(), engineCredits().begin(), engineCredits().end());
    return all;
}

void PlayMenu::openTitle(const std::string& gameName, bool canLoad, std::vector<std::string> credits) {
    credits_ = std::move(credits);
    screen_ = MenuScreen::Title;
    title_ = gameName;
    notice_.clear();
    items_ = {{"Spielen", MenuAction::NewGame, true}, {"Weiterspielen", MenuAction::Load, canLoad},
              {"Beenden", MenuAction::Quit, true}};
    selected_ = 0;
}

void PlayMenu::openPause(bool canLoad, bool canSave) {
    screen_ = MenuScreen::Pause;
    title_ = "Pause";
    notice_.clear();
    items_ = {{"Weiter", MenuAction::Resume, true}, {"Speichern", MenuAction::Save, canSave},
              {"Laden", MenuAction::Load, canLoad}, {"Neu anfangen", MenuAction::NewGame, true},
              {"Beenden", MenuAction::Quit, true}};
    selected_ = 0;
}

void PlayMenu::setCanLoad(bool canLoad) {
    for (auto& item : items_)
        if (item.action == MenuAction::Load) item.enabled = canLoad;
}

void PlayMenu::move(int delta) {
    const int count = static_cast<int>(items_.size());
    if (count == 0 || delta == 0) return;
    const int step = delta > 0 ? 1 : -1;
    for (int tries = 0, index = selected_; tries < count; ++tries) {
        index = (index + step + count) % count;
        if (items_[std::size_t(index)].enabled) { selected_ = index; return; }
    }
}

bool PlayMenu::select(int index) {
    if (index < 0 || index >= static_cast<int>(items_.size()) || !items_[std::size_t(index)].enabled) return false;
    selected_ = index;
    return true;
}

MenuAction PlayMenu::activate() {
    if (!open() || selected_ < 0 || selected_ >= static_cast<int>(items_.size())) return MenuAction::None;
    const auto& item = items_[std::size_t(selected_)];
    if (!item.enabled) return MenuAction::None;
    const auto action = item.action;
    if (action == MenuAction::Resume || action == MenuAction::NewGame || action == MenuAction::Load) close();
    return action;
}

MenuAction PlayMenu::back() {
    if (screen_ == MenuScreen::Pause) { close(); return MenuAction::Resume; }
    if (screen_ == MenuScreen::Title) return MenuAction::Quit;
    return MenuAction::None;
}

} // namespace fuhgame::runtime
