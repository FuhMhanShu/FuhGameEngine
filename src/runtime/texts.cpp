#include <fuhgame/runtime/texts.hpp>

#include <fuhglgraphics/io/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fuhgame::runtime {
namespace {
using Table = std::map<std::string, std::string>;

const std::map<std::string, Table>& engineTexts() {
    static const std::map<std::string, Table> texts{
        {"de", {
            {"engine.menu.play", "Spielen"}, {"engine.menu.continue", "Weiterspielen"}, {"engine.menu.quit", "Beenden"},
            {"engine.menu.back", "Zurück"}, {"engine.menu.pause", "Pause"}, {"engine.menu.resume", "Weiter"},
            {"engine.menu.save", "Speichern"}, {"engine.menu.load", "Laden"}, {"engine.menu.restart", "Neu anfangen"},
            {"engine.menu.title", "Hauptmenü"}, {"engine.menu.graphics", "Grafik"}, {"engine.menu.music", "Musik"},
            {"engine.cinematic.skip", "Noch einmal drücken: überspringen"}, {"engine.menu.skip", "Szene überspringen"}, {"engine.menu.scenes", "Szenen"}, {"engine.menu.sounds", "Klänge"}, {"engine.menu.language", "Sprache"}, {"engine.menu.controls", "Steuerung"}, {"engine.menu.settings", "Einstellungen"}, {"engine.menu.comfort", "Lesen und Sehen"},
            {"engine.hint.page", "Pfeile + Enter oder Maus   Esc: Zurück"},
            {"engine.comfort.textsize", "Größe der Anzeige"}, {"engine.comfort.textsize.help", "Schrift, Knöpfe und Tafeln werden zusammen größer"},
            {"engine.comfort.colours", "Blau und Orange"}, {"engine.comfort.colours.help", "Statt Grün und Rot, für jede Farbsehschwäche gut zu unterscheiden"},
            {"engine.comfort.flashes", "Helle Blitze"}, {"engine.comfort.flashes.help", "Aus: Gewitter und kurze Effektlichter leuchten nicht mehr auf"}, {"engine.comfort.camerareactions", "Kamerareaktionen"}, {"engine.comfort.camerareactions.help", "Aus: Das Bild bleibt auch bei schweren Treffern ruhig"}, {"engine.comfort.hitstop", "Trefferpause"}, {"engine.comfort.hitstop.help", "Aus: Treffer halten keine Figurenpose kurz an"}, {"engine.menu.defaults", "Alles zurücksetzen"},
            {"engine.hint.controls", "Enter oder Klick: Taste ändern   Esc: Zurück"}, {"engine.hint.waiting", "Neue Taste drücken   Esc: Abbrechen"},
            {"engine.controls.taken", "Diese Taste geht hier nicht"},
            {"engine.pad.back", "Back"}, {"engine.pad.up", "Hoch"}, {"engine.pad.down", "Runter"}, {"engine.pad.left", "Links"}, {"engine.pad.right", "Rechts"},
            {"engine.key.space", "Leertaste"}, {"engine.key.left", "Links"}, {"engine.key.right", "Rechts"}, {"engine.key.up", "Hoch"}, {"engine.key.down", "Runter"},
            {"engine.key.leftshift", "Umschalt links"}, {"engine.key.rightshift", "Umschalt rechts"}, {"engine.key.leftcontrol", "Strg links"}, {"engine.key.rightcontrol", "Strg rechts"},
            {"engine.key.backspace", "Rücktaste"}, {"engine.key.delete", "Entf"}, {"engine.key.insert", "Einfg"}, {"engine.key.home", "Pos1"}, {"engine.key.end", "Ende"},
            {"engine.key.pageup", "Bild auf"}, {"engine.key.pagedown", "Bild ab"}, {"engine.on", "an"}, {"engine.off", "aus"},
            {"engine.automatic", "automatisch"},
            {"engine.hint.switches", "Enter oder Klick: an/aus   Esc: Zurück"}, {"engine.hint.title", "Pfeile + Enter oder Maus   Esc: Beenden"},
            {"engine.hint.pause", "Pfeile + Enter oder Maus   Esc: Weiter"}, {"engine.hint.over", "R: nochmal   Esc: Menü"},
            {"engine.graphics.shadows", "Schatten"}, {"engine.graphics.lampshadows", "Lampenschatten"},
            {"engine.graphics.occlusion", "Umgebungsschatten"}, {"engine.graphics.bounce", "Indirektes Licht"},
            {"engine.graphics.glow", "Lichtschein"}, {"engine.graphics.rays", "Sonnenstrahlen"},
            {"engine.graphics.mood", "Dunst und Stimmung"}, {"engine.graphics.outlines", "Konturen"},
            {"engine.graphics.smoothing", "Kantenglättung"}, {"engine.graphics.smoothing4", "Kantenglättung (4x)"},
            {"engine.graphics.grass", "Gras"}, {"engine.graphics.particles", "Partikel"}, {"engine.graphics.effects", "Menge der Partikel"}, {"engine.graphics.effects.help", "Weniger Funken, Rauch und Staub: ruhiger und schneller"},
            {"engine.graphics.automatic", "Automatisch anpassen"}, {"engine.graphics.resolution", "Auflösung"},
            {"engine.graphics.ground", "Bodenstruktur"}, {"engine.graphics.relief", "Relief auf Häusern und Wegen"}, {"engine.graphics.sky", "Himmel"}, {"engine.graphics.haze", "Dunst"},
            {"engine.graphics.light", "Licht und Farbe"}, {"engine.graphics.simple", "Einfache Grafik (schneller)"},
            {"engine.graphics.fullscreen", "Vollbild"},
            {"engine.graphics.nofullscreen", "Vollbild geht auf diesem System nicht"},
            {"engine.graphics.later", "Gilt ab dem nächsten Ort, Laden oder Start"},
            {"engine.settings.failed", "Einstellungen lassen sich nicht speichern"},
            {"engine.save.done", "Gespeichert"}, {"engine.save.donekey", "Gespeichert (F9 lädt)"}, {"engine.save.failed", "Speichern ging nicht"},
            {"engine.quest.next", "Weiter"}, {"engine.quest.journal", "Tagebuch"}, {"engine.quest.close", "Schließen"},
            {"engine.quest.done", "erledigt"}, {"engine.quest.failed", "gescheitert"}, {"engine.quest.empty", "Noch keine Einträge"},
            {"engine.quest.open.one", "Ein offenes Ziel"}, {"engine.quest.open.other", "{count} offene Ziele"},
            {"engine.quest.yes", "ja"}, {"engine.quest.no", "nein"},
            {"engine.save.again", "Gleich noch einmal versuchen"}, {"engine.save.missing", "Modul-Spielstände noch nicht verfügbar"},
            {"engine.save.older", "Spielstand aus einer älteren Version übernommen"},
            {"engine.save.backup", "Der letzte Spielstand war beschädigt, das ist der davor"},
            {"engine.loading.land", "Landschaft"}, {"engine.loading.houses", "Häuser"}, {"engine.loading.ways", "Wege und Räume"},
            {"engine.loading.people", "Bewohner"}, {"engine.loading.figures", "Figuren"}, {"engine.loading.light", "Licht und Anzeige"},
        }},
        {"en", {
            {"engine.menu.play", "Play"}, {"engine.menu.continue", "Continue"}, {"engine.menu.quit", "Quit"},
            {"engine.menu.back", "Back"}, {"engine.menu.pause", "Paused"}, {"engine.menu.resume", "Resume"},
            {"engine.menu.save", "Save"}, {"engine.menu.load", "Load"}, {"engine.menu.restart", "Start over"},
            {"engine.menu.title", "Main menu"}, {"engine.menu.graphics", "Graphics"}, {"engine.menu.music", "Music"},
            {"engine.cinematic.skip", "Press again to skip"}, {"engine.menu.skip", "Skip the scene"}, {"engine.menu.scenes", "Scenes"}, {"engine.menu.sounds", "Sounds"}, {"engine.menu.language", "Language"}, {"engine.menu.controls", "Controls"}, {"engine.menu.settings", "Settings"}, {"engine.menu.comfort", "Reading and seeing"},
            {"engine.hint.page", "Arrows + Enter or mouse   Esc: Back"},
            {"engine.comfort.textsize", "Display size"}, {"engine.comfort.textsize.help", "Text, buttons and boards grow together"},
            {"engine.comfort.colours", "Blue and orange"}, {"engine.comfort.colours.help", "Instead of green and red, easy to tell apart with any colour vision"},
            {"engine.comfort.flashes", "Bright flashes"}, {"engine.comfort.flashes.help", "Off: thunderstorms and short effect lights no longer flash"}, {"engine.comfort.camerareactions", "Camera reactions"}, {"engine.comfort.camerareactions.help", "Off: the view stays steady even during heavy hits"}, {"engine.comfort.hitstop", "Hitstop"}, {"engine.comfort.hitstop.help", "Off: hits never briefly hold a character pose"}, {"engine.menu.defaults", "Reset all"},
            {"engine.hint.controls", "Enter or click: change the key   Esc: Back"}, {"engine.hint.waiting", "Press the new key   Esc: Cancel"},
            {"engine.controls.taken", "This key cannot be used here"},
            {"engine.pad.back", "Back"}, {"engine.pad.up", "Up"}, {"engine.pad.down", "Down"}, {"engine.pad.left", "Left"}, {"engine.pad.right", "Right"},
            {"engine.key.space", "Space"}, {"engine.key.left", "Left"}, {"engine.key.right", "Right"}, {"engine.key.up", "Up"}, {"engine.key.down", "Down"},
            {"engine.key.leftshift", "Left Shift"}, {"engine.key.rightshift", "Right Shift"}, {"engine.key.leftcontrol", "Left Ctrl"}, {"engine.key.rightcontrol", "Right Ctrl"},
            {"engine.key.backspace", "Backspace"}, {"engine.key.delete", "Delete"}, {"engine.key.insert", "Insert"}, {"engine.key.home", "Home"}, {"engine.key.end", "End"},
            {"engine.key.pageup", "Page Up"}, {"engine.key.pagedown", "Page Down"}, {"engine.on", "on"}, {"engine.off", "off"},
            {"engine.automatic", "automatic"},
            {"engine.hint.switches", "Enter or click: on/off   Esc: Back"}, {"engine.hint.title", "Arrows + Enter or mouse   Esc: Quit"},
            {"engine.hint.pause", "Arrows + Enter or mouse   Esc: Resume"}, {"engine.hint.over", "R: again   Esc: Menu"},
            {"engine.graphics.shadows", "Shadows"}, {"engine.graphics.lampshadows", "Lamp shadows"},
            {"engine.graphics.occlusion", "Ambient occlusion"}, {"engine.graphics.bounce", "Indirect light"},
            {"engine.graphics.glow", "Glow"}, {"engine.graphics.rays", "Sun rays"},
            {"engine.graphics.mood", "Haze and mood"}, {"engine.graphics.outlines", "Outlines"},
            {"engine.graphics.smoothing", "Anti-aliasing"}, {"engine.graphics.smoothing4", "Anti-aliasing (4x)"},
            {"engine.graphics.grass", "Grass"}, {"engine.graphics.particles", "Particles"}, {"engine.graphics.effects", "Amount of particles"}, {"engine.graphics.effects.help", "Fewer sparks, less smoke and dust: calmer and faster"},
            {"engine.graphics.automatic", "Adjust automatically"}, {"engine.graphics.resolution", "Resolution"},
            {"engine.graphics.ground", "Ground detail"}, {"engine.graphics.relief", "Relief on houses and roads"}, {"engine.graphics.sky", "Sky"}, {"engine.graphics.haze", "Haze"},
            {"engine.graphics.light", "Light and colour"}, {"engine.graphics.simple", "Simple graphics (faster)"},
            {"engine.graphics.fullscreen", "Fullscreen"},
            {"engine.graphics.nofullscreen", "Fullscreen is not possible on this system"},
            {"engine.graphics.later", "Takes effect at the next place, load or start"},
            {"engine.settings.failed", "The settings cannot be saved"},
            {"engine.save.done", "Saved"}, {"engine.save.donekey", "Saved (F9 loads)"}, {"engine.save.failed", "Saving failed"},
            {"engine.quest.next", "Go on"}, {"engine.quest.journal", "Journal"}, {"engine.quest.close", "Close"},
            {"engine.quest.done", "done"}, {"engine.quest.failed", "failed"}, {"engine.quest.empty", "No entries yet"},
            {"engine.quest.open.one", "One open goal"}, {"engine.quest.open.other", "{count} open goals"},
            {"engine.quest.yes", "yes"}, {"engine.quest.no", "no"},
            {"engine.save.again", "Try again in a moment"}, {"engine.save.missing", "This game cannot be saved yet"},
            {"engine.save.older", "Save game taken over from an older version"},
            {"engine.save.backup", "The last save game was damaged, this is the one before it"},
            {"engine.loading.land", "Landscape"}, {"engine.loading.houses", "Houses"}, {"engine.loading.ways", "Paths and rooms"},
            {"engine.loading.people", "People"}, {"engine.loading.figures", "Figures"}, {"engine.loading.light", "Light and display"},
        }}};
    return texts;
}

/// Never changed once it is in use; a new language is a new one.
struct Chosen { std::string id = "de"; Table texts = engineTexts().at("de"); };
struct Store {
    std::mutex mutex;
    std::shared_ptr<const Chosen> chosen = std::make_shared<Chosen>();
    std::vector<Language> offered;
    std::map<std::string, Table> games; ///< by language
    Table constants;
};
Store& store() { static Store all; return all; }
std::shared_ptr<const Chosen> chosen() {
    auto& all = store();
    const std::lock_guard<std::mutex> lock(all.mutex);
    return all.chosen;
}

bool readJson(const std::filesystem::path& file, fuhglgraphics::io::Json& value, std::string& error) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    if (!in || !fuhglgraphics::io::parseJson(content.str(), value, &error) || !value.isObject()) {
        error = "texts/" + file.filename().string() + (error.empty() ? " is missing or no object" : ": " + error);
        return false;
    }
    return true;
}

std::string upper(std::string words) {
    for (char& c : words) if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return words;
}

template<class Values>
std::string fill(const std::string& pattern, const Values& values) {
    std::string out;
    for (std::size_t at = 0; at < pattern.size();) { // once through: a value may contain braces
        const auto open = pattern.find('{', at), close = open == std::string::npos ? open : pattern.find('}', open);
        if (close == std::string::npos) { out += pattern.substr(at); break; }
        out += pattern.substr(at, open - at);
        const auto name = pattern.substr(open + 1, close - open - 1);
        const auto value = std::find_if(values.begin(), values.end(), [&](const auto& one) { return name == one.first; });
        const auto words = [](const auto& found) -> const std::string& {
            if constexpr (std::is_same_v<std::decay_t<decltype(found->second)>, std::string>) return found->second;
            else return found->second.words;
        };
        const auto shown = pattern.substr(open, close - open + 1);
        out += value != values.end() ? words(value) : name.rfind("key:", 0) == 0 ? textConstant(name, upper(name.substr(4))) : textConstant(name, shown);
        at = close + 1;
    }
    return out;
}
std::string filled(const std::string& pattern, TextValues values) { return fill(pattern, values); }
} // namespace

bool loadTexts(const std::filesystem::path& game, std::string& error) {
    std::vector<Language> offered;
    std::map<std::string, Table> games;
    std::error_code code;
    if (std::filesystem::exists(game / "texts" / "languages.json", code)) {
        fuhglgraphics::io::Json list;
        if (!readJson(game / "texts" / "languages.json", list, error)) return false;
        const std::string first = list.contains("default") && list.at("default").isString() ? list.at("default").str : "";
        if (!list.contains("names") || !list.at("names").isObject() || !list.at("names").contains(first)) {
            error = "texts/languages.json needs \"names\" and a \"default\" among them";
            return false;
        }
        for (const auto& [id, name] : list.at("names").obj) {
            if (!name.isString()) { error = "texts/languages.json: " + id + " has no name"; return false; }
            std::vector<std::filesystem::path> files;
            for (std::filesystem::directory_iterator at(game / "texts" / id, code), end; !code && at != end; at.increment(code))
                if (at->path().extension() == ".json") files.push_back(at->path());
            std::sort(files.begin(), files.end());
            if (files.empty() || std::filesystem::exists(game / "texts" / (id + ".json"), code)) files.push_back(game / "texts" / (id + ".json"));
            for (const auto& from : files) {
                fuhglgraphics::io::Json file;
                if (!readJson(from, file, error)) return false;
                for (const auto& [key, value] : file.obj) {
                    if (!value.isString()) { error = "texts/" + id + ", " + from.filename().string() + ": " + key + " is no text"; return false; }
                    if (!games[id].emplace(key, value.str).second) { error = "texts/" + id + ", " + from.filename().string() + ": " + key + " is there twice"; return false; }
                }
            }
            offered.insert(id == first ? offered.begin() : offered.end(), {id, name.str});
        }
    }
    {
        auto& all = store();
        const std::lock_guard<std::mutex> lock(all.mutex);
        all.offered = offered;
        all.games = std::move(games);
        if (offered.empty()) all.chosen = std::make_shared<Chosen>();
    }
    return offered.empty() || setLanguage(offered.front().id);
}

const std::vector<Language>& languages() { return store().offered; }

bool setLanguage(const std::string& id) {
    auto& all = store();
    const std::lock_guard<std::mutex> lock(all.mutex);
    if (std::none_of(all.offered.begin(), all.offered.end(), [&](const auto& one) { return one.id == id; })) return false;
    auto next = std::make_shared<Chosen>();
    next->id = id;
    // From the weakest to the strongest: engine in English, engine in this language, the game's default, the game.
    if (const auto own = engineTexts().find(id); own != engineTexts().end()) next->texts = own->second;
    else next->texts = engineTexts().at("en");
    for (const auto& from : {all.offered.front().id, id})
        for (const auto& [key, value] : all.games[from]) next->texts[key] = value;
    all.chosen = std::move(next);
    return true;
}

std::string language() { return chosen()->id; }

bool hasText(const std::string& key) { return chosen()->texts.count(key) != 0; }

std::string text(const std::string& key) {
    const auto now = chosen();
    const auto found = now->texts.find(key);
    const auto& words = found == now->texts.end() ? key : found->second;
    return words.find('{') == std::string::npos ? words : filled(words, {});
}

std::string TextKey::str() const { return *key ? text(std::string(key)) : std::string(); }

std::string text(const std::string& key, TextValues values) {
    const auto now = chosen();
    const auto found = now->texts.find(key);
    return filled(found == now->texts.end() ? key : found->second, values); // once: a value is not read again
}

std::string text(const std::string& key, const std::map<std::string, std::string>& values) {
    const auto now = chosen();
    const auto found = now->texts.find(key);
    return fill(found == now->texts.end() ? key : found->second, values);
}

void setTextConstant(const std::string& name, const std::string& words) {
    auto& all = store();
    const std::lock_guard<std::mutex> lock(all.mutex);
    all.constants[name] = words;
}
std::string textConstant(const std::string& name, const std::string& otherwise) {
    auto& all = store();
    const std::lock_guard<std::mutex> lock(all.mutex);
    const auto found = all.constants.find(name);
    return found == all.constants.end() ? otherwise : found->second;
}

std::string textOf(const std::string& key, long count, TextValues values) {
    auto words = text(key + (count == 1 ? ".one" : ".other"), {{"count", count}});
    return values.size() == 0 ? words : filled(std::move(words), values);
}

std::string wantedLanguage(const std::filesystem::path& folder) {
    std::string id;
    if (std::ifstream file(folder / "language.cfg"); file >> id) return id;
#if defined(_WIN32)
    wchar_t name[LOCALE_NAME_MAX_LENGTH] = {};
    if (GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH) > 2)
        for (int i = 0; i < 2; ++i) id += char(name[i]);
#else
    for (const char* variable : {"LC_ALL", "LC_MESSAGES", "LANG"})
        if (const char* value = std::getenv(variable); value && std::string(value).size() >= 2 && std::string(value) != "POSIX") { id = std::string(value).substr(0, 2); break; }
#endif
    return id;
}

bool saveLanguage(const std::filesystem::path& folder, const std::string& id) {
    std::error_code code;
    std::filesystem::create_directories(folder, code);
    std::ofstream file(folder / "language.cfg", std::ios::trunc);
    file << id << '\n';
    return bool(file);
}

} // namespace fuhgame::runtime
