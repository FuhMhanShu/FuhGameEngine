#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <tuple>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace fuhgame::entity {

/// Registry-local identity. Reusing an index never revives a stale handle.
struct Entity {
    static constexpr std::uint32_t invalidIndex = std::numeric_limits<std::uint32_t>::max();
    std::uint32_t index = invalidIndex;
    std::uint32_t generation = 0;

    friend constexpr bool operator==(Entity a, Entity b) noexcept {
        return a.index == b.index && a.generation == b.generation;
    }
    friend constexpr bool operator!=(Entity a, Entity b) noexcept { return !(a == b); }
};

/// Single-threaded, GL-free sparse-set registry. Components are stored densely
/// by type, not in scene nodes. Handles survive dense storage relocation; pointers
/// returned by get/emplace are temporary and can be invalidated by structural edits.
/// During each(), component values may change but structural edits are rejected.
/// Component constructors/destructors also may not reenter structural operations.
class Registry {
    static constexpr std::size_t missing = std::numeric_limits<std::size_t>::max();
    struct PoolBase {
        virtual ~PoolBase() = default;
        virtual void erase(Entity entity) noexcept = 0;
        virtual const std::vector<Entity>& entities() const noexcept = 0;
    };

    template<class T> struct Pool final : PoolBase {
        std::vector<std::size_t> sparse;
        std::vector<Entity> dense;
        std::vector<T> values;

        std::size_t locate(Entity entity) const noexcept {
            if (entity.index >= sparse.size()) return missing;
            const auto row = sparse[entity.index];
            return row < dense.size() && dense[row] == entity ? row : missing;
        }
        T* get(Entity entity) noexcept {
            const auto row = locate(entity);
            return row == missing ? nullptr : &values[row];
        }
        const T* get(Entity entity) const noexcept {
            const auto row = locate(entity);
            return row == missing ? nullptr : &values[row];
        }
        template<class... Args> T* emplace(Entity entity, Args&&... args) {
            if (locate(entity) != missing) return nullptr;
            if (entity.index >= sparse.size()) sparse.resize(static_cast<std::size_t>(entity.index) + 1, missing);
            // Construct before publishing the sparse row. Roll back the dense
            // identity if a component constructor/allocation fails.
            dense.push_back(entity);
            try {
                values.emplace_back(std::forward<Args>(args)...);
            } catch (...) {
                dense.pop_back();
                throw;
            }
            sparse[entity.index] = dense.size() - 1;
            return &values.back();
        }
        void erase(Entity entity) noexcept override {
            const auto row = locate(entity);
            if (row == missing) return;
            const auto last = dense.size() - 1;
            if (row != last) {
                values[row] = std::move(values[last]);
                dense[row] = dense[last];
                sparse[dense[row].index] = row;
            }
            values.pop_back();
            dense.pop_back();
            sparse[entity.index] = missing;
        }
        const std::vector<Entity>& entities() const noexcept override { return dense; }
    };

    struct Slot {
        std::uint32_t generation = 1;
        std::uint32_t nextFree = Entity::invalidIndex;
        bool alive = false;
    };
    struct IterationGuard {
        explicit IterationGuard(const Registry& registry) : registry(registry) { ++registry.iterationDepth_; }
        ~IterationGuard() { --registry.iterationDepth_; }
        const Registry& registry;
    };

public:
    Registry() = default;
    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;

    /// Return an invalid handle if the index space is exhausted or during a query.
    Entity create();
    bool destroy(Entity entity) noexcept;
    bool alive(Entity entity) const noexcept;
    std::size_t size() const noexcept { return liveCount_; }
    bool canEditStructure() const noexcept { return iterationDepth_ == 0; }

    /// Add a component exactly once. Duplicate, stale or query-time insertion
    /// returns nullptr. Types must support noexcept move assignment for swap-removal.
    /// Move construction may throw: std::map and std::set allocate there on MSVC. Resource-owning move-only
    /// components are supported.
    template<class T, class... Args> T* emplace(Entity entity, Args&&... args) {
        static_assert(std::is_same_v<T, std::decay_t<T>> && !std::is_same_v<T, bool>,
                      "Use an unqualified component type (wrap bool in a struct)");
        static_assert(std::is_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T> &&
                      std::is_nothrow_destructible_v<T>, "Components need noexcept move assignment and destruction");
        if (!canEditStructure() || !alive(entity)) return nullptr;
        const IterationGuard guard(*this);
        auto* pool = findPool<T>();
        if (!pool) {
            auto created = std::make_unique<Pool<T>>();
            pool = created.get();
            pools_.emplace(std::type_index(typeid(T)), std::move(created));
        }
        return pool->emplace(entity, std::forward<Args>(args)...);
    }
    template<class T> T* get(Entity entity) noexcept {
        auto* pool = findPool<T>();
        return pool ? pool->get(entity) : nullptr;
    }
    template<class T> const T* get(Entity entity) const noexcept {
        const auto* pool = findPool<T>();
        return pool ? pool->get(entity) : nullptr;
    }
    template<class T> bool remove(Entity entity) noexcept {
        if (!canEditStructure()) return false;
        auto* pool = findPool<T>();
        if (!pool || !pool->get(entity)) return false;
        const IterationGuard guard(*this);
        pool->erase(entity);
        return true;
    }

    /// Visit the intersection of component sets, starting at the smallest set.
    /// Ties use template argument order; swap-removal changes the dense order in
    /// a deterministic way. The callback receives (Entity, T&...). No sorting or
    /// allocation in the query loop. Use a const registry for read-only access.
    template<class... T, class Fn> std::size_t each(Fn&& fn) {
        static_assert(sizeof...(T) > 0, "A query needs at least one component");
        return visit(fn, findPool<T>()...);
    }
    template<class... T, class Fn> std::size_t each(Fn&& fn) const {
        static_assert(sizeof...(T) > 0, "A query needs at least one component");
        return visit(fn, findPool<T>()...);
    }

private:
    template<class T> Pool<T>* findPool() noexcept {
        static_assert(std::is_same_v<T, std::decay_t<T>> && !std::is_same_v<T, bool>, "Use an unqualified component type");
        auto found = pools_.find(std::type_index(typeid(T)));
        return found == pools_.end() ? nullptr : static_cast<Pool<T>*>(found->second.get());
    }
    template<class T> const Pool<T>* findPool() const noexcept {
        static_assert(std::is_same_v<T, std::decay_t<T>> && !std::is_same_v<T, bool>, "Use an unqualified component type");
        auto found = pools_.find(std::type_index(typeid(T)));
        return found == pools_.end() ? nullptr : static_cast<const Pool<T>*>(found->second.get());
    }
    // Keep the tuple expansion in a regular function template: MSVC has
    // trouble capturing a range variable and a forwarding callback inside a
    // second generic lambda nested in std::apply.
    template<class Tuple, class Fn, std::size_t... I>
    static bool invokeIfPresent(const Tuple& components, Fn& fn, Entity currentEntity, std::index_sequence<I...>) {
        if (!(std::get<I>(components) && ...)) return false;
        fn(currentEntity, *std::get<I>(components)...);
        return true;
    }
    template<class Fn, class... PoolPtr> std::size_t visit(Fn& fn, PoolPtr... pool) const {
        if ((!pool || ...)) return 0;
        const PoolBase* smallest = nullptr;
        auto consider = [&](const PoolBase* candidate) {
            if (!smallest || candidate->entities().size() < smallest->entities().size()) smallest = candidate;
        };
        (consider(pool), ...);
        const IterationGuard guard(*this);
        std::size_t count = 0;
        for (Entity currentEntity : smallest->entities()) {
            // Resolve each dense row once. A missing component excludes the entity.
            auto components = std::make_tuple(pool->get(currentEntity)...);
            if (invokeIfPresent(components, fn, currentEntity, std::index_sequence_for<PoolPtr...>{})) ++count;
        }
        return count;
    }

    std::vector<Slot> slots_;
    std::unordered_map<std::type_index, std::unique_ptr<PoolBase>> pools_;
    std::uint32_t firstFree_ = Entity::invalidIndex;
    std::size_t liveCount_ = 0;
    mutable std::size_t iterationDepth_ = 0;
};

} // namespace fuhgame::entity
