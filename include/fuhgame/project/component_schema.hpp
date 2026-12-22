#pragma once

#include <fuhgame/entity/registry.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace fuhgame::project {

/// Inspector-visible field kinds. Asset IDs are logical project references,
/// not filenames; vectors are fixed arrays of three finite numbers.
enum class FieldKind { Boolean, Integer, Number, String, Vec3, AssetId };

struct FieldSchema {
    std::string id;
    FieldKind kind = FieldKind::String;
    std::optional<fuhglgraphics::io::Json> defaultValue;
    std::optional<double> minimum;
    std::optional<double> maximum;
};

/// One versioned native component schema. Missing fields with defaults are
/// filled by normalize(); fields without defaults are required.
struct ComponentSchema {
    std::string id;
    int version = 1;
    std::vector<FieldSchema> fields;
};

/// Trusted native adapter. The caller registers code explicitly; documents
/// never load code. The adapter may only attach its component to this entity,
/// must not change existing entities or structural state outside this entity,
/// and must return false with a diagnostic on failure.
using ComponentFactory = std::function<bool(entity::Registry&, entity::Entity,
    const fuhglgraphics::io::Json&, std::string&)>;

class ComponentSchemas {
public:
    /// Validate and register exactly one schema per stable component ID.
    /// No replacement: saved versions cannot silently change meaning.
    bool add(ComponentSchema schema, ComponentFactory factory, std::string& error, bool nativeModule = false);
    const ComponentSchema* find(const std::string& id) const noexcept;
    /// True only for a component registered by an explicitly linked native module.
    bool isNativeModule(const std::string& id) const noexcept;
    const ComponentFactory* factory(const std::string& id) const noexcept;

    /// Validate component version/fields, fill defaults and check all AssetId
    /// references against the supplied project IDs. Output is transactional.
    bool normalize(const std::string& id, int version,
                   const fuhglgraphics::io::Json& fields,
                   const std::set<std::string>& assetIds,
                   fuhglgraphics::io::Json& output, std::string& error) const;

private:
    struct Entry {
        ComponentSchema schema;
        ComponentFactory factory;
        bool nativeModule;
    };
    std::map<std::string, Entry> entries_;
};

} // namespace fuhgame::project
