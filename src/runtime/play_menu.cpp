#include <fuhgame/runtime/play_menu.hpp>

#include <algorithm>

namespace fuhgame::runtime {

const std::vector<std::string>& engineCredits() {
    static const std::vector<std::string> lines{
        "Powered by FuhGameEngine by FuhMhanShu",
        "https://github.com/FuhMhanShu/FuhGameEngine",
        "Grafik: FuhGlGraphics by FuhMhanShu"};
    return lines;
}

std::vector<std::string> PlayMenu::credits() const {
    if (page_) return {};
    auto all = credits_;
    all.insert(all.end(), engineCredits().begin(), engineCredits().end());
    return all;
}

void PlayMenu::openTitle(const std::string& gameName, bool canLoad, std::vector<std::string> credits) {
    credits_ = std::move(credits);
    page_ = false;
    screen_ = MenuScreen::Title;
    title_ = gameName;
    notice_.clear();
    items_ = {{"Spielen", MenuAction::NewGame, true}, {"Weiterspielen", MenuAction::Load, canLoad},
              {"Beenden", MenuAction::Quit, true}};
    for (const auto& mode : modes_) items_.insert(items_.end() - 1, {mode.title + " ...", MenuAction::Mode, true});
    mode_ = chosenMode_ = chosenStart_ = -1;
    addVolumes();
    selected_ = 0;
}

void PlayMenu::openModePage(int mode) {
    if (!open() || page_ || mode < 0 || mode >= int(modes_.size())) return;
    const auto& wanted = modes_[std::size_t(mode)];
    before_ = std::move(items_);
    beforeTitle_ = std::move(title_);
    beforeSelected_ = selected_;
    page_ = true;
    mode_ = mode;
    title_ = wanted.title;
    notice_.clear();
    items_ = {{"Weiterspielen", MenuAction::Load, wanted.canLoad}};
    for (const auto& start : wanted.starts) items_.push_back({start, MenuAction::NewGame, true});
    if (wanted.starts.empty() && !wanted.hint.empty()) items_.push_back({wanted.hint, MenuAction::None, false});
    items_.push_back({"Zurück", MenuAction::Back, true});
    selected_ = 0;
    if (!wanted.canLoad) move(1);
}

void PlayMenu::openPause(bool canLoad, bool canSave) {
    screen_ = MenuScreen::Pause;
    page_ = false;
    title_ = "Pause";
    notice_.clear();
    items_ = {{"Weiter", MenuAction::Resume, true}, {"Speichern", MenuAction::Save, canSave},
              {"Laden", MenuAction::Load, canLoad}, {"Neu anfangen", MenuAction::NewGame, true},
              {"Beenden", MenuAction::Quit, true}};
    if (!modes_.empty()) items_.insert(items_.end() - 1, {"Hauptmenü", MenuAction::Title, true});
    mode_ = -1;
    addVolumes();
    selected_ = 0;
}

void PlayMenu::setVolumes(int music, int sounds) {
    volumes_[0] = std::clamp(music, 0, 10);
    volumes_[1] = std::clamp(sounds, 0, 10);
    labelVolumes();
}

void PlayMenu::setGraphics(GraphicsOptions options) {
    graphics_ = std::move(options);
    if (onGraphicsPage()) labelGraphics();
}

void PlayMenu::openGraphicsPage() {
    if (!open() || page_ || graphics_.empty()) return;
    before_ = std::move(items_);
    beforeTitle_ = std::move(title_);
    beforeSelected_ = selected_;
    page_ = true;
    title_ = "Grafik";
    notice_.clear();
    items_.assign(graphics_.size(), {"", MenuAction::Toggle, true});
    items_.push_back({"Zurück", MenuAction::Back, true});
    labelGraphics();
    selected_ = 0;
}

void PlayMenu::labelGraphics() {
    for (std::size_t i = 0; i < graphics_.size() && i < items_.size(); ++i) {
        const auto& option = graphics_[i];
        std::string value = option.on ? "an" : "aus";
        if (!option.choices.empty()) {
            value = option.choices[std::size_t(option.chosen)];
            value = value == "auto" ? "automatisch" : value + " %";
            if (!option.detail.empty()) value += " (" + option.detail + ")";
        }
        items_[i].label = option.label + ": " + value;
    }
}

void PlayMenu::leavePage() {
    page_ = false;
    mode_ = -1;
    items_ = std::move(before_);
    title_ = std::move(beforeTitle_);
    selected_ = beforeSelected_;
    notice_.clear();
}

void PlayMenu::addVolumes() {
    if (!graphics_.empty()) items_.insert(items_.end() - 1, {"Grafik ...", MenuAction::Graphics, true});
    if (volumes_[0] < 0) return;
    items_.insert(items_.end() - 1, {{"", MenuAction::Music, true}, {"", MenuAction::Sounds, true}});
    labelVolumes();
}

void PlayMenu::labelVolumes() {
    const auto text = [](int volume) { return volume == 0 ? std::string("aus") : std::to_string(volume * 10) + " %"; };
    for (auto& item : items_) {
        if (item.action == MenuAction::Music) item.label = "Musik: " + text(volumes_[0]);
        if (item.action == MenuAction::Sounds) item.label = "Klänge: " + text(volumes_[1]);
    }
}

bool PlayMenu::adjust(int delta, bool wrap) {
    if (!open() || selected_ < 0 || selected_ >= static_cast<int>(items_.size())) return false;
    const auto action = items_[std::size_t(selected_)].action;
    if (action != MenuAction::Music && action != MenuAction::Sounds) return false;
    auto& volume = volumes_[action == MenuAction::Sounds ? 1 : 0];
    volume = wrap && volume + delta > 10 ? 0 : std::clamp(volume + delta, 0, 10);
    labelVolumes();
    return true;
}

void PlayMenu::setCanLoad(bool canLoad) {
    for (auto* items : {mode_ >= 0 ? &before_ : &items_, &before_}) // a mode has its own save game
        for (auto& item : *items)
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
    if (action == MenuAction::Graphics) { openGraphicsPage(); return MenuAction::None; }
    if (action == MenuAction::Back) { leavePage(); return MenuAction::None; }
    if (action == MenuAction::Mode) {
        int mode = 0;
        for (int i = 0; i < selected_; ++i) mode += items_[std::size_t(i)].action == MenuAction::Mode;
        openModePage(mode);
        return MenuAction::None;
    }
    if (action == MenuAction::NewGame || action == MenuAction::Load) {
        chosenMode_ = mode_;
        chosenStart_ = mode_ >= 0 && action == MenuAction::NewGame ? selected_ - 1 : -1;
    }
    if (action == MenuAction::Toggle) {
        auto& option = graphics_[std::size_t(selected_)];
        if (option.choices.empty()) option.on ^= true;
        else option.chosen = (option.chosen + 1) % int(option.choices.size());
        labelGraphics();
        return action;
    }
    if (action == MenuAction::Resume || action == MenuAction::NewGame || action == MenuAction::Load) close();
    return action;
}

MenuAction PlayMenu::back() {
    if (page_) { leavePage(); return MenuAction::None; }
    if (screen_ == MenuScreen::Pause) { close(); return MenuAction::Resume; }
    if (screen_ == MenuScreen::Title) return MenuAction::Quit;
    return MenuAction::None;
}

} // namespace fuhgame::runtime
