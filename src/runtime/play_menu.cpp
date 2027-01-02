#include <fuhgame/runtime/play_menu.hpp>
#include <fuhgame/runtime/texts.hpp>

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
    if (!pages_.empty()) return {};
    std::vector<std::string> all;
    for (const auto& line : credits_) all.push_back(text(line));
    all.insert(all.end(), engineCredits().begin(), engineCredits().end());
    return all;
}

void PlayMenu::openTitle(const std::string& gameName, bool canLoad, std::vector<std::string> credits) {
    credits_ = std::move(credits);
    pages_.clear();
    assigning_ = -1;
    screen_ = MenuScreen::Title;
    name_ = gameName;
    title_ = text(gameName);
    notice_.clear();
    items_ = {{text("engine.menu.play"), MenuAction::NewGame, true}, {text("engine.menu.continue"), MenuAction::Load, canLoad},
              {text("engine.menu.quit"), MenuAction::Quit, true}};
    for (const auto& mode : modes_) items_.insert(items_.end() - 1, {text(mode.title) + " ...", MenuAction::Mode, true});
    mode_ = chosenMode_ = chosenStart_ = -1;
    settings() > 3 ? void(items_.insert(items_.end() - 1, {text("engine.menu.settings") + " ...", MenuAction::Settings, true})) : addSettings(items_, items_.size() - 1);
    labelVolumes();
    selected_ = 0;
}

void PlayMenu::openModePage(int mode) {
    if (!open() || !pages_.empty() || mode < 0 || mode >= int(modes_.size())) return;
    const auto& wanted = modes_[std::size_t(mode)];
    enter(Page::Mode, text(wanted.title));
    mode_ = mode;
    items_ = {{text("engine.menu.continue"), MenuAction::Load, wanted.canLoad}};
    for (const auto& start : wanted.starts) items_.push_back({text(start), MenuAction::NewGame, true});
    if (wanted.starts.empty() && !wanted.hint.empty()) items_.push_back({text(wanted.hint), MenuAction::None, false});
    items_.push_back({text("engine.menu.back"), MenuAction::Back, true});
    selected_ = 0;
    if (!wanted.canLoad) move(1);
}

void PlayMenu::openPause(bool canLoad, bool canSave) {
    screen_ = MenuScreen::Pause;
    pages_.clear();
    assigning_ = -1;
    title_ = text("engine.menu.pause");
    notice_.clear();
    items_ = {{text("engine.menu.resume"), MenuAction::Resume, true}, {text("engine.menu.save"), MenuAction::Save, canSave},
              {text("engine.menu.load"), MenuAction::Load, canLoad}, {text("engine.menu.restart"), MenuAction::NewGame, true},
              {text("engine.menu.quit"), MenuAction::Quit, true}};
    if (skippable_) items_.insert(items_.begin() + 1, {text("engine.menu.skip"), MenuAction::Skip, true});
    if (!scenes_.empty()) items_.insert(items_.end() - 1, {text("engine.menu.scenes") + " ...", MenuAction::Scenes, true});
    if (!modes_.empty()) items_.insert(items_.end() - 1, {text("engine.menu.title"), MenuAction::Title, true});
    mode_ = -1;
    settings() > 3 ? void(items_.insert(items_.end() - 1, {text("engine.menu.settings") + " ...", MenuAction::Settings, true})) : addSettings(items_, items_.size() - 1);
    labelVolumes();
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

void PlayMenu::setComfort(GraphicsOptions options) {
    comfort_ = std::move(options);
    if (onComfortPage()) labelGraphics();
}

void PlayMenu::enter(Page page, std::string title) {
    pages_.push_back({page, std::move(items_), std::move(title_), selected_});
    title_ = std::move(title);
    notice_.clear();
    items_.clear();
    selected_ = 0;
}

void PlayMenu::openSettingsPage() {
    if (!open() || !pages_.empty() || settings() == 0) return;
    enter(Page::Settings, text("engine.menu.settings"));
    addSettings(items_, 0);
    items_.push_back({text("engine.menu.back"), MenuAction::Back, true});
    labelVolumes();
}

void PlayMenu::openGraphicsPage() {
    if (!open() || (!pages_.empty() && !onSettingsPage()) || graphics_.empty()) return;
    enter(Page::Graphics, text("engine.menu.graphics"));
    items_.assign(graphics_.size(), {"", MenuAction::Toggle, true});
    items_.push_back({text("engine.menu.back"), MenuAction::Back, true});
    labelGraphics();
}

void PlayMenu::openScenesPage() {
    if (!open() || !pages_.empty() || scenes_.empty()) return;
    enter(Page::Scenes, text("engine.menu.scenes"));
    for (const auto& title : scenes_) items_.push_back({text(title), MenuAction::Replay, true});
    items_.push_back({text("engine.menu.back"), MenuAction::Back, true});
}

void PlayMenu::openComfortPage() {
    if (!open() || (!pages_.empty() && !onSettingsPage()) || comfort_.empty()) return;
    enter(Page::Comfort, text("engine.menu.comfort"));
    items_.assign(comfort_.size(), {"", MenuAction::Toggle, true});
    items_.push_back({text("engine.menu.back"), MenuAction::Back, true});
    labelGraphics();
}

std::string PlayMenu::help() const {
    const auto& options = onComfortPage() ? comfort_ : graphics_;
    if ((!onComfortPage() && !onGraphicsPage()) || selected_ < 0 || selected_ >= int(options.size()) || options[std::size_t(selected_)].help.empty()) return {};
    return text(options[std::size_t(selected_)].help);
}

std::size_t PlayMenu::settings() const noexcept {
    return std::size_t(!language_.empty()) + std::size_t(!controls_.empty()) + std::size_t(!comfort_.empty()) + std::size_t(!graphics_.empty()) + (volumes_[0] < 0 ? 0u : 2u);
}

void PlayMenu::labelGraphics() {
    const auto& options = onComfortPage() ? comfort_ : graphics_;
    for (std::size_t i = 0; i < options.size() && i < items_.size(); ++i) {
        const auto& option = options[i];
        std::string value = text(option.on ? "engine.on" : "engine.off");
        if (!option.choices.empty()) {
            value = option.choices[std::size_t(option.chosen)];
            value = value == "auto" ? text("engine.automatic") : value + " %";
            if (!option.detail.empty()) value += " (" + option.detail + ")";
        }
        items_[i].label = text(option.label) + ": " + value;
    }
}

void PlayMenu::setControls(std::vector<Control> controls) {
    controls_ = std::move(controls);
    if (onControlsPage()) labelControls();
}

void PlayMenu::openControlsPage() {
    if (!open() || (!pages_.empty() && !onSettingsPage()) || controls_.empty()) return;
    enter(Page::Controls, text("engine.menu.controls"));
    items_.assign(controls_.size(), {"", MenuAction::Assign, true});
    items_.push_back({text("engine.menu.defaults"), MenuAction::Defaults, true});
    items_.push_back({text("engine.menu.back"), MenuAction::Back, true});
    selected_ = 0;
    labelControls();
}

void PlayMenu::labelControls() {
    for (std::size_t i = 0; i < controls_.size() && i < items_.size(); ++i)
        items_[i].label = text(controls_[i].title) + ": " + (int(i) == assigning_ ? "..." : keyName(controls_[i].chosen));
}

void PlayMenu::stopAssigning() {
    assigning_ = -1;
    if (onControlsPage()) labelControls();
}

void PlayMenu::leavePage() {
    if (pages_.empty()) return;
    auto behind = std::move(pages_.back());
    pages_.pop_back();
    if (behind.page == Page::Mode) mode_ = -1;
    assigning_ = -1;
    items_ = std::move(behind.items);
    title_ = std::move(behind.title);
    selected_ = behind.selected;
    notice_.clear();
}

void PlayMenu::setLanguage(std::string name) { language_ = std::move(name); }

void PlayMenu::relabel() {
    if (!open() || page() == Page::Mode) return;
    std::vector<Page> open;
    std::vector<int> kept;
    for (const auto& one : pages_) open.push_back(one.page), kept.push_back(one.selected);
    kept.push_back(selected_);
    bool canLoad = false, canSave = true;
    for (const auto& item : pages_.empty() ? items_ : pages_.front().items) {
        if (item.action == MenuAction::Load) canLoad = item.enabled;
        if (item.action == MenuAction::Save) canSave = item.enabled;
    }
    if (screen_ == MenuScreen::Title) openTitle(std::string(name_), canLoad, std::vector<std::string>(credits_));
    else openPause(canLoad, canSave);
    for (std::size_t i = 0; i < kept.size(); ++i) {
        selected_ = kept[i];
        if (i == open.size()) break;
        if (open[i] == Page::Settings) openSettingsPage();
        else if (open[i] == Page::Graphics) openGraphicsPage();
        else if (open[i] == Page::Controls) openControlsPage();
        else openComfortPage();
    }
}

void PlayMenu::addSettings(std::vector<MenuItem>& items, std::size_t at) const {
    std::vector<MenuItem> added;
    if (!language_.empty()) added.push_back({text("engine.menu.language") + ": " + language_, MenuAction::Language, true});
    if (!controls_.empty()) added.push_back({text("engine.menu.controls") + " ...", MenuAction::Controls, true});
    if (!comfort_.empty()) added.push_back({text("engine.menu.comfort") + " ...", MenuAction::Comfort, true});
    if (!graphics_.empty()) added.push_back({text("engine.menu.graphics") + " ...", MenuAction::Graphics, true});
    if (volumes_[0] >= 0) added.push_back({"", MenuAction::Music, true}), added.push_back({"", MenuAction::Sounds, true});
    items.insert(items.begin() + std::ptrdiff_t(at), added.begin(), added.end());
}

void PlayMenu::labelVolumes() {
    const auto level = [](int volume) { return volume == 0 ? text("engine.off") : std::to_string(volume * 10) + " %"; };
    for (auto& item : items_) {
        if (item.action == MenuAction::Music) item.label = text("engine.menu.music") + ": " + level(volumes_[0]);
        if (item.action == MenuAction::Sounds) item.label = text("engine.menu.sounds") + ": " + level(volumes_[1]);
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
    for (auto& item : pages_.empty() ? items_ : pages_.front().items) // the menu itself: a mode has its own save game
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
    if (index != selected_ && assigning_ >= 0) stopAssigning();
    selected_ = index;
    return true;
}

MenuAction PlayMenu::activate() {
    if (!open() || selected_ < 0 || selected_ >= static_cast<int>(items_.size())) return MenuAction::None;
    const auto& item = items_[std::size_t(selected_)];
    if (!item.enabled) return MenuAction::None;
    const auto action = item.action;
    if (action == MenuAction::Graphics) { openGraphicsPage(); return MenuAction::None; }
    if (action == MenuAction::Settings) { openSettingsPage(); return MenuAction::None; }
    if (action == MenuAction::Comfort) { openComfortPage(); return MenuAction::None; }
    if (action == MenuAction::Controls) { openControlsPage(); return MenuAction::None; }
    if (action == MenuAction::Scenes) { openScenesPage(); return MenuAction::None; }
    if (action == MenuAction::Replay) chosenScene_ = selected_;
    if (action == MenuAction::Assign) {
        assigning_ = selected_;
        notice_.clear();
        labelControls();
        return action;
    }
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
        auto& option = (onComfortPage() ? comfort_ : graphics_)[std::size_t(selected_)];
        if (option.choices.empty()) option.on ^= true;
        else option.chosen = (option.chosen + 1) % int(option.choices.size());
        labelGraphics();
        return action;
    }
    if (action == MenuAction::Resume || action == MenuAction::Skip || action == MenuAction::Replay || action == MenuAction::NewGame || action == MenuAction::Load) close();
    return action;
}

MenuAction PlayMenu::back() {
    if (assigning_ >= 0) { stopAssigning(); return MenuAction::None; }
    if (!pages_.empty()) { leavePage(); return MenuAction::None; }
    if (screen_ == MenuScreen::Pause) { close(); return MenuAction::Resume; }
    if (screen_ == MenuScreen::Title) return MenuAction::Quit;
    return MenuAction::None;
}

} // namespace fuhgame::runtime
