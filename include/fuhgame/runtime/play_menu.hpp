#pragma once

/// @file play_menu.hpp
/// @brief Start screen and pause menu of a play run (M7 UI basis). GL-free and
/// input-free: the player maps keys and clicks onto move/select/activate/back
/// and draws it with PlayHud::drawMenu. The start screen names the game and
/// credits the engine ("Powered by FuhGameEngine by FuhMhanShu").

#include <fuhgame/runtime/graphics_options.hpp>
#include <fuhgame/runtime/key_map.hpp>

#include <string>
#include <vector>

namespace fuhgame::runtime {

enum class MenuScreen { None, Title, Pause };
enum class MenuAction { None, Resume, NewGame, Save, Load, Quit, Music, Sounds, Graphics, Toggle, Back, Mode, Title, Language, Controls, Assign, Defaults, Settings, Comfort, Skip, Scenes, Replay };

struct MenuItem {
    std::string label;
    MenuAction action = MenuAction::None;
    bool enabled = true;
};

/// A further way to play (project::GameMode): a page with its save game and its starts.
struct MenuMode {
    std::string title;
    std::vector<std::string> starts;
    bool canLoad = false;
    std::string hint; ///< shown in place of the starts when there are none
};

/// Credit lines of the start screen (engine and its graphics library).
const std::vector<std::string>& engineCredits();

class PlayMenu {
public:
    /// Start screen: "Spielen", "Weiterspielen" (the quick save, if any), "Beenden".
    /// `credits`: the game's own sources and licences, shown above those of the engine.
    void openTitle(const std::string& gameName, bool canLoad, std::vector<std::string> credits = {});
    /// All credit lines of the start screen, the engine's last.
    std::vector<std::string> credits() const;
    /// Pause menu: "Weiter", "Speichern", "Laden", "Neu anfangen", "Beenden".
    void openPause(bool canLoad, bool canSave = true);
    void close() noexcept { screen_ = MenuScreen::None; pages_.clear(); assigning_ = -1; notice_.clear(); }
    bool open() const noexcept { return screen_ != MenuScreen::None; }
    MenuScreen screen() const noexcept { return screen_; }
    const std::string& title() const noexcept { return title_; }
    const std::vector<MenuItem>& items() const noexcept { return items_; }
    int selected() const noexcept { return selected_; }
    /// Short feedback under the items, e.g. "Gespeichert".
    const std::string& notice() const noexcept { return notice_; }
    void setNotice(std::string text) { notice_ = std::move(text); }
    void setCanLoad(bool canLoad);
    /// Offers the volumes, 0..10, as two items above "Beenden". Call once before opening a menu.
    void setVolumes(int music, int sounds);
    /// Offers "Grafik" above "Beenden": a page with one switch per option. Call once before opening a menu.
    void setGraphics(GraphicsOptions options);
    /// Offers the language above "Beenden", under this name; activating it returns Language. "" = no choice.
    void setLanguage(std::string name);
    /// Writes the open menu anew, after the language changed.
    void relabel();
    /// For the pause menu: "Szene überspringen" on top, and the page "Szenen" with these titles. Call before opening it.
    void setScenes(bool skippable, std::vector<std::string> titles) { skippable_ = skippable, scenes_ = std::move(titles); }
    /// Which of them activate() meant when it returned Replay.
    int chosenScene() const noexcept { return chosenScene_; }
    void openScenesPage();
    /// Offers the modes on the start screen, each as a page, and "Hauptmenü" in the pause menu. Call before opening a menu.
    void setModes(std::vector<MenuMode> modes) { modes_ = std::move(modes); }
    /// What NewGame or Load meant: a mode and one of its starts, or -1 for the game itself.
    int chosenMode() const noexcept { return chosenMode_; }
    int chosenStart() const noexcept { return chosenStart_; }
    void openModePage(int mode);
    /// As the switches stand now; read it when activate() returned Toggle.
    const GraphicsOptions& graphics() const noexcept { return graphics_; }
    bool onGraphicsPage() const noexcept { return page() == Page::Graphics; }
    /// Offers "Lesen und Sehen", a page like that of the graphics; Toggle then means comfort().
    void setComfort(GraphicsOptions options);
    const GraphicsOptions& comfort() const noexcept { return comfort_; }
    bool onComfortPage() const noexcept { return page() == Page::Comfort; }
    void openComfortPage();
    /// With more than three of language, controls, comfort, graphics and volumes they stand together on the page "Einstellungen".
    void openSettingsPage();
    bool onSettingsPage() const noexcept { return page() == Page::Settings; }
    /// Any page of settings, not that of a mode.
    bool onOptions() const noexcept { return !pages_.empty() && page() != Page::Mode && page() != Page::Scenes; }
    /// A sentence about the selected item, "" when there is none.
    std::string help() const;
    /// Offers "Steuerung" above "Beenden": a page with one item per control. Also shows what changed on the open page.
    /// activate() then returns Assign for the control assigning(), Defaults, or None.
    void setControls(std::vector<Control> controls);
    bool onControlsPage() const noexcept { return page() == Page::Controls; }
    void openControlsPage();
    /// The control that waits for a key, -1 when none does; choosing another item ends it, stopAssigning() too.
    int assigning() const noexcept { return assigning_; }
    void stopAssigning();
    void openGraphicsPage();
    int musicVolume() const noexcept { return volumes_[0]; }
    int soundVolume() const noexcept { return volumes_[1]; }
    /// The selected item is a switch: left and right change it like a click.
    bool onSwitch() const noexcept { return open() && selected_ >= 0 && selected_ < int(items_.size()) && items_[std::size_t(selected_)].action == MenuAction::Toggle; }
    /// Left (-1) / right (+1) on a volume; `wrap`: a click, louder and from full to silent. False for other items.
    bool adjust(int delta, bool wrap = false);
    /// Up (-1) / down (+1), wrapping, skipping disabled items.
    void move(int delta);
    /// Hover or click: select an enabled item; false for anything else.
    bool select(int index);
    /// The selected item's action. Resume, NewGame and Load close the menu;
    /// Save and Quit leave it open (the caller saves or quits). Going to the page "Grafik" and back returns None,
    /// a switch on it Toggle.
    MenuAction activate();
    /// Esc: the page "Grafik" goes back, the pause menu resumes, the start screen quits.
    MenuAction back();

private:
    MenuScreen screen_ = MenuScreen::None;
    std::string title_, notice_;
    std::vector<std::string> credits_;
    std::vector<MenuItem> items_;
    int selected_ = 0;
    int volumes_[2] = {-1, -1}; ///< music, sounds; -1 = not offered
    GraphicsOptions graphics_;
    std::vector<Control> controls_;
    int assigning_ = -1;
    void labelControls();
    std::string name_;     ///< of the game, as given to openTitle
    std::string language_; ///< name of the one in use, empty = nothing to choose
    std::vector<MenuMode> modes_;
    int mode_ = -1, chosenMode_ = -1, chosenStart_ = -1; ///< mode_: the page that is open
    enum class Page { None, Mode, Settings, Graphics, Controls, Comfort, Scenes };
    struct Behind { Page page; std::vector<MenuItem> items; std::string title; int selected; }; ///< `page` covers a menu with these items
    std::vector<Behind> pages_; ///< the open one last
    GraphicsOptions comfort_;
    bool skippable_ = false;
    std::vector<std::string> scenes_;
    int chosenScene_ = -1;
    Page page() const noexcept { return pages_.empty() ? Page::None : pages_.back().page; }
    void enter(Page page, std::string title);
    void addSettings(std::vector<MenuItem>& items, std::size_t at) const;
    std::size_t settings() const noexcept;
    void labelGraphics();
    void leavePage();
    void labelVolumes();
};

} // namespace fuhgame::runtime
