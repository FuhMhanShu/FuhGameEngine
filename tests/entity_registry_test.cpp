#include <fuhgame/entity/registry.hpp>

#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>

using namespace fuhgame::entity;

namespace {
struct Health { int value; };
struct Velocity { int value; };
struct Score { int value; };
struct RejectConstruction {
    explicit RejectConstruction(bool reject) { if (reject) throw std::runtime_error("test"); }
};

int checks = 0;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " #condition "\n"; ++checks; } } while (false)

void handlesAndPools() {
    Registry registry;
    const auto first = registry.create(), second = registry.create(), third = registry.create();
    CHECK(registry.size() == 3 && registry.alive(first));
    CHECK(registry.emplace<Health>(first, Health{10}));
    CHECK(registry.emplace<Health>(second, Health{20}));
    CHECK(registry.emplace<Health>(third, Health{30}));
    CHECK(!registry.emplace<Health>(first, Health{99}));
    CHECK(registry.emplace<Velocity>(third, Velocity{3}));
    CHECK(registry.emplace<std::unique_ptr<int>>(second, std::make_unique<int>(42)));
    CHECK(registry.destroy(second)); // swap the last Health to the middle row
    CHECK(!registry.alive(second) && !registry.get<Health>(second));
    CHECK(!registry.get<std::unique_ptr<int>>(second));
    CHECK(registry.get<Health>(third)->value == 30);
    const auto recycled = registry.create();
    CHECK(recycled.index == second.index && recycled.generation != second.generation);
    CHECK(!registry.get<Health>(recycled));
    CHECK(!registry.destroy(second) && !registry.emplace<Health>(second, Health{8}));
    CHECK(!registry.remove<Health>(second));
    CHECK(registry.emplace<Health>(recycled, Health{7}));
    std::vector<Entity> visited;
    CHECK((registry.each<Health, Velocity>([&](Entity entity, Health& health, Velocity& velocity) {
        visited.push_back(entity);
        health.value += velocity.value;
        CHECK(!registry.destroy(entity));
        CHECK(!registry.remove<Velocity>(entity));
        CHECK(!registry.emplace<Score>(entity, Score{1}));
        CHECK(!registry.alive(registry.create()));
    }) == 1));
    CHECK(visited.size() == 1 && visited.front() == third);
    CHECK(registry.get<Health>(third)->value == 33);
    const Registry& readonly = registry;
    CHECK((readonly.each<Velocity, Score>([](Entity, const Velocity&, const Score&) {}) == 0));
    CHECK(registry.remove<Velocity>(third) && !registry.remove<Velocity>(third));
    CHECK(registry.remove<Health>(first));
    CHECK(registry.get<Health>(recycled)->value == 7);
    try { registry.emplace<RejectConstruction>(first, true); CHECK(false); }
    catch (const std::runtime_error&) { CHECK(!registry.get<RejectConstruction>(first)); }
    CHECK(registry.emplace<RejectConstruction>(first, false));
    try { registry.each<Health>([](Entity, Health&) { throw std::runtime_error("test"); }); CHECK(false); }
    catch (const std::runtime_error&) { CHECK(registry.canEditStructure()); }
    CHECK(registry.destroy(first));
}

void denseQuery() {
    Registry registry;
    constexpr int count = 100000;
    for (int i = 0; i < count; ++i) {
        const auto entity = registry.create();
        registry.emplace<Health>(entity, Health{i});
        registry.emplace<Velocity>(entity, Velocity{2});
        registry.emplace<Score>(entity, Score{3});
    }
    const Registry& readonly = registry;
    std::int64_t sum = 0;
    const auto start = std::chrono::steady_clock::now();
    const auto visited = readonly.each<Health, Velocity, Score>([&](Entity, const Health& health, const Velocity& velocity, const Score& score) {
        sum += health.value + velocity.value + score.value;
    });
    const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    CHECK(visited == count);
    CHECK(sum == static_cast<std::int64_t>(count) * (count - 1) / 2 + 5LL * count);
    // Record, but do not assert wall time on shared/virtualized CI runners.
    std::cout << "100000 entities, three-component query: " << ms << " ms\n";
}
}

int main() {
    handlesAndPools();
    denseQuery();
    return checks ? 1 : 0;
}
