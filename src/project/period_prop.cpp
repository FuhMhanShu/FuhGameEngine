#include <fuhgame/project/period_prop.hpp>
#include <fuhgl/render/simplify.hpp>
#include <fuhglgraphics/procedural/medieval_props.hpp>
#include <fuhglgraphics/procedural/period_props.hpp>
#include <fuhglgraphics/scene/node.hpp>
#include "document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <tuple>

namespace fuhgame::project {
namespace {
namespace pg = fuhglgraphics::procedural;
namespace math = fuhgl::math;
using namespace detail;
using fuhglgraphics::io::Json;

constexpr const char* componentType = "prop.period";

/// Generator kind index of `kind` in `era`, or -1.
int kindIndex(const std::string& era, const std::string& kind) {
    if (era == "medieval") { pg::MedievalPropKind k; return pg::medievalPropKindFromName(kind.c_str(), k) ? int(k) : -1; }
    if (era == "antique") { pg::AntiquePropKind k; return pg::antiquePropKindFromName(kind.c_str(), k) ? int(k) : -1; }
    if (era == "modern") { pg::ModernPropKind k; return pg::modernPropKindFromName(kind.c_str(), k) ? int(k) : -1; }
    return -1;
}

math::Vec3 transformPoint(const math::Mat4& m, const math::Vec3& p) {
    const auto v = m * math::Vec4{p.x, p.y, p.z, 1.f};
    return {v.x, v.y, v.z};
}

math::Mat4 worldOf(const fuhglgraphics::scene::Node& node) {
    math::Mat4 world = node.localMatrix();
    for (auto* parent = node.parent(); parent; parent = parent->parent()) world = parent->localMatrix() * world;
    return world;
}

bool decodeFields(const Json& fields, PeriodProp& prop, std::string& error) {
    prop.era = fields.at("era").str;
    prop.kind = fields.at("kind").str;
    prop.seed = std::uint32_t(fields.at("seed").number);
    prop.variation = fields.at("variation").number;
    prop.wear = fields.at("wear").number;
    return validatePeriodProp(prop, error);
}
} // namespace

std::vector<std::string> periodPropKinds(const std::string& era) {
    std::vector<std::string> kinds;
    if (era == "medieval")
        for (int i = 0; i < pg::kMedievalPropKindCount; ++i) kinds.emplace_back(pg::medievalPropKindName(pg::MedievalPropKind(i)));
    else if (era == "antique")
        for (int i = 0; i < pg::kAntiquePropKindCount; ++i) kinds.emplace_back(pg::antiquePropKindName(pg::AntiquePropKind(i)));
    else if (era == "modern")
        for (int i = 0; i < pg::kModernPropKindCount; ++i) kinds.emplace_back(pg::modernPropKindName(pg::ModernPropKind(i)));
    return kinds;
}

std::string periodPropFamily(const std::string& era, const std::string& kind) {
    const int index = kindIndex(era, kind);
    if (index < 0) return {};
    pg::PropFamily family = era == "medieval" ? pg::medievalPropFamilyOf(pg::MedievalPropKind(index))
        : era == "antique" ? pg::antiquePropFamilyOf(pg::AntiquePropKind(index))
        : pg::modernPropFamilyOf(pg::ModernPropKind(index));
    const char* name = pg::propFamilyName(family);
    return name ? name : "";
}

bool validatePeriodProp(const PeriodProp& prop, std::string& error) {
    error.clear();
    if (prop.era != "medieval" && prop.era != "antique" && prop.era != "modern")
        return fail(error, "prop.period: era must be medieval, antique or modern");
    if (kindIndex(prop.era, prop.kind) < 0)
        return fail(error, "prop.period: unknown " + prop.era + " kind " + prop.kind);
    if (!(prop.variation >= 0.0 && prop.variation <= 1.0) || !(prop.wear >= 0.0 && prop.wear <= 1.0))
        return fail(error, "prop.period: variation and wear must be 0..1");
    return true;
}

bool generatePeriodProp(const PeriodProp& prop, pg::PropAsset& output, std::string& error) {
    if (!validatePeriodProp(prop, error)) return false;
    const int index = kindIndex(prop.era, prop.kind);
    bool ok = false;
    std::string detail;
    if (prop.era == "medieval") {
        pg::MedievalPropParams params; pg::MedievalPropData data;
        params.kind = pg::MedievalPropKind(index); params.seed = prop.seed;
        params.variation = float(prop.variation); params.wear = float(prop.wear); params.lodCount = 1;
        ok = pg::generateMedievalProp(params, data, &detail);
        if (ok) output = std::move(data);
    } else if (prop.era == "antique") {
        pg::AntiquePropParams params; pg::AntiquePropData data;
        params.kind = pg::AntiquePropKind(index); params.seed = prop.seed;
        params.variation = float(prop.variation); params.wear = float(prop.wear); params.lodCount = 1;
        ok = pg::generateAntiqueProp(params, data, &detail);
        if (ok) output = std::move(data);
    } else {
        pg::ModernPropParams params; pg::ModernPropData data;
        params.kind = pg::ModernPropKind(index); params.seed = prop.seed;
        params.variation = float(prop.variation); params.wear = float(prop.wear); params.lodCount = 1;
        ok = pg::generateModernProp(params, data, &detail);
        if (ok) output = std::move(data);
    }
    if (!ok) return fail(error, "prop.period: " + (detail.empty() ? std::string("generation failed") : detail));
    return true;
}

bool bakePeriodPropMesh(const pg::PropAsset& asset, int detailPercent, fuhgl::render::MeshData& output,
                        std::string& error, std::size_t* fullTriangles) {
    if (detailPercent < LevelPlacement::minMeshDetail || detailPercent > 100)
        return fail(error, "prop.period: mesh detail must be 5..100 percent");
    fuhgl::render::MeshData mesh;
    if (!pg::bakeProp(asset, 0, mesh)) return fail(error, "prop.period: cannot bake the mesh");
    const auto full = fuhgl::render::triangleCount(mesh);
    if (fullTriangles) *fullTriangles = full;
    if (detailPercent < 100) {
        fuhgl::render::SimplifyOptions options;
        options.targetTriangles = std::max<std::size_t>(1, full * std::size_t(detailPercent) / 100);
        options.preserveDetail = 1.f;
        mesh = fuhgl::render::simplifyMesh(mesh, options);
    }
    output = std::move(mesh);
    error.clear();
    return true;
}

bool registerPeriodProp(ComponentSchemas& schemas, std::string& error) {
    return schemas.add({componentType, 1, {
        {"era", FieldKind::String, stringValue("medieval"), std::nullopt, std::nullopt},
        {"kind", FieldKind::String, std::nullopt, std::nullopt, std::nullopt},
        {"seed", FieldKind::Integer, numberValue(1), 0.0, 4294967295.0},
        {"variation", FieldKind::Number, numberValue(0.5), 0.0, 1.0},
        {"wear", FieldKind::Number, numberValue(0.25), 0.0, 1.0}
    }}, [](entity::Registry& registry, entity::Entity entity, const Json& fields, std::string& error) {
        PeriodProp prop;
        if (!decodeFields(fields, prop, error)) return false;
        if (!registry.emplace<PeriodProp>(entity, std::move(prop))) return fail(error, "prop.period: cannot add component");
        return true;
    }, error);
}

bool bakeLevelPeriodProps(const entity::Registry& registry, const LevelInstance& level,
                          std::vector<PlacedPeriodProp>& output, std::string& error) {
    std::vector<PlacedPeriodProp> baked;
    // Copies of a reduced prop share the reduction, the only costly step.
    std::map<std::tuple<std::string, std::string, std::uint32_t, double, double, int>, std::size_t> reduced;
    for (const auto& placement : level.placements)
        for (const auto& member : placement.second.entities) {
            const auto* prop = registry.get<PeriodProp>(member.second);
            if (!prop) continue;
            const auto* binding = registry.get<entity::SceneBinding>(member.second);
            const auto* node = binding ? binding->node() : nullptr;
            if (!node) return fail(error, "prop.period: entity " + member.first + " has no scene node");
            pg::PropAsset asset;
            PlacedPeriodProp item;
            if (!generatePeriodProp(*prop, asset, error)) return false;
            item.spec = *prop;
            item.detailPercent = placement.second.meshDetail;
            const auto key = std::make_tuple(prop->era, prop->kind, prop->seed, prop->variation, prop->wear, item.detailPercent);
            const auto known = item.detailPercent < 100 ? reduced.find(key) : reduced.end();
            if (known != reduced.end()) {
                item.mesh = baked[known->second].mesh;
                item.fullTriangles = baked[known->second].fullTriangles;
            } else {
                if (!bakePeriodPropMesh(asset, item.detailPercent, item.mesh, error, &item.fullTriangles)) return false;
                if (item.detailPercent < 100) reduced.emplace(key, baked.size());
            }
            item.placement = placement.first;
            item.model = worldOf(*node);
            // World AABB of the eight transformed corners of the rest-pose bounds.
            const auto& b = asset.bounds;
            const float inf = std::numeric_limits<float>::infinity();
            item.bounds.minimum = {inf, inf, inf}; item.bounds.maximum = {-inf, -inf, -inf};
            for (int corner = 0; corner < 8; ++corner) {
                const math::Vec3 local{corner & 1 ? b.maximum.x : b.minimum.x, corner & 2 ? b.maximum.y : b.minimum.y,
                                       corner & 4 ? b.maximum.z : b.minimum.z};
                const auto p = transformPoint(item.model, local);
                item.bounds.minimum = {std::min(item.bounds.minimum.x, p.x), std::min(item.bounds.minimum.y, p.y),
                                       std::min(item.bounds.minimum.z, p.z)};
                item.bounds.maximum = {std::max(item.bounds.maximum.x, p.x), std::max(item.bounds.maximum.y, p.y),
                                       std::max(item.bounds.maximum.z, p.z)};
            }
            for (auto light : asset.lights) {
                light.position = transformPoint(item.model, light.position);
                item.lights.push_back(light);
            }
            baked.push_back(std::move(item));
        }
    output = std::move(baked);
    error.clear();
    return true;
}

} // namespace fuhgame::project
