#pragma once

#include <fuhgame/project/level_landscape.hpp>
#include <fuhgame/project/level_logic.hpp>
#include <fuhgame/project/manifest.hpp>
#include <fuhgame/project/prefab.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>

namespace fuhgame::project {

enum class LevelMode { Authored, Procedural, Hybrid };
/// Camera a play session starts with; optional "camera" member, absent = Behind.
enum class LevelCamera { Behind, Above, Eyes };
const char* levelCameraName(LevelCamera camera) noexcept;
bool parseLevelCamera(const std::string& name, LevelCamera& camera) noexcept;

/// Weather and time of day of a level, as far as sound goes (AUD-5): rain, wind, thunder, birds by
/// day and crickets by night. Optional "ambience" member; absent = no weather sounds.
struct LevelAmbience {
    std::string weather = "clear"; ///< "clear", "cloudy", "rain" or "storm"
    double timeOfDay = 12;         ///< hours, 0..24 (12 = noon)
    double wind = 0.3;             ///< 0 (still) .. 1 (gale)
    bool valid() const noexcept;
    bool operator==(const LevelAmbience& other) const noexcept {
        return weather == other.weather && timeOfDay == other.timeOfDay && wind == other.wind;
    }
};
bool validLevelWeather(const std::string& name) noexcept;
fuhglgraphics::io::Json levelAmbienceJson(const LevelAmbience& ambience);
/// Strict: exactly the members weather, timeOfDay and wind (all required), values in range.
bool parseLevelAmbience(const fuhglgraphics::io::Json& value, LevelAmbience& output, std::string& error);

/// Placement TRS is local to the level. It is separate from the prefab's
/// own root TRS; the runtime uses existing parent nodes to compose them.
struct LevelTransform {
    std::array<double, 3> translation{0, 0, 0};
    std::array<double, 3> rotationDegrees{0, 0, 0};
    std::array<double, 3> scale{1, 1, 1};
};

/// Instance-local physical properties of a dynamic prefab body. A replacement
/// is complete; absence inherits the resolved prefab/variant. No asset is edited.
struct LevelBodyProperties {
    double mass = 1.0;       ///< kg, 0.05 .. 1000
    double bounce = 0.3;     ///< restitution 0 .. 1
    double friction = 0.5;    ///< friction 0 .. 1
    bool continuousCollision = true;
    bool valid() const noexcept;
};
/// Shared strict representation for level serialization and editor commands.
fuhglgraphics::io::Json levelBodyPropertiesJson(const LevelBodyProperties& properties);
bool parseLevelBodyProperties(const fuhglgraphics::io::Json& value, LevelBodyProperties& output, std::string& error);

/// Complete instance-local collider geometry. Dimensions are full, unscaled
/// metres; offset is from the default bottom-centre, in world-aligned body
/// axes before placement scaling. Round shapes use equal X/Z diameters.
struct LevelCollider {
    std::string shape = "box";
    std::array<double,3> size{1,1,1};
    std::array<double,3> offset{0,0,0};
    bool valid() const noexcept;
};
fuhglgraphics::io::Json levelColliderJson(const LevelCollider& collider);
bool parseLevelCollider(const fuhglgraphics::io::Json& value, LevelCollider& output, std::string& error);

/// Dimensionless contact coefficients, independent of geometry, mass and appearance.
struct LevelContactMaterial {
    double friction = .5;
    double bounce = .3;
    bool valid() const noexcept;
};
fuhglgraphics::io::Json levelContactMaterialJson(const LevelContactMaterial& material);
bool parseLevelContactMaterial(const fuhglgraphics::io::Json& value, LevelContactMaterial& output, std::string& error);
/// Illustrative starting values, not measured physical material constants.
const std::map<std::string, LevelContactMaterial>& builtinContactMaterials();

struct LevelPlacement {
    std::string id;
    std::string prefabAssetId;  ///< Logical manifest ID of a prefab JSON document.
    std::string variantAssetId; ///< Optional logical manifest ID of a variant document.
    LevelTransform transform;
    /// Key is the stable prefab entity ID; multiple bodies in a prefab can
    /// be independently configured. Applied after prefab variant resolution.
    std::map<std::string, LevelBodyProperties> bodyProperties;
    std::map<std::string, LevelCollider> colliders; ///< independently inherited geometry
    std::map<std::string, LevelContactMaterial> bodyMaterials; ///< copied values per entity, not preset references
    /// Per-instance values for linked native component fields, after prefab/variant resolution.
    std::vector<FieldOverride> nativeFields;
    /// Share of triangles kept when drawing the period props of this placement
    /// (minMeshDetail..100 percent, 100 = full mesh). Collision is unaffected.
    static constexpr int minMeshDetail = 5;
    int meshDetail = 100;
};

/// The generator is a registered native strategy, never executable data.
/// Its version and seed are saved alongside JSON parameters, not its mesh.
struct LevelGeneratorSpec {
    std::string id;
    int version = 1;
    std::uint32_t seed = 0;
    fuhglgraphics::io::Json parameters;
};

/// A full replacement or removal of one stable generated placement. A
/// replacement must retain targetId. The original generated data is immutable.
struct GeneratedOverride {
    std::string targetId;
    std::optional<LevelPlacement> replacement;
};

enum class LevelWorldKind { Geo, Dungeon };

/// Parameters of a modular dungeon (FuhGlGraphics generateDungeonLevel):
/// rooms on a cell grid joined by corridors, period props and lights. The
/// level stores parameters only; the same values always build the same rooms.
/// Manual change of one generated dungeon room, keyed by its room id.
struct DungeonRoomOverride {
    unsigned room = 0;
    std::string tag;        ///< Game label, e.g. "boss" ("" = none; same rules as IDs)
    bool clearProps = false; ///< Remove generated furniture and lights (doors stay)
    /// New room role ("" = keep): hall, chamber, storage, vault, workshop,
    /// chapel, prison, kitchen, refectory, armory, library, crypt;
    /// never on the entrance or exit. Furniture, lights and doors follow it.
    std::string type;
};

/// Places a prefab on the spawn sockets of matching rooms when the level is
/// played. Rooms match by tag (room override) or by generator room type; with
/// neither, every room except the entrance matches. Rules apply in order and
/// never share a socket.
struct DungeonSpawnRule {
    std::string tag;            ///< "" = any tag
    std::string roomType;       ///< "" = any type; entrance, exit, hall, chamber, storage, vault, workshop,
                                ///< chapel, prison, kitchen, refectory, armory, library, crypt
    std::string prefabAssetId;  ///< manifest prefab
    int count = 1;              ///< 1..4 per room (fewer when the room has fewer sockets)
};

struct LevelDungeon {
    std::string era = "medieval";     ///< "medieval", "antique" or "modern"
    int gridWidth = 6, gridDepth = 6; ///< 2..24 cells each
    int roomCount = 9;                ///< 2..64, at most gridWidth * gridDepth
    int loops = 2;                    ///< 0..64 extra connections
    double largeRoomChance = 0.45;    ///< 0..1
    double cellSize = 9;              ///< 6..20 world units
    double doorChance = 0.5;          ///< 0..1
    bool furnish = true;              ///< furniture, containers, lights
    bool ornate = true;               ///< tiles, masonry, trim
    int grandRooms = 0;               ///< 0..8 great halls of 6 to 9 cells, by turns a sanctuary and a refectory
    double gloom = 0;                 ///< 0..1: how much of the light that comes from nowhere is missing; 1 = torches and lamps only
    double decay = 0;                 ///< 0..1: cobwebs, rubble, bones, timber props
    double crooked = 0;               ///< 0..1: walls lean and nothing is quite straight; passages stay open
    /// Shares 0..1 of the ordinary rooms with a special role, at most two rooms each (FuhGlGraphics: roomMix).
    double chapels = 0, prisons = 0, kitchens = 0, armories = 0, libraries = 0, crypts = 0;
    /// Above 0 the seed grows a natural cave instead of built rooms (FuhGlGraphics: generateCaveLevel): up to 32 chambers
    /// joined by winding tunnels. `grandRooms` gives up to four vast halls, with
    /// `water` every other one holds a lake. Room roles and doors do not apply, room ids are chamber ids.
    double cave = 0;
    double rugged = 0;                ///< cave, 0..1: walls broken into blocks, ledges and clefts
    double relief = 0;                ///< cave, 0..1: height steps between chambers, up to 3 m on ramps
    double water = 0;                 ///< cave, 0..1: puddles, lakes and from 0.5 on a stream with a waterfall
    double crystals = 0, fungi = 0;   ///< cave, 0..1: chambers with glowing crystals or mushrooms
    double mines = 0;                 ///< cave, 0..1: tunnels that are mine galleries with timber and rails
    /// Room overrides apply only to the layout they were made for: the
    /// generator's topology hash (decimal) must match, else generation fails.
    std::string overridesTopology;
    std::vector<DungeonRoomOverride> roomOverrides; ///< sorted by room, unique, at most 64
    std::vector<DungeonSpawnRule> spawnRules;       ///< at most 32
};

/// The optional numbers 0..1 of a dungeon world by their names in documents and commands; 0 is left out when saving.
struct DungeonShare { const char* name; double LevelDungeon::*value; };
inline constexpr DungeonShare dungeonShares[] = {
    {"gloom", &LevelDungeon::gloom}, {"decay", &LevelDungeon::decay}, {"crooked", &LevelDungeon::crooked},
    {"chapels", &LevelDungeon::chapels}, {"prisons", &LevelDungeon::prisons}, {"kitchens", &LevelDungeon::kitchens},
    {"armories", &LevelDungeon::armories}, {"libraries", &LevelDungeon::libraries}, {"crypts", &LevelDungeon::crypts},
    {"cave", &LevelDungeon::cave}, {"rugged", &LevelDungeon::rugged}, {"relief", &LevelDungeon::relief}, {"water", &LevelDungeon::water},
    {"crystals", &LevelDungeon::crystals}, {"fungi", &LevelDungeon::fungi}, {"mines", &LevelDungeon::mines}};

/// The world under the placements (format v2): imported real-world terrain
/// ("geo") or a generated modular dungeon ("dungeon"). For geo worlds the
/// data are manifest assets prepared by the FuhGlGraphics geo tools: a heightmap with its
/// sidecar JSON next to it, and optional OpenStreetMap features in heightmap
/// pixels. The level stores references and parameters, never generated meshes.
struct LevelWorld {
    static constexpr int minGrid = 33, maxGrid = 1025;
    LevelWorldKind kind = LevelWorldKind::Geo;
    std::string heightmapAssetId;
    std::string featuresAssetId; ///< Optional OSM features asset ("" = terrain only).
    std::uint32_t seed = 1;      ///< Geo: procedural details; dungeon: the layout seed.
    int grid = 257;              ///< Terrain samples per side.
    double worldSize = 0;        ///< World units across the square crop; 0 = real meters.
    LevelDungeon dungeon;        ///< Only for kind Dungeon (geo fields stay empty).
    std::optional<LevelLandscape> landscape; ///< Only for kind Geo: plants, wind, life, era.
};

/// Authored velocity drive in child-friendly degrees per second and physical
/// torque in N*m. Zero speed brakes; no motor means a passive hinge.
struct LevelMotor {
    double speedDegreesPerSecond = 0;
    double maxTorque = 100;
    bool valid() const noexcept;
};
/// Shared strict contract for creating a motor and changing/removing it later.
fuhglgraphics::io::Json levelMotorJson(const std::optional<LevelMotor>& motor);
bool parseLevelMotor(const fuhglgraphics::io::Json& value, std::optional<LevelMotor>& output, std::string& error);

/// Linear drive in metres per second and newtons. Its units intentionally
/// differ from LevelMotor so callers cannot accidentally pass angular units.
struct LevelSliderMotor {
    double speedMetersPerSecond = 0;
    double maxForce = 100;
    bool valid() const noexcept;
};
fuhglgraphics::io::Json levelSliderMotorJson(const std::optional<LevelSliderMotor>& motor);
bool parseLevelSliderMotor(const fuhglgraphics::io::Json& value, std::optional<LevelSliderMotor>& output, std::string& error);

/// A reusable, optional position controller. The joint kind defines units:
/// degrees/degree/s/N*m for hinges, metres/m/s/N for sliders.
struct ServoAction {
    std::string trigger; ///< Stable authored placement with one trigger.zone.
    std::string phase = "enter"; ///< enter / exit (honours the zone's once flag)
    double target = 0;
};
struct LevelServo {
    double target = 0, maxSpeed = 1, maxEffort = 100;
    std::vector<ServoAction> actions; ///< Independent rules, not a prescribed route.
};
constexpr std::size_t maxServoActions = 32;
fuhglgraphics::io::Json levelServoJson(const std::optional<LevelServo>& servo);
bool parseLevelServo(const fuhglgraphics::io::Json& value, std::optional<LevelServo>& output, std::string& error);

/// Authored axial spring settings in SI units. Zero stiffness or damping
/// is allowed independently, but at least one must be positive.
struct LevelSpring {
    double stiffnessNewtonsPerMeter = 100, dampingNewtonSecondsPerMeter = 10, equilibriumMeters = 0;
    bool valid() const noexcept;
};
fuhglgraphics::io::Json levelSpringJson(const LevelSpring& spring);
bool parseLevelSpring(const fuhglgraphics::io::Json& value, LevelSpring& output, std::string& error);

/// Optional independent solver-reaction thresholds in N and N*m.
struct LevelBreakLimits {
    std::optional<double> forceNewtons, torqueNewtonMeters;
    bool valid() const noexcept;
};
fuhglgraphics::io::Json levelBreakLimitsJson(const std::optional<LevelBreakLimits>& limits);
bool parseLevelBreakLimits(const fuhglgraphics::io::Json& value, std::optional<LevelBreakLimits>& output, std::string& error);

/// A connection between two authored placements, each containing exactly
/// one physics.body, at least one dynamic. Its default pivot is their
/// centre-of-mass midpoint at play start; an optional world-axis offset
/// follows that midpoint when either authored placement moves.
/// A hinge rotates around a world axis at creation, with an optional symmetric
/// limit in degrees. Stable placement IDs survive save, undo and replay.
struct LevelJoint {
    std::string id, a, b;
    std::string kind = "fixed"; ///< fixed, hinge, slider, ball or spring
    std::string axis = "z";     ///< x, y or z (fixed/ball always z; no axis)
    std::optional<double> limitDegrees; ///< hinge only, 1..179; absent = free
    std::optional<std::array<double, 3>> pivotOffset; ///< metres from rest midpoint; absent = zero
    std::optional<LevelMotor> motor; ///< hinge only; absent = passive
    std::optional<std::array<double,2>> travelMeters; ///< slider/spring: lower, upper relative to rest; absent = free
    std::optional<LevelSliderMotor> sliderMotor; ///< slider only; absent = passive
    std::optional<LevelServo> servo; ///< exclusive with constant velocity motors
    std::optional<LevelSpring> spring; ///< required for spring joints
    std::optional<LevelBreakLimits> breakLimits; ///< optional on every joint kind
};
/// Validate shape-specific target, speed, effort and rule uniqueness.
bool validateServo(const LevelJoint& joint, const LevelServo& servo, std::string& error);
constexpr std::size_t maxLevelJoints = 256;
/// Shared strict JSON contract for project documents and editor/MCP tools.
fuhglgraphics::io::Json levelJointJson(const LevelJoint& joint);
bool parseLevelJoint(const fuhglgraphics::io::Json& value, LevelJoint& output, std::string& error);

struct LevelDocument {
    /// v2 adds "world"; v1 documents load with world = null and save as v2.
    static constexpr int currentFormatVersion = 2;
    int formatVersion = currentFormatVersion;
    std::string id;
    LevelMode mode = LevelMode::Authored;
    std::vector<LevelPlacement> authored;
    std::optional<LevelGeneratorSpec> generator;
    std::vector<GeneratedOverride> overrides;
    std::optional<LevelWorld> world;
    LevelCamera camera = LevelCamera::Behind;
    std::optional<LevelAmbience> ambience; ///< optional v2 field; absent = no weather sounds
    std::vector<LevelJoint> joints; ///< optional v2 field; absent = no connections
    std::map<std::string, LevelContactMaterial> materialPresets; ///< optional level-local user templates
    LevelLogic logic; ///< optional v2 field "logic": variables, timers and rules (M5); absent = none
};

/// A trusted generator must deterministically produce placements in a stable
/// order for the same version, seed and parameters. Validate its own semantic
/// parameters and report errors; never mutate project files or runtime state.
using LevelGenerator = std::function<bool(const LevelGeneratorSpec&,
    std::vector<LevelPlacement>&, std::string&)>;

class LevelGenerators {
public:
    bool add(std::string id, int version, LevelGenerator generator, std::string& error);
    const LevelGenerator* find(const std::string& id, int version) const noexcept;
private:
    struct Entry { int version; LevelGenerator generator; };
    std::map<std::string, Entry> entries_;
};

/// Validate authored data, modes, transform bounds and manifest references
/// without I/O or executing a generator. Unknown generator versions and
/// generated override targets are checked by resolveLevel.
bool validateLevel(const LevelDocument& level, const Manifest& manifest, std::string& error);
bool encodeLevel(const LevelDocument& level, const Manifest& manifest,
                 std::string& output, std::string& error);
bool decodeLevel(const std::string& json, const Manifest& manifest,
                 LevelDocument& output, std::string& error);

/// Read/write bounded versioned level JSON using safe project-relative paths.
/// Save requires an existing parent directory and never overwrites the
/// project manifest or a manifest asset. Failure preserves the output/file.
bool loadLevel(const std::filesystem::path& projectRoot, const std::string& relativePath,
               const Manifest& manifest, LevelDocument& output, std::string& error);
bool saveLevel(const std::filesystem::path& projectRoot, const std::string& relativePath,
               const LevelDocument& level, const Manifest& manifest, std::string& error);
bool loadStartLevel(const std::filesystem::path& projectRoot, const Manifest& manifest,
                    LevelDocument& output, std::string& error);

/// Resolve deterministically in generator order (with replacements/removals),
/// followed by authored order. Output remains unchanged on failure.
bool resolveLevel(const LevelDocument& level, const Manifest& manifest,
                  const LevelGenerators& generators, std::vector<LevelPlacement>& output,
                  std::string& error);

} // namespace fuhgame::project
