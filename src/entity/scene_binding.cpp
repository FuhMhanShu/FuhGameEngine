#include <fuhgame/entity/scene_binding.hpp>
#include <fuhglgraphics/scene/node.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::entity {
namespace scene = fuhglgraphics::scene;

class SceneBindings::Marker final : public scene::Component {
public:
    explicit Marker(std::shared_ptr<Token> token) : token(std::move(token)) {}
    ~Marker() override { token->node = nullptr; }
    std::shared_ptr<Token> token;
};

bool SceneBinding::Token::attached() const noexcept {
    if (!node || !node->parent()) return false;
    const auto* ancestor = node;
    while (ancestor->parent()) ancestor = ancestor->parent();
    return ancestor == root;
}

scene::Node* SceneBinding::node() const noexcept {
    const auto token = token_.lock();
    return token && token->attached() ? token->node : nullptr;
}

bool SceneBindings::bind(Entity entity, scene::Node& node) {
    if (!registry_.canEditStructure() || !registry_.alive(entity) || !node.parent() ||
        registry_.get<SceneBinding>(entity) || node.find<Marker>()) return false;
    auto token = std::make_shared<Token>();
    token->node = &node;
    const auto* root = &node;
    while (root->parent()) root = root->parent();
    token->root = root;
    entries_.push_back({entity, token});
    try {
        auto* binding = registry_.emplace<SceneBinding>(entity);
        if (!binding) { entries_.pop_back(); return false; }
        binding->token_ = token;
        node.attach<Marker>(token);
    } catch (...) {
        registry_.remove<SceneBinding>(entity);
        entries_.pop_back();
        throw;
    }
    return true;
}

bool SceneBindings::matches(const Entry& entry) const {
    const auto* binding = registry_.get<SceneBinding>(entry.entity);
    // Compare control-block ownership, not weak.lock() values: expired tokens
    // must not compare equal to a different expired token or a default handle.
    return binding && !binding->token_.owner_before(entry.token) && !entry.token.owner_before(binding->token_);
}

void SceneBindings::detachMarker(const std::shared_ptr<Token>& token) {
    if (!token || !token->node) return;
    auto* node = token->node;
    auto* marker = node->find<Marker>();
    if (marker && marker->token == token) node->detach(marker);
}

bool SceneBindings::unbind(Entity entity) {
    if (!registry_.canEditStructure()) return false;
    const auto entry = std::find_if(entries_.begin(), entries_.end(), [&](const Entry& candidate) {
        return candidate.entity == entity && matches(candidate);
    });
    if (entry == entries_.end()) return false;
    detachMarker(entry->token.lock());
    registry_.remove<SceneBinding>(entity);
    entries_.erase(entry);
    return true;
}

bool SceneBindings::synchronize() {
    if (!registry_.canEditStructure()) return false;
    // First remove nodes for dead entities. This can invalidate other tokens
    // in the subtree, including ones encountered earlier in the next pass.
    for (const Entry& entry : entries_) {
        const auto token = entry.token.lock();
        if (!token || !token->node) continue;
        auto* node = token->node;
        if (!registry_.alive(entry.entity)) {
            if (token->attached()) node->parent()->removeChild(node);
            else detachMarker(token); // detached ownership belongs to the caller
        } else if (!matches(entry)) {
            detachMarker(token); // explicit component removal means unbind
        }
    }
    for (const Entry& entry : entries_) {
        if (!matches(entry)) continue;
        const auto token = entry.token.lock();
        if (!token || !token->attached()) {
            detachMarker(token);
            registry_.destroy(entry.entity);
        }
    }
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(), [&](const Entry& entry) {
        return !matches(entry);
    }), entries_.end());
    return true;
}

SceneBindings::~SceneBindings() {
    // Tearing down the adapter itself only unbinds; it never unexpectedly
    // destroys the registry's gameplay objects or the scene's hierarchy.
    for (const Entry& entry : entries_) {
        detachMarker(entry.token.lock());
        if (matches(entry)) registry_.remove<SceneBinding>(entry.entity);
    }
}

bool SceneBindings::applyPose(Entity entity, const LocalPose& previous, const LocalPose& current, float fraction) {
    auto* binding = registry_.get<SceneBinding>(entity);
    auto* node = binding ? binding->node() : nullptr;
    if (!node || !std::isfinite(fraction)) return false;
    const float alpha = std::clamp(fraction, 0.f, 1.f);
    node->translation = fuhgl::math::lerp(previous.translation, current.translation, alpha);
    node->rotation = fuhgl::math::slerp(previous.rotation, current.rotation, alpha);
    node->scale = fuhgl::math::lerp(previous.scale, current.scale, alpha);
    node->touch();
    return true;
}

} // namespace fuhgame::entity
