#pragma once

/// @file game_hud.hpp
/// @brief A drawn HUD, described by a native module: stocks with pictures, a clock, two or more modes
/// with their own buttons, speech bubbles. The module says what to show, the engine lays it out, draws it and
/// answers clicks with `runtime::Command{"hud.<id>"}`.

#include <fuhgl/math.hpp>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace fuhgame::hud {

/// Pixel rectangle, (0,0) top left.
struct HudRect {
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    bool contains(float px, float py) const noexcept { return px >= x && px < x + w && py >= y && py < y + h; }
};

/// A square picture, RGBA, 8 bits, rows from the top. Usually from `HudPainter`.
/// With a `height` it is a large picture `size` pixels wide for a HudBoard, e.g. from loadHudPicture().
struct HudPicture {
    std::string name;
    int size = 0;
    std::vector<unsigned char> rgba;
    int height = 0; ///< 0: square, at most 128 pixels
    static constexpr int largest = 2048; ///< pixels per side of a large picture
};
/// A PNG or JPEG file as a large picture; nothing when it is missing, broken or too large.
std::optional<HudPicture> loadHudPicture(const std::string& file, std::string name);

struct HudGlyph { unsigned code = 0; float x = 0, y = 0, w = 0, h = 0, left = 0, top = 0, advance = 0; };
/// A font as one coverage picture (8 bits per pixel, rows from the top) with metrics in its pixels. The engine brings
/// only pixelHudFont(); a game hands in its own, see `tools/make_hud_font.py` and NativeModule::hudFont.
struct HudFont {
    int em = 0;                 ///< pixels of the em square the glyphs were drawn with
    int width = 0, height = 0;  ///< of the picture
    std::vector<HudGlyph> glyphs;
    std::vector<unsigned char> coverage;
    bool smooth = true;         ///< false: hard pixels when enlarged

    bool valid() const;
    /// One entry per character of UTF-8 text; what the font lacks becomes '?'.
    std::vector<const HudGlyph*> layout(const std::string& text) const;
    /// Width of a line drawn with an em square of `size`.
    float textWidth(const std::string& text, float size) const;
    std::vector<std::string> wrap(const std::string& text, float size, float width) const;
};
/// The 8x8 pixel font of the engine with German letters.
HudFont pixelHudFont();
/// Unpacks what `tools/make_hud_font.py` writes: 4 bits per pixel, base64 in any number of pieces.
std::vector<unsigned char> unpackHudCoverage(const char* const* pieces, std::size_t count);

/// Colours and proportions. The defaults are neutral: dark panels, thin edge, no print dots.
struct HudStyle {
    using Colour = fuhgl::math::Vec4;
    Colour panel{0.10f, 0.12f, 0.16f, 1.f}, text{0.96f, 0.95f, 0.90f, 1.f}, edge{0.42f, 0.46f, 0.54f, 1.f};
    Colour disabled{0.20f, 0.21f, 0.24f, 1.f}, disabledText{0.50f, 0.51f, 0.54f, 1.f};
    Colour highlight{0.30f, 0.52f, 0.78f, 1.f};  ///< hover, progress, chosen menu item
    Colour danger{0.78f, 0.24f, 0.20f, 1.f}, good{0.34f, 0.66f, 0.34f, 1.f};
    Colour bubble{0.14f, 0.16f, 0.21f, 1.f};     ///< notes; their text uses `text`
    Colour key{0.24f, 0.27f, 0.34f, 1.f};        ///< the little letter keys
    Colour outline{0.03f, 0.03f, 0.05f, 1.f};    ///< around text without a panel
    Colour light{1.f, 1.f, 1.f, 1.f};            ///< text on coloured ground
    Colour title{1.f, 0.90f, 0.55f, 1.f};        ///< warning, banner, menu title
    Colour hitOthers{1.f, 0.90f, 0.32f, 1.f}, hitOwn{1.f, 0.36f, 0.28f, 1.f}; ///< damage numbers
    float edgeWidth = 1.f;   ///< units; at least one pixel
    float corners = 0.6f;    ///< factor on all rounded corners, 0 = square
    float opacity = 0.88f;   ///< of the panels
    float shadow = 0.2f;     ///< darkness of the hard shadow, 0 = none
    bool dots = false;       ///< printed dots in the corner of a panel
    float size = 1.f;        ///< factor on everything, 0.5..2
    bool compact = false;    ///< lower cards and panels, buttons of the corner with a key show their title only under the mouse: more of the world is seen
    bool talkBelow = false;  ///< conversations of quests stand at the lower edge instead of above the cards (HudDialog::bottom)
    static constexpr std::size_t mostCards = 9; ///< as many fit beside `info` on every window
};

/// What stands on the screen while a level loads. The Player adds the bar and the name of the running step.
struct HudLoading {
    std::string title, subtitle;     ///< "Adorf", "Halte den Markt"
    std::string hint;                ///< wrapped below the bar, e.g. a tip
    std::optional<HudPicture> image; ///< a large picture that fills the window, cut at its longer side
    HudStyle style;
    bool quiet = false;              ///< nothing is drawn: the last picture of the level that was left stays until the new one is there
};

/// Paints small comic pictures in code: every shape gets an ink outline, a lit and a shaded side.
/// Coordinates 0..1, (0,0) top left.
class HudPainter {
public:
    using Colour = fuhgl::math::Vec3;
    using Point = fuhgl::math::Vec2;
    explicit HudPainter(int size = 96, float ink = 0.035f);
    HudPainter& ellipse(Point middle, Point radius, Colour colour);
    HudPainter& capsule(Point from, Point to, float radiusFrom, float radiusTo, Colour colour);
    HudPainter& polygon(const std::vector<Point>& points, Colour colour, float round = 0.f);
    /// Without outline and shading: eyes, grain, reflections.
    HudPainter& stroke(Point from, Point to, float width, Colour colour);
    HudPainter& dot(Point middle, Point radius, Colour colour);
    HudPicture picture(std::string name) const;

private:
    void paint(const std::function<float(float, float)>& distance, Colour colour, bool outlined);
    int size_, fine_;
    float ink_;
    std::vector<float> rgba_; ///< premultiplied, `fine_` pixels per side
};

/// Something counted, with a picture that may grow with the amount (one log, a few, a pile).
struct HudStock {
    std::string variable;   ///< game or level variable ("game.wood") read by the host; empty: `amount`
    double amount = 0;
    std::vector<std::pair<double, std::string>> pictures; ///< from this amount on, ascending
    std::string suffix;     ///< after the number ("/5")
    std::string picture() const;
};
struct HudCost {
    std::string variable, picture;
    double amount = 0;
    bool enough = true;     ///< set by resolveHud()
};
/// The card beside something the mouse rests on: what it is, what it would replace and what changes.
struct HudTip {
    struct Line {
        std::string label, value;     ///< "Schaden", "+12 %"
        int verdict = 0;              ///< 1 = good (green, arrow up), -1 = bad (red, arrow down), 0 = neutral
    };
    struct Change {
        std::string label, before, after, by; ///< "Leben", "60", "74", "+14"
        int verdict = 0;                      ///< as above
        float from = 0.f, to = 0.f;           ///< 0..1: two lengths of the same bar, the part between them in green or red
    };
    struct Card {
        std::string head, picture, title, kind; ///< "Angelegt", picture, name, "Seltene Waffe"
        std::optional<fuhgl::math::Vec3> tint = std::nullopt;
        std::vector<Line> lines;      ///< at most 9
        std::string text;             ///< wrapped, small, e.g. a story or an effect
    };
    Card card;
    std::optional<Card> other;        ///< drawn left of `card`, e.g. what is worn now
    std::string heading;              ///< above the changes
    std::vector<Change> changes;      ///< at most 12
    std::string summary, hint;        ///< a coloured strip and a small last line
    int verdict = 0;                  ///< colour of the strip
};

struct HudButton {
    std::string id;         ///< a click sends `Command{"hud.<id>"}`; "engine.follow" lets the camera follow the hero
    std::string picture, title, key; ///< `key`: letter shown in the corner
    std::vector<HudCost> cost;
    std::string badge;      ///< small number at the picture
    bool enabled = true, chosen = false;
    float wait = 0.f;       ///< 0..1: still to wait, darkens the card from below; `badge` may name the seconds
    std::optional<fuhgl::math::Vec3> tint = std::nullopt; ///< frame and title of a card, e.g. how rare a find is
    std::optional<HudTip> tip = std::nullopt; ///< what it does, while the pointer rests on it; for cards, tabs, corner and meters
};
struct HudInfo {
    std::string picture, title, text; ///< `text` is wrapped
    float bar = -1.f;       ///< 0..1, below 0: none
    std::string barText;
    float progress = -1.f;  ///< 0..1: a thin second bar, e.g. experience; below 0: none
};
struct HudClock {
    std::string picture, title, text;
    float progress = -1.f;  ///< 0..1, below 0: none
};

/// What to do next, for a tutorial or a quest.
struct HudGuide {
    std::string picture, title, text; ///< `text` is wrapped
    int step = 0, steps = 0;          ///< a row of dots, `step` of them filled; 0 steps: none
};

/// Somebody speaks: portrait, name, text and the answers, one per row. Stands
/// above the cards, so the game goes on below it, or with `bottom` at the lower
/// edge in their place. See runtime::showQuestOffer().
struct HudDialog {
    std::string picture, title, text; ///< `text` is wrapped, at most 6 lines
    std::vector<HudButton> options;   ///< at most 6; `enabled` false: shown, but locked
    bool bottom = false;              ///< instead of modes, info, details and actions: makeRoom() takes those away meanwhile
    bool row = false;                 ///< short answers side by side at the right, e.g. "on" and "skip"
    int step = 0, steps = 0;          ///< one little bar per step, e.g. the lines of a scene; 0 steps: none
};

/// Something that fills up, e.g. anger, a ship's shield, the way to the next wave; `buttons` appear below it, e.g. once it is full.
struct HudMeter {
    std::string picture, title, text; ///< `text` stands in the bar
    float value = 0.f;                ///< 0..1; full it glows
    std::optional<fuhgl::math::Vec3> tint = std::nullopt; ///< of the bar; default `highlight`
    std::vector<HudButton> buttons;   ///< one per row
};

/// Covers the whole HUD: a travel map, a level list, a page of a story. The game decides when it is open and what a
/// click means; as long as it is there, no click reaches the world or another button.
struct HudBoard {
    struct Mark {
        HudButton button;             ///< `tint` colours the disc, `badge` sits at its edge; a click sends `Command{"hud.<id>"}`
        float x = 0.5f, y = 0.5f;     ///< on the picture, 0..1 from the top left
        std::string text;             ///< small second line of the label
        bool left = false;            ///< the label stands left of the disc
    };
    struct Link {
        std::string from, to;         ///< button IDs of two marks
        bool strong = false;          ///< in `highlight` instead of pale
    };
    struct Label { std::string text; float x = 0.5f, y = 0.5f, size = 18.f; }; ///< its middle on the picture, 0..1
    std::string title, picture;       ///< `picture`: a large one, or empty for plain ground
    float aspect = 1.5f;              ///< width : height of the picture
    std::vector<Mark> marks;
    std::vector<Link> links;          ///< dotted ways
    std::vector<Label> labels;        ///< headings on the picture
    std::optional<HudInfo> info;      ///< on the right; `text` is wrapped
    std::vector<std::string> details; ///< below it, one line each, at most 8
    std::vector<HudButton> buttons;   ///< at the bottom right, one per row, at most 4
};

/// A bag in cells beside a figure with places for what it wears. The game decides what a click means:
/// `Command{"hud.<id>"}` for the left button, `Command{"hud.<id>.alt"}` for the right one.
struct HudInventory {
    struct Item {
        HudButton button;             ///< `tint`: how rare it is, `badge`: small number, `chosen`: a frame, e.g. just found
        int x = 0, y = 0, w = 1, h = 1; ///< cells; ignored in a slot
        int verdict = 0;              ///< an arrow in the corner: better or worse than what is worn
        HudTip tip;
    };
    struct Slot {
        std::string picture, title;   ///< faint picture and name while it is empty
        float x = 0.f, y = 0.f, w = 0.2f, h = 0.2f; ///< on the figure's ground, 0..1 from the top left
        std::optional<Item> item;
    };
    struct Total { std::string picture, label, value; };
    std::string title, slotsTitle, bagTitle, text; ///< `text`: one line below the bag, e.g. how to use it
    std::string figure;               ///< large picture behind the slots, may be empty
    bool hero = false;                ///< the runtime::Hero stands in front of it, lit, turning a little, with all he wears
    std::vector<Slot> slots;
    int columns = 10, rows = 6;       ///< at most 14 x 10
    std::vector<Item> items;
    std::vector<Total> totals;        ///< at most 12, in two columns below the bag
    std::vector<HudButton> buttons;   ///< at the bottom right, at most 4 in one row
};

/// A small map of the surroundings at the bottom right, north (-Z) up. The game says what is on it, so it also decides what stays hidden.
/// The host draws the ground below: where one can walk and where not.
struct HudMap {
    enum class Shape { Dot, Square, Arrow }; ///< Arrow: a dot that looks along `yaw`
    struct Mark {
        std::string at;               ///< placement of the level, its position replaces `point`; unknown: not shown
        fuhgl::math::Vec3 point{};    ///< world
        fuhgl::math::Vec3 colour{1.f, 1.f, 1.f};
        float size = 5.f;             ///< units across
        Shape shape = Shape::Dot;
        float yaw = 0.f;
        float sight = 0.f;            ///< metres this one sees
        bool unseen = false;          ///< shown only while a mark with `sight` sees it
        bool alert = false;           ///< something critical: a ring spreads from it, and outside the map it stays at the edge
    };
    std::string at;                   ///< placement in the middle; empty: `middle`
    fuhgl::math::Vec3 middle{};
    float radius = 100.f;             ///< metres from the middle to the edge
    std::vector<std::string> fit;     ///< placements that all have to be on it: they replace middle and radius
    HudButton button;                 ///< a click anywhere on the map, e.g. to make it larger; only with an `id`
    float side = 132.f;               ///< units, 80 to 240
    bool routes = true;               ///< the ways of runtime::RoutePreview are drawn in
    std::vector<std::vector<fuhgl::math::Vec3>> lines; ///< world; the host adds the routes
    fuhgl::math::Vec3 lineColour{.86f, .22f, .16f};
    std::vector<Mark> marks;          ///< the last one lies on top
    /// 0..1 from the top left; outside that range it is not on the map.
    fuhgl::math::Vec2 place(const fuhgl::math::Vec3& world) const;
};
/// Finds the placements and leaves only what there is to draw: who is not seen stays hidden, marks outside the map go unless they are an alert, and of many
/// equal ones on the same spot only one stays, so a horde of thousands costs no more than the map has room for.
void resolveMap(HudMap& map, const std::function<bool(const std::string&, fuhgl::math::Vec3&)>& locate);
/// The ground as a picture of `size` x `size` pixels. `walkable`: nothing = unknown, drawn in between.
HudPicture mapGround(const HudMap& map, int size, const std::function<std::optional<bool>(float x, float z)>& walkable);

/// Optional game-authored picture centred on the viewport, never a click target.
/// A missing picture or non-positive size draws nothing.
struct HudReticle {
    std::string picture; ///< name registered in NativeModule::hudPictures
    float size = 28.f;   ///< square side in HUD units, scaled with the viewport
};

/// Optional lit model in a lower-right, non-interactive Ego overlay. The
/// desktop Player reuses FigureView; this is not a world object or a raycast.
/// Unsupported graphics, invalid parameters and missing models draw nothing.
struct HudViewModel {
    std::string model;            ///< name in the existing model catalogue
    std::size_t frame = 0;        ///< authored frame index, clamped to the last frame
    float turn = 0.f;            ///< radians around the upright axis
    float tall = 1.f;            ///< model-space height shown by FigureView
    float height = .40f;         ///< fraction of viewport height, bounded to .15.. .45
    float aspect = 1.25f;        ///< overlay width / height, bounded to .75..2
};

struct GameHud {
    std::optional<HudMap> map;       ///< bottom right, above the cards where they reach that far
    std::optional<HudBoard> board;   ///< covers everything else
    std::optional<HudInventory> inventory; ///< covers everything but `board`
    std::vector<HudStock> stocks;    ///< top left
    std::vector<HudStock> counters;  ///< top right
    std::optional<HudClock> clock;   ///< top middle
    std::vector<HudButton> corner;   ///< below the counters
    std::vector<HudMeter> meters;    ///< below the stocks
    std::vector<HudButton> modes;    ///< tabs above `info`
    std::optional<HudInfo> info;     ///< bottom left
    std::vector<std::string> details; ///< lines in a panel above `actions`: a comparison, a description; at most 8
    std::vector<HudButton> actions;  ///< cards along the bottom, at most HudStyle::mostCards
    std::optional<HudGuide> guide;   ///< below the clock
    std::optional<HudDialog> dialog; ///< above the cards
    std::string warning;             ///< loud, below the clock and the guide
    std::vector<std::string> notes;  ///< speech bubbles; each fades some seconds after it first appears
    fuhgl::math::Vec3 accent{0.98f, 0.62f, 0.16f}; ///< colour of the current mode
    bool damageNumbers = false;      ///< the damage pops up above whom it hit (runtime::DamageNumbers)
    HudStyle style;
    std::optional<HudReticle> reticle; ///< off by default; hidden by board, inventory, dialog or end banner
    std::optional<HudViewModel> viewModel; ///< off by default; Ego-only, below other HUD
};

/// Takes away what a HudDialog with `bottom` stands on. resolveHud() does it too.
void makeRoom(GameHud& hud);
/// Fills amounts and `enough` from the rule variables.
void resolveHud(GameHud& hud, const std::function<std::optional<double>(const std::string&)>& value);

/// Pixel rectangles of everything, for drawing and clicks. GL-free.
struct GameHudLayout {
    float scale = 1.f;               ///< pixels per unit; the layout is made for at least 1100 x 620 units
    std::vector<HudRect> stocks, counters, corner, modes, actions, meters;
    std::vector<std::vector<HudRect>> meterButtons; ///< per meter
    HudRect clock, info, details, guide, dialog, map;
    std::vector<HudRect> dialogOptions;
    HudRect board, boardPicture, boardSide;  ///< with GameHud::board only these and the next two count
    std::vector<HudRect> boardMarks, boardButtons;
    HudRect inventory, inventoryFigure, inventoryBag, inventoryTotals; ///< with GameHud::inventory only these and the next three count
    std::vector<HudRect> inventorySlots, inventoryItems, inventoryButtons;
    float notesBottom = 0.f, notesMiddle = 0.f;
    HudRect reticle; ///< non-interactive; zero size when hidden
    HudRect viewModel; ///< lower-right non-interactive model viewport
};
GameHudLayout layoutGameHud(const GameHud& hud, const HudFont& font, int width, int height);
/// Share of the window the HUD covers, 0..1, without board and inventory; for tests and comparisons.
float hudShare(const GameHudLayout& layout, int width, int height);
/// A button of the corner that shows only picture and key (HudStyle::compact).
bool cornerShort(const GameHud& hud, const HudButton& button);
/// The button under a pixel with its rectangle, nullptr when there is none.
const HudButton* hudButtonAt(const GameHud& hud, const GameHudLayout& layout, float x, float y, HudRect* where = nullptr);
/// The item of the inventory under a pixel with its rectangle, nullptr when there is none.
const HudInventory::Item* hudItemAt(const GameHud& hud, const GameHudLayout& layout, float x, float y, HudRect* where = nullptr);
/// Where the card of an item goes: beside it, `stacked` above or below it, always inside the window. The rest is laid out from the top.
struct HudTipLayout {
    HudRect all, card, other, changes, summary;
    float scale = 1.f;
};
HudTipLayout layoutHudTip(const HudTip& tip, const HudFont& font, const HudRect& beside, float scale, int width, int height, bool stacked = false);
/// The middle of a button or item, for tests and keyboards; false when it is not shown.
bool hudPlaceOf(const GameHud& hud, const GameHudLayout& layout, const std::string& id, float& x, float& y);
/// Any part of the HUD: a click there does not reach the world.
bool hudCovers(const GameHud& hud, const GameHudLayout& layout, float x, float y);
const HudButton* hudButton(const GameHud& hud, const std::string& id);

/// What stands on the picture of a key: a game writes the key it asks for ("N"), the player may have chosen another or hold a
/// controller. Set by runtime::KeyMap::announce(); unknown keys show themselves. Main thread only.
void setShownKey(const std::string& key, const std::string& shown);
const std::string& shownKey(const std::string& key);

} // namespace fuhgame::hud
