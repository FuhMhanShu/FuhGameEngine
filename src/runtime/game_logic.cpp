#include <fuhgame/runtime/game_logic.hpp>
#include "../project/document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <iterator>
#include <sstream>

namespace fuhgame::runtime {
using namespace project::detail;
using project::gameScopedName;
using project::isGameScoped;

namespace {
constexpr std::size_t noticeLimit = 64;

std::string shortNumber(double value) {
    std::ostringstream out;
    if (std::abs(value - std::round(value)) < 1e-9) out << static_cast<long long>(std::llround(value));
    else out << std::round(value * 100.0) / 100.0;
    return out.str();
}
Json boolValue(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
bool compare(double v, const std::string& op, double value) {
    if (op == "==") return v == value;
    if (op == "!=") return v != value;
    if (op == "<") return v < value;
    if (op == "<=") return v <= value;
    if (op == ">") return v > value;
    if (op == ">=") return v >= value;
    return false;
}
Json timersJson(const std::map<std::string, LogicTimerState>& timers) {
    auto out = objectValue();
    for (const auto& entry : timers) {
        auto t = objectValue();
        t.obj["running"] = boolValue(entry.second.running);
        t.obj["remaining"] = numberValue(entry.second.remaining);
        out.obj[entry.first] = std::move(t);
    }
    return out;
}
template <class Known>
bool readTimers(const Json& value, Known known, std::map<std::string, LogicTimerState>& out, std::string& error) {
    if (!value.isObject()) return fail(error, "Logic snapshot: timers must be an object");
    for (const auto& entry : value.obj) {
        const auto& t = entry.second;
        if (!known(entry.first) || !exactFields(t, {"running", "remaining"}) || !t.at("running").isBool() ||
            !t.at("remaining").isNumber() || !std::isfinite(t.at("remaining").number))
            return fail(error, "Logic snapshot: unknown or bad timer " + entry.first);
        out[entry.first] = {t.at("running").boolean, t.at("remaining").number};
    }
    return true;
}
template <class Known>
bool readNumbers(const Json& value, Known known, std::map<std::string, double>& out, const char* what, std::string& error) {
    if (!value.isObject()) return fail(error, std::string("Logic snapshot: ") + what + " must be an object");
    for (const auto& entry : value.obj) {
        if (!known(entry.first) || !entry.second.isNumber() || !std::isfinite(entry.second.number))
            return fail(error, std::string("Logic snapshot: unknown or bad ") + what + " " + entry.first);
        out[entry.first] = entry.second.number;
    }
    return true;
}
template <class Known>
bool readRuns(const Json& value, Known known, std::map<std::string, unsigned>& out, std::string& error) {
    if (!value.isObject()) return fail(error, "Logic snapshot: ruleRuns must be an object");
    for (const auto& entry : value.obj) {
        if (!known(entry.first) || !entry.second.isNumber() || entry.second.number < 0 || entry.second.number > 4e9)
            return fail(error, "Logic snapshot: unknown or bad rule " + entry.first);
        out[entry.first] = static_cast<unsigned>(entry.second.number);
    }
    return true;
}
bool readOutcome(const Json& value, GameOutcome& outcome, std::string& error) {
    if (!value.isString()) return fail(error, "Logic snapshot: bad outcome");
    const auto& text = value.str;
    if (text == "won") outcome = GameOutcome::Won;
    else if (text == "lost") outcome = GameOutcome::Lost;
    else if (text == "playing") outcome = GameOutcome::Playing;
    else return fail(error, "Logic snapshot: bad outcome");
    return true;
}
} // namespace

const char* gameOutcomeName(GameOutcome outcome) noexcept {
    return outcome == GameOutcome::Won ? "won" : outcome == GameOutcome::Lost ? "lost" : "playing";
}

// --- GameState ----------------------------------------------------------------

void GameState::reset(const project::GameDefinition& game) {
    *this = GameState{};
    for (const auto& v : game.logic.variables) {
        double value = v.initial;
        if (v.minimum) value = std::max(value, *v.minimum);
        if (v.maximum) value = std::min(value, *v.maximum);
        values[v.id] = value;
    }
    for (const auto& t : game.logic.timers) timers[t.id] = {t.autostart, t.autostart ? t.seconds : 0.0};
    for (const auto& item : game.items) items[item.id] = item.initial;
    ready = true;
}

void GameState::refresh(const project::GameDefinition& game) {
    GameState next;
    next.reset(game);
    next.elapsed = elapsed;
    next.started = started;
    next.levels = std::move(levels);
    next.modules = std::move(modules);
    *this = std::move(next);
}

Json GameState::snapshot() const {
    auto out = objectValue(), v = objectValue(), i = objectValue(), r = objectValue(), l = objectValue();
    for (const auto& entry : values) v.obj[entry.first] = numberValue(entry.second);
    for (const auto& entry : items) i.obj[entry.first] = numberValue(entry.second);
    for (const auto& entry : runs) r.obj[entry.first] = numberValue(entry.second);
    for (const auto& entry : lastRun) l.obj[entry.first] = numberValue(entry.second);
    out.obj["values"] = std::move(v);
    out.obj["timers"] = timersJson(timers);
    out.obj["items"] = std::move(i);
    out.obj["ruleRuns"] = std::move(r);
    out.obj["lastRun"] = std::move(l);
    out.obj["elapsed"] = numberValue(elapsed);
    out.obj["started"] = boolValue(started);
    out.obj["outcome"] = stringValue(gameOutcomeName(outcome));
    out.obj["outcomeText"] = stringValue(outcomeText);
    if (!levels.empty()) {
        auto kept = objectValue();
        for (const auto& entry : levels) kept.obj[entry.first] = entry.second;
        out.obj["levels"] = std::move(kept);
    }
    if (!modules.empty()) {
        auto kept = objectValue();
        for (const auto& entry : modules) kept.obj[entry.first] = entry.second;
        out.obj["modules"] = std::move(kept);
    }
    return out;
}

namespace {
template <class Known>
std::size_t dropUnknown(Json& snapshot, const char* part, Known known) {
    if (!snapshot.isObject() || !snapshot.contains(part) || !snapshot.at(part).isObject()) return 0;
    auto& entries = snapshot.obj[part].obj;
    std::size_t gone = 0;
    for (auto entry = entries.begin(); entry != entries.end();)
        if (known(entry->first)) ++entry;
        else entry = entries.erase(entry), ++gone;
    return gone;
}
std::size_t dropUnknownRules(Json& snapshot, const project::LevelLogic& logic) {
    const auto rule = [&](const std::string& id) { return logic.rule(id) != nullptr; };
    return dropUnknown(snapshot, "values", [&](const std::string& id) { return logic.variable(id) != nullptr; }) +
           dropUnknown(snapshot, "timers", [&](const std::string& id) { return logic.timer(id) != nullptr; }) +
           dropUnknown(snapshot, "ruleRuns", rule) + dropUnknown(snapshot, "lastRun", rule);
}
}

std::size_t GameState::fit(Json& snapshot, const project::GameDefinition& game) {
    return dropUnknownRules(snapshot, game.logic) +
           dropUnknown(snapshot, "items", [&](const std::string& id) { return game.item(id) != nullptr; });
}

std::size_t GameLogic::fit(Json& snapshot) const { return dropUnknownRules(snapshot, logic_); }

bool GameState::restore(const Json& s, const project::GameDefinition& game, std::string& error) {
    Json base = s; // "levels" (keepLevels) is optional
    if (base.isObject()) base.obj.erase("levels"), base.obj.erase("modules"); // so are the states of native modules
    if (!exactFields(base, {"values", "timers", "items", "ruleRuns", "lastRun", "elapsed", "started", "outcome", "outcomeText"}) ||
        !s.at("elapsed").isNumber() || !s.at("started").isBool() || !s.at("outcomeText").isString())
        return fail(error, "Invalid game state snapshot");
    GameState next;
    next.reset(game);
    std::map<std::string, double> values, items, lastRun;
    if (!readNumbers(s.at("values"), [&](const std::string& id) { return game.logic.variable(id) != nullptr; }, values,
                     "game variable", error) ||
        !readTimers(s.at("timers"), [&](const std::string& id) { return game.logic.timer(id) != nullptr; }, next.timers, error) ||
        !readNumbers(s.at("items"), [&](const std::string& id) { return game.item(id) != nullptr; }, items, "item", error) ||
        !readRuns(s.at("ruleRuns"), [&](const std::string& id) { return game.logic.rule(id) != nullptr; }, next.runs, error) ||
        !readNumbers(s.at("lastRun"), [&](const std::string& id) { return game.logic.rule(id) != nullptr; }, lastRun,
                     "rule", error) ||
        !readOutcome(s.at("outcome"), next.outcome, error))
        return false;
    for (const auto& entry : values) {
        const auto* spec = game.logic.variable(entry.first);
        double value = entry.second;
        if (spec->minimum) value = std::max(value, *spec->minimum);
        if (spec->maximum) value = std::min(value, *spec->maximum);
        next.values[entry.first] = value;
    }
    for (const auto& entry : items)
        next.items[entry.first] = std::clamp(std::floor(entry.second), 0.0, game.item(entry.first)->maximum);
    next.lastRun = std::move(lastRun);
    next.elapsed = std::max(0.0, s.at("elapsed").number);
    next.started = s.at("started").boolean;
    next.outcomeText = s.at("outcomeText").str;
    if (s.contains("levels")) { // checked when the level is entered (GameLogic::restore)
        const auto& kept = s.at("levels");
        if (!kept.isObject() || kept.obj.size() > 256) return fail(error, "Invalid game state snapshot: levels");
        for (const auto& entry : kept.obj) {
            if (!validId(entry.first) || !entry.second.isObject()) return fail(error, "Invalid game state snapshot: levels");
            next.levels[entry.first] = entry.second;
        }
    }
    if (s.contains("modules")) { // checked by the module that reads it
        const auto& kept = s.at("modules");
        if (!kept.isObject() || kept.obj.size() > 64) return fail(error, "Invalid game state snapshot: modules");
        for (const auto& entry : kept.obj) {
            if (!validId(entry.first) || !entry.second.isObject()) return fail(error, "Invalid game state snapshot: modules");
            next.modules[entry.first] = entry.second;
        }
    }
    *this = std::move(next);
    return true;
}

// --- GameLogic ------------------------------------------------------------------

void GameLogic::build(const project::LevelLogic& logic, const project::GameDefinition* game, GameState* state) {
    *this = GameLogic{};
    logic_ = logic;
    if (game) game_ = *game;
    external_ = state;
    if (!external_ || !external_->ready) this->state().reset(game_);
    for (const auto& variable : logic_.variables) values_[variable.id] = clamp(variable.id, variable.initial);
    for (const auto& timer : logic_.timers) timers_[timer.id] = {timer.autostart, timer.autostart ? timer.seconds : 0.0};
}

double* GameLogic::slot(const std::string& variable) {
    if (isGameScoped(variable)) {
        auto found = state().values.find(gameScopedName(variable));
        return found == state().values.end() ? nullptr : &found->second;
    }
    auto found = values_.find(variable);
    return found == values_.end() ? nullptr : &found->second;
}
const double* GameLogic::slot(const std::string& variable) const {
    return const_cast<GameLogic*>(this)->slot(variable);
}
GameLogic::Timer* GameLogic::timerSlot(const std::string& timer) {
    if (isGameScoped(timer)) {
        auto found = state().timers.find(gameScopedName(timer));
        return found == state().timers.end() ? nullptr : &found->second;
    }
    auto found = timers_.find(timer);
    return found == timers_.end() ? nullptr : &found->second;
}
const GameLogic::Timer* GameLogic::timerSlot(const std::string& timer) const {
    return const_cast<GameLogic*>(this)->timerSlot(timer);
}
const project::LogicTimer* GameLogic::timerSpec(const std::string& timer) const {
    return isGameScoped(timer) ? game_.logic.timer(gameScopedName(timer)) : logic_.timer(timer);
}

double GameLogic::clamp(const std::string& variable, double value) const {
    const auto* spec = isGameScoped(variable) ? game_.logic.variable(gameScopedName(variable)) : logic_.variable(variable);
    if (spec) {
        if (spec->minimum) value = std::max(value, *spec->minimum);
        if (spec->maximum) value = std::min(value, *spec->maximum);
    }
    return value;
}

void GameLogic::assign(const std::string& variable, double value, std::vector<Event>& queue) {
    auto* current = slot(variable);
    if (!current || !std::isfinite(value)) return;
    value = clamp(variable, value);
    if (value == *current) return;
    *current = value;
    queue.push_back({"variable", variable});
}

void GameLogic::changeItem(const std::string& item, double delta, std::vector<Event>& queue) {
    const auto* spec = game_.item(item);
    if (!spec) return;
    auto& count = state().items[item];
    const double next = std::clamp(std::floor(count + delta), 0.0, spec->maximum);
    if (next == count) return;
    count = next;
    queue.push_back({"item", item});
}

bool GameLogic::holds(const project::LogicCondition& c) const {
    if (!c.item.empty()) return compare(itemCount(c.item), c.compare, c.value);
    const auto* v = slot(c.variable);
    return v && compare(*v, c.compare, c.value);
}

void GameLogic::finish(GameOutcome outcome, const std::string& text, const std::string& rule, std::uint64_t tick) {
    auto& s = state();
    s.outcome = outcome;
    s.outcomeText = !text.empty() ? text : outcome == GameOutcome::Won ? "Gewonnen!" : "Verloren!";
    notices_.push_back({tick, elapsed_, s.outcomeText, rule});
}

bool GameLogic::runRule(const project::LogicRule& rule, bool gameRule, std::uint64_t tick, LogicRequests& requests,
                        std::vector<Event>& queue, unsigned& runs, const std::string& eventSource) {
    auto& s = state();
    auto& count = gameRule ? s.runs[rule.id] : runs_[rule.id];
    if (rule.once && count > 0) return true;
    const double now = gameRule ? s.elapsed : elapsed_;
    auto& lastRuns = gameRule ? s.lastRun : lastRun_;
    if (rule.cooldown > 0) {
        const auto last = lastRuns.find(rule.id);
        if (last != lastRuns.end() && now - last->second < rule.cooldown - 1e-9) return true;
    }
    if (!std::all_of(rule.conditions.begin(), rule.conditions.end(), [&](const auto& c) { return holds(c); })) return true;
    if (runs >= cascadeLimit) { overflowed_ = true; return false; }
    ++runs;
    ++count;
    lastRuns[rule.id] = now;
    for (const auto& action : rule.actions) {
        if (s.outcome != GameOutcome::Playing) break;
        const auto& k = action.kind;
        if (k == "set") assign(action.target, action.value, queue);
        else if (k == "add") {
            if (const auto* current = slot(action.target)) assign(action.target, *current + action.value, queue);
        } else if (k == "message") {
            notices_.push_back({tick, elapsed_, action.text, rule.id});
        } else if (k == "timer_start") {
            if (const auto* spec = timerSpec(action.target))
                if (auto* timer = timerSlot(action.target)) *timer = {true, spec->seconds};
        } else if (k == "timer_stop") {
            if (auto* timer = timerSlot(action.target)) timer->running = false;
        } else if (k == "win" || k == "lose") {
            finish(k == "win" ? GameOutcome::Won : GameOutcome::Lost, action.text, rule.id, tick);
        } else if (k == "hide") {
            requests.hiddenChanged = hidden_.insert(action.target).second || requests.hiddenChanged;
        } else if (k == "show") {
            requests.hiddenChanged = hidden_.erase(action.target) > 0 || requests.hiddenChanged;
        } else if (k == "teleport") {
            requests.teleport = action.target;
        } else if (k == "servo") {
            requests.servos.emplace_back(action.target, action.value);
        } else if (k == "item_give" || k == "item_take") {
            changeItem(action.target, k == "item_give" ? action.value : -action.value, queue);
        } else if (k == "level_load") {
            requests.levelLoad = LevelLoadRequest{action.target, action.at, std::nullopt};
        } else if (k == "effect") {
            requests.effects.push_back({action.target, action.at.empty() ? eventSource : action.at, false});
        } else if (k == "effect_stop") {
            requests.effects.push_back({action.target, {}, true});
        } else if (k == "sound") {
            requests.sounds.push_back({action.target, action.at.empty() ? eventSource : action.at});
        } else if (k == "cinematic") {
            requests.cinematics.push_back(action.target);
        }
    }
    return true;
}

void GameLogic::run(const Event& event, std::uint64_t tick, LogicRequests& requests, std::vector<Event>& queue, unsigned& runs) {
    // Level rules first, then the game's rules, each in document order.
    for (const auto* rules : {&logic_.rules, &game_.logic.rules}) {
        const bool gameRule = rules == &game_.logic.rules;
        for (const auto& rule : *rules) {
            if (state().outcome != GameOutcome::Playing) return;
            if (rule.when.event != event.event) continue;
            // The game's "start" means the start of the whole game (queued with the marker
            // source "game"), a level's "start" the start of that level.
            if (event.event == "start" ? gameRule != (event.source == "game") : rule.when.source != event.source) continue;
            if (!runRule(rule, gameRule, tick, requests, queue, runs, event.source)) return;
        }
    }
}

bool GameLogic::listens(const std::string& event, const std::string& source) const {
    for (const auto* rules : {&logic_.rules, &game_.logic.rules})
        for (const auto& rule : *rules)
            if (rule.when.event == event && rule.when.source == source) return true;
    return false;
}

void GameLogic::tick(std::uint64_t tick, double seconds, const std::vector<LogicZoneEvent>& zones, LogicRequests& requests) {
    LogicInput input;
    input.zones = zones;
    step(tick, seconds, input, requests);
}

void GameLogic::step(std::uint64_t tick, double seconds, const LogicInput& input, LogicRequests& requests) {
    requests = {};
    if (empty()) return;
    auto& s = state();
    seconds = std::max(0.0, seconds);
    elapsed_ += seconds;
    s.elapsed += seconds;
    std::vector<Event> queue;
    // Game rules match "start" with an empty source; the marker keeps the two starts apart.
    if (!s.started) { s.started = true; queue.push_back({"start", "game"}); }
    if (!started_) { started_ = true; queue.push_back({"start", ""}); }
    // Committed Action changes are already visible to queries. Deliver
    // their events in dispatch order through this SAME queue and budget.
    // Game events survive travel; local events belong to this logic instance.
    std::vector<LogicActionChange> changes = std::move(s.actionChanges);
    s.actionChanges.clear();
    changes.insert(changes.end(), std::make_move_iterator(actionChanges_.begin()),
                   std::make_move_iterator(actionChanges_.end()));
    actionChanges_.clear();
    std::sort(changes.begin(), changes.end(), [](const auto& a, const auto& b) { return a.sequence < b.sequence; });
    for (auto& change : changes) queue.push_back({std::move(change.event), std::move(change.source)});
    for (const auto& [variable, delta] : added_)
        if (const auto* current = slot(variable)) assign(variable, *current + delta, queue);
    added_.clear();
    for (const auto& zone : input.zones)
        if (!hidden_.count(zone.placement)) queue.push_back({zone.npc ? "npc_touch" : zone.enter ? "zone_enter" : "zone_exit", zone.placement});
    for (const auto& zone : input.inside) {
        if (hidden_.count(zone)) continue;
        if (input.use) queue.push_back({"zone_use", zone});
        if (listens("zone_stay", zone)) queue.push_back({"zone_stay", zone});
    }
    for (const auto& [event, source] : input.scenes) queue.push_back({event, source});
    for (const auto& item : input.itemUse)
        if (itemCount(item) > 0) queue.push_back({"item_use", item});
    const auto advance = [&](const std::string& name, const project::LogicTimer& spec, Timer& timer) {
        if (!timer.running) return;
        timer.remaining -= seconds;
        if (timer.remaining > 1e-9) return;
        queue.push_back({"timer", name});
        if (spec.repeat) timer.remaining = std::max(timer.remaining + spec.seconds, 1e-6);
        else { timer.running = false; timer.remaining = 0; }
    };
    for (const auto& spec : logic_.timers) advance(spec.id, spec, timers_[spec.id]);
    for (const auto& spec : game_.logic.timers) advance(project::gameScopePrefix + spec.id, spec, s.timers[spec.id]);
    unsigned runs = 0;
    const bool earlier = overflowed_; // sticky for reporting, but every tick gets its own budget
    overflowed_ = false;
    for (std::size_t i = 0; i < queue.size() && s.outcome == GameOutcome::Playing && !overflowed_; ++i) {
        const Event event = queue[i]; // the queue may grow while running
        run(event, tick, requests, queue, runs);
    }
    overflowed_ = overflowed_ || earlier;
    if (notices_.size() > noticeLimit) notices_.erase(notices_.begin(), notices_.end() - noticeLimit);
}

std::optional<double> GameLogic::value(const std::string& variable) const {
    const auto* v = slot(variable);
    if (!v) return std::nullopt;
    return *v;
}
bool GameLogic::setValue(const std::string& variable, double value) {
    auto* v = slot(variable);
    if (!v || !std::isfinite(value)) return false;
    *v = clamp(variable, value);
    return true;
}
bool GameLogic::addLater(const std::string& variable, double delta) {
    if (!slot(variable) || !std::isfinite(delta)) return false;
    added_.emplace_back(variable, delta);
    return true;
}
bool GameLogic::timerRunning(const std::string& timer) const {
    const auto* t = timerSlot(timer);
    return t && t->running;
}
double GameLogic::timerRemaining(const std::string& timer) const {
    const auto* t = timerSlot(timer);
    return t && t->running ? std::max(0.0, t->remaining) : 0.0;
}
double GameLogic::itemCount(const std::string& item) const {
    const auto found = state().items.find(item);
    return found == state().items.end() ? 0.0 : found->second;
}
bool GameLogic::setItemCount(const std::string& item, double count) {
    const auto* spec = game_.item(item);
    if (!spec || !std::isfinite(count)) return false;
    state().items[item] = std::clamp(std::floor(count), 0.0, spec->maximum);
    return true;
}
bool GameLogic::queueActionChange(const std::string& event, const std::string& source, bool gameScoped,
                                  std::string& error) {
    auto& gameState = state();
    if (gameState.actionChanges.size() + actionChanges_.size() >= maxPendingActionChanges ||
        gameState.nextActionChange == std::numeric_limits<std::uint64_t>::max())
        return fail(error, "Pending legacy action change capacity exhausted");
    auto& pending = gameScoped ? gameState.actionChanges : actionChanges_;
    // Allocate before changing the scalar owner, so failure cannot leave a
    // committed value without its corresponding change event.
    pending.push_back({gameState.nextActionChange, event, source});
    ++gameState.nextActionChange;
    return true;
}

bool GameLogic::applyStateAction(const project::LogicAction& action, std::string& error) {
    if (outcome() != GameOutcome::Playing) return fail(error, "Game is not playing");
    if (!validId(gameScopedName(action.target)) || !action.at.empty() || !action.text.empty())
        return fail(error, "Invalid legacy state action target or payload");
    const auto& kind = action.kind;
    if (kind == "set" || kind == "add") {
        auto* current = slot(action.target);
        const auto* spec = isGameScoped(action.target) ? game_.logic.variable(gameScopedName(action.target)) : logic_.variable(action.target);
        if (!spec || !current || !std::isfinite(action.value) || !std::isfinite(*current))
            return fail(error, "Unknown variable or invalid numeric value");
        const auto next = kind == "set" ? action.value : *current + action.value;
        // The existing rule API clamps; a quest command must instead reject
        // a partial outcome (e.g. a cost whose subtraction exceeds a limit).
        if (!std::isfinite(next) || clamp(action.target, next) != next)
            return fail(error, "Variable action exceeds declared limits");
        if (next != *current) {
            if (!queueActionChange("variable", action.target, isGameScoped(action.target), error)) return false;
            *current = next;
        }
    } else if (kind == "item_give" || kind == "item_take") {
        const auto* spec = game_.item(action.target);
        const auto current = state().items.find(action.target);
        if (!spec || isGameScoped(action.target) || current == state().items.end() || !std::isfinite(action.value) ||
            action.value < 1 || action.value > spec->maximum || std::floor(action.value) != action.value ||
            !std::isfinite(current->second) || std::floor(current->second) != current->second ||
            current->second < 0 || current->second > spec->maximum)
            return fail(error, "Unknown item or invalid item count");
        const auto next = current->second + (kind == "item_give" ? action.value : -action.value);
        if (next < 0 || next > spec->maximum)
            return fail(error, "Insufficient inventory or item capacity");
        if (!queueActionChange("item", action.target, true, error)) return false;
        current->second = next;
    } else if (kind == "timer_start" || kind == "timer_stop") {
        const auto* spec = timerSpec(action.target);
        auto* timer = timerSlot(action.target);
        if (!spec || !timer || action.value != 0)
            return fail(error, "Unknown timer or invalid timer payload");
        if (kind == "timer_start") *timer = {true, spec->seconds};
        else timer->running = false;
    } else return fail(error, "Unsupported legacy state action");
    error.clear();
    return true;
}

std::vector<std::string> GameLogic::usableItems() const {
    std::vector<std::string> out;
    for (const auto& item : game_.items)
        if (item.usable && out.size() < 9) out.push_back(item.id);
    return out;
}
unsigned GameLogic::ruleRuns(const std::string& rule) const {
    const auto found = runs_.find(rule);
    if (found != runs_.end()) return found->second;
    const auto game = state().runs.find(rule);
    return game == state().runs.end() ? 0 : game->second;
}

std::vector<std::string> GameLogic::hudLines() const {
    std::vector<std::string> lines;
    const auto variables = [&](const project::LevelLogic& logic, const std::string& prefix) {
        for (const auto& v : logic.variables)
            if (v.hud) {
                const auto* value = slot(prefix + v.id);
                if (value) lines.push_back((v.label.empty() ? v.id : v.label) + ": " + shortNumber(*value));
            }
    };
    const auto timers = [&](const project::LevelLogic& logic, const std::string& prefix) {
        for (const auto& t : logic.timers)
            if (t.hud && timerRunning(prefix + t.id))
                lines.push_back((t.label.empty() ? t.id : t.label) + ": " +
                                std::to_string(static_cast<long long>(std::ceil(timerRemaining(prefix + t.id) - 1e-9))));
    };
    variables(logic_, "");
    variables(game_.logic, project::gameScopePrefix);
    timers(logic_, "");
    timers(game_.logic, project::gameScopePrefix);
    const auto usable = usableItems();
    for (const auto& item : game_.items) {
        const double count = itemCount(item.id);
        if (!item.hud || count <= 0) continue;
        const auto key = std::find(usable.begin(), usable.end(), item.id);
        lines.push_back((key != usable.end() ? "[" + std::to_string(key - usable.begin() + 1) + "] " : std::string()) +
                        (item.label.empty() ? item.id : item.label) + ": " + shortNumber(count));
    }
    return lines;
}
std::vector<std::string> GameLogic::recentMessages() const {
    std::vector<std::string> lines;
    for (const auto& notice : notices_)
        if (elapsed_ - notice.time < messageSeconds) lines.push_back(notice.text);
    if (lines.size() > 4) lines.erase(lines.begin(), lines.end() - 4);
    return lines;
}

Json GameLogic::snapshot() const {
    auto out = objectValue(), values = objectValue(), runs = objectValue(), last = objectValue();
    auto hidden = arrayValue(), notices = arrayValue();
    for (const auto& entry : values_) values.obj[entry.first] = numberValue(entry.second);
    for (const auto& entry : runs_) runs.obj[entry.first] = numberValue(entry.second);
    for (const auto& entry : lastRun_) last.obj[entry.first] = numberValue(entry.second);
    for (const auto& id : hidden_) hidden.arr.push_back(stringValue(id));
    for (const auto& notice : notices_) {
        auto n = objectValue();
        n.obj["tick"] = numberValue(static_cast<double>(notice.tick));
        n.obj["time"] = numberValue(notice.time);
        n.obj["text"] = stringValue(notice.text);
        n.obj["rule"] = stringValue(notice.rule);
        notices.arr.push_back(std::move(n));
    }
    out.obj["values"] = std::move(values);
    out.obj["timers"] = timersJson(timers_);
    out.obj["ruleRuns"] = std::move(runs);
    if (!lastRun_.empty()) out.obj["lastRun"] = std::move(last);
    out.obj["hidden"] = std::move(hidden);
    out.obj["notices"] = std::move(notices);
    out.obj["outcome"] = stringValue(gameOutcomeName(outcome()));
    out.obj["outcomeText"] = stringValue(outcomeText());
    out.obj["elapsed"] = numberValue(elapsed_);
    out.obj["started"] = boolValue(started_);
    return out;
}

void GameLogic::rememberLevel(const std::string& levelId) {
    if (game_.keepLevels && external_) external_->levels[levelId] = snapshot();
}

bool GameLogic::resumeLevel(const std::string& levelId, std::string& error) {
    if (!game_.keepLevels || !external_) return false;
    const auto found = external_->levels.find(levelId);
    if (found == external_->levels.end()) return false;
    const auto outcome = state().outcome;
    const auto text = state().outcomeText;
    Json kept = found->second;
    fit(kept); // it may come from a save game of an older version of the level
    if (!restore(kept, error)) return false;
    state().outcome = outcome;
    state().outcomeText = text;
    return true;
}

bool GameLogic::restore(const Json& s, std::string& error) {
    for (const char* name : {"values", "timers", "ruleRuns", "hidden", "notices", "outcome", "outcomeText", "elapsed", "started"})
        if (!s.contains(name)) return fail(error, "Invalid logic snapshot");
    for (const auto& member : s.obj)
        if (member.first != "values" && member.first != "timers" && member.first != "ruleRuns" && member.first != "lastRun" &&
            member.first != "hidden" && member.first != "notices" && member.first != "outcome" &&
            member.first != "outcomeText" && member.first != "elapsed" && member.first != "started")
            return fail(error, "Invalid logic snapshot");
    if (!s.at("hidden").isArray() || !s.at("notices").isArray() || !s.at("outcomeText").isString() ||
        !s.at("elapsed").isNumber() || !s.at("started").isBool())
        return fail(error, "Invalid logic snapshot");
    GameLogic next;
    next.build(logic_, &game_, external_);
    if (!external_) next.own_ = own_; // the game part is restored separately (GameState::restore)
    std::map<std::string, double> values;
    GameOutcome outcome = GameOutcome::Playing;
    if (!readNumbers(s.at("values"), [&](const std::string& id) { return logic_.variable(id) != nullptr; }, values,
                     "variable", error) ||
        !readTimers(s.at("timers"), [&](const std::string& id) { return logic_.timer(id) != nullptr; }, next.timers_, error) ||
        !readRuns(s.at("ruleRuns"), [&](const std::string& id) { return logic_.rule(id) != nullptr; }, next.runs_, error) ||
        (s.contains("lastRun") &&
         !readNumbers(s.at("lastRun"), [&](const std::string& id) { return logic_.rule(id) != nullptr; }, next.lastRun_,
                      "rule", error)) ||
        !readOutcome(s.at("outcome"), outcome, error))
        return false;
    for (const auto& entry : values) next.values_[entry.first] = next.clamp(entry.first, entry.second);
    for (const auto& id : s.at("hidden").arr) {
        if (!id.isString() || !validId(id.str)) return fail(error, "Logic snapshot: bad hidden placement");
        next.hidden_.insert(id.str);
    }
    for (const auto& n : s.at("notices").arr) {
        if (!exactFields(n, {"tick", "time", "text", "rule"}) || !n.at("tick").isNumber() || !n.at("time").isNumber() ||
            !n.at("text").isString() || !n.at("rule").isString())
            return fail(error, "Logic snapshot: bad notice");
        next.notices_.push_back({static_cast<std::uint64_t>(std::max(0.0, n.at("tick").number)), n.at("time").number,
                                 n.at("text").str, n.at("rule").str});
    }
    next.elapsed_ = std::max(0.0, s.at("elapsed").number);
    next.started_ = s.at("started").boolean;
    // Older saves carry the outcome only here; a game state restored after this one overrides it.
    next.state().outcome = outcome;
    next.state().outcomeText = s.at("outcomeText").str;
    *this = std::move(next);
    return true;
}

} // namespace fuhgame::runtime

