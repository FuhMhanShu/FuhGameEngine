#include <fuhgame/runtime/npc_spawn_identity.hpp>
#include <iostream>

int main() {
    using namespace fuhgame::runtime;
    NpcSpawnEpochs epochs;
    NpcSpawnIdentity first, second;
#define CHECK(expression) do { if (!(expression)) { std::cerr << "FAIL " << __LINE__ << ": " << #expression << '\n'; return 1; } } while (false)
    CHECK(!first.canIssue() && first.issue() == 0);
    CHECK(first.begin(epochs) && first.issue() == 1 && first.id(1) == "1-1");
    CHECK(first.issue() == 2 && first.serial("1-1") == 1 && first.serial("1-2") == 2);
    CHECK(first.id(3).empty() && !first.serial("1-3"));
    for (const auto* invalid : {"", "1", "01-1", "1-01", "1-0", "1--1", "1-1x", "1-18446744073709551616", "2-1"})
        CHECK(!first.serial(invalid));
    CHECK(second.begin(epochs) && second.issue() == 1 && second.id(1) == "2-1");
    CHECK(!second.serial("1-1") && !first.serial("2-1"));
    first.clear();
    CHECK(!first.serial("1-1") && !first.canIssue());
    CHECK(first.begin(epochs) && first.issue() == 1 && first.id(1) == "3-1");
    CHECK(!first.serial("1-1") && !first.serial("2-1"));
    std::cout << "NPC spawn identity epochs and serials OK\n";
    return 0;
}
