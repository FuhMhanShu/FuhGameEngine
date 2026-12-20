#include <fuhgame/runtime/game_logic.hpp>
#include "../project/document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace fuhgame::runtime {
using namespace project::detail;

namespace {
constexpr std::size_t noticeLimit = 64;

std::string shortNumber(double value) {
    std::ostringstream out;
    if (std::abs(value - std::round(value)) < 1e-9) out << static_cast<long long>(std::llround(value));
    else out << std::round(value * 100.0) / 100.0;
    return out.str();
}
Json boolValue(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
} // namespace

const char* gameOutcomeName(GameOutcome outcome) noexcept {
    return outcome == GameOutcome::Won ? "won" : outcome == GameOutcome::Lost ? "lost" : "playing";
}

void GameLogic::build(const project::LevelLogic& logic) {
    *this = GameLogic{};
    logic_ = logic;
    for (const auto& variable : logic_.variables) values_[variable.id] = clamp(variable.id, variable.initial);
    for (const auto& timer : logic_.timers) timers_[timer.id] = {timer.autostart, timer.autostart ? timer.seconds : 0.0};
}

double GameLogic::clamp(const std::string& variable, double value) const {
    if (const auto* spec = logic_.variable(variable)) {
        if (spec->minimum) value = std::max(value, *spec->minimum);
        if (spec->maximum) value = std::min(value, *spec->maximum);
    }
    return value;
}

void GameLogic::assign(const std::string& variable, double value, std::vector<Event>& queue) {
    const auto found = values_.find(variable);
    if (found == values_.end()) return;
    value = clamp(variable, value);
    if (value == found->second) return;
    found->second = value;
    queue.push_back({"variable", variable});
}

bool GameLogic::holds(const project::LogicCondition& c) const {
    const auto found = values_.find(c.variable);
    if (found == values_.end()) return false;
    const double v = found->second;
    if (c.compare == "==") return v == c.value;
    if (c.compare == "!=") return v != c.value;
    if (c.compare == "<") return v < c.value;
    if (c.compare == "<=") return v <= c.value;
    if (c.compare == ">") return v > c.value;
    if (c.compare == ">=") return v >= c.value;
    return false;
}

void GameLogic::run(const Event& event, std::uint64_t tick, LogicRequests& requests, std::vector<Event>& queue, unsigned& runs) {
    for (const auto& rule : logic_.rules) {
        if (outcome_ != GameOutcome::Playing) return;
        if (rule.when.event != event.event || rule.when.source != event.source) continue;
        auto& count = runs_[rule.id];
        if (rule.once && count > 0) continue;
        if (!std::all_of(rule.conditions.begin(), rule.conditions.end(), [&](const auto& c) { return holds(c); })) continue;
        if (runs >= cascadeLimit) { overflowed_ = true; return; }
        ++runs;
        ++count;
        for (const auto& action : rule.actions) {
            if (outcome_ != GameOutcome::Playing) break;
            const auto& k = action.kind;
            if (k == "set") assign(action.target, action.value, queue);
            else if (k == "add") {
                const auto found = values_.find(action.target);
                if (found != values_.end()) assign(action.target, found->second + action.value, queue);
            } else if (k == "message") {
                notices_.push_back({tick, elapsed_, action.text, rule.id});
            } else if (k == "timer_start") {
                if (const auto* spec = logic_.timer(action.target)) timers_[spec->id] = {true, spec->seconds};
            } else if (k == "timer_stop") {
                timers_[action.target].running = false;
            } else if (k == "win" || k == "lose") {
                outcome_ = k == "win" ? GameOutcome::Won : GameOutcome::Lost;
                outcomeText_ = !action.text.empty() ? action.text : k == "win" ? "Gewonnen!" : "Verloren!";
                notices_.push_back({tick, elapsed_, outcomeText_, rule.id});
            } else if (k == "hide") {
                requests.hiddenChanged = hidden_.insert(action.target).second || requests.hiddenChanged;
            } else if (k == "show") {
                requests.hiddenChanged = hidden_.erase(action.target) > 0 || requests.hiddenChanged;
            } else if (k == "teleport") {
                requests.teleport = action.target;
            } else if (k == "servo") {
                requests.servos.emplace_back(action.target, action.value);
            }
        }
    }
}

void GameLogic::tick(std::uint64_t tick, double seconds, const std::vector<LogicZoneEvent>& zones, LogicRequests& requests) {
    requests = {};
    if (logic_.empty()) return;
    elapsed_ += std::max(0.0, seconds);
    std::vector<Event> queue;
    if (!started_) { started_ = true; queue.push_back({"start", ""}); }
    for (const auto& zone : zones)
        if (!hidden_.count(zone.placement)) queue.push_back({zone.npc ? "npc_touch" : zone.enter ? "zone_enter" : "zone_exit", zone.placement});
    for (const auto& spec : logic_.timers) {
        auto& timer = timers_[spec.id];
        if (!timer.running) continue;
        timer.remaining -= seconds;
        if (timer.remaining > 1e-9) continue;
        queue.push_back({"timer", spec.id});
        if (spec.repeat) timer.remaining = std::max(timer.remaining + spec.seconds, 1e-6);
        else { timer.running = false; timer.remaining = 0; }
    }
    unsigned runs = 0;
    const bool earlier = overflowed_; // sticky for reporting, but every tick gets its own budget
    overflowed_ = false;
    for (std::size_t i = 0; i < queue.size() && outcome_ == GameOutcome::Playing && !overflowed_; ++i) {
        const Event event = queue[i]; // the queue may grow while running
        run(event, tick, requests, queue, runs);
    }
    overflowed_ = overflowed_ || earlier;
    if (notices_.size() > noticeLimit) notices_.erase(notices_.begin(), notices_.end() - noticeLimit);
}

std::optional<double> GameLogic::value(const std::string& variable) const {
    const auto found = values_.find(variable);
    if (found == values_.end()) return std::nullopt;
    return found->second;
}
bool GameLogic::setValue(const std::string& variable, double value) {
    const auto found = values_.find(variable);
    if (found == values_.end() || !std::isfinite(value)) return false;
    found->second = clamp(variable, value);
    return true;
}
bool GameLogic::timerRunning(const std::string& timer) const {
    const auto found = timers_.find(timer);
    return found != timers_.end() && found->second.running;
}
double GameLogic::timerRemaining(const std::string& timer) const {
    const auto found = timers_.find(timer);
    return found != timers_.end() && found->second.running ? std::max(0.0, found->second.remaining) : 0.0;
}
unsigned GameLogic::ruleRuns(const std::string& rule) const {
    const auto found = runs_.find(rule);
    return found == runs_.end() ? 0 : found->second;
}

std::vector<std::string> GameLogic::hudLines() const {
    std::vector<std::string> lines;
    for (const auto& v : logic_.variables)
        if (v.hud) lines.push_back((v.label.empty() ? v.id : v.label) + ": " + shortNumber(values_.at(v.id)));
    for (const auto& t : logic_.timers)
        if (t.hud && timerRunning(t.id))
            lines.push_back((t.label.empty() ? t.id : t.label) + ": " +
                            std::to_string(static_cast<long long>(std::ceil(timerRemaining(t.id) - 1e-9))));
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
    auto out = objectValue(), values = objectValue(), timers = objectValue(), runs = objectValue();
    auto hidden = arrayValue(), notices = arrayValue();
    for (const auto& entry : values_) values.obj[entry.first] = numberValue(entry.second);
    for (const auto& entry : timers_) {
        auto t = objectValue();
        t.obj["running"] = boolValue(entry.second.running);
        t.obj["remaining"] = numberValue(entry.second.remaining);
        timers.obj[entry.first] = std::move(t);
    }
    for (const auto& entry : runs_) runs.obj[entry.first] = numberValue(entry.second);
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
    out.obj["timers"] = std::move(timers);
    out.obj["ruleRuns"] = std::move(runs);
    out.obj["hidden"] = std::move(hidden);
    out.obj["notices"] = std::move(notices);
    out.obj["outcome"] = stringValue(gameOutcomeName(outcome_));
    out.obj["outcomeText"] = stringValue(outcomeText_);
    out.obj["elapsed"] = numberValue(elapsed_);
    out.obj["started"] = boolValue(started_);
    return out;
}

bool GameLogic::restore(const Json& s, std::string& error) {
    if (!exactFields(s, {"values", "timers", "ruleRuns", "hidden", "notices", "outcome", "outcomeText", "elapsed", "started"}) ||
        !s.at("values").isObject() || !s.at("timers").isObject() || !s.at("ruleRuns").isObject() ||
        !s.at("hidden").isArray() || !s.at("notices").isArray() || !s.at("outcome").isString() ||
        !s.at("outcomeText").isString() || !s.at("elapsed").isNumber() || !s.at("started").isBool())
        return fail(error, "Invalid logic snapshot");
    GameLogic next;
    next.build(logic_);
    for (const auto& entry : s.at("values").obj) {
        if (!next.values_.count(entry.first) || !entry.second.isNumber() || !std::isfinite(entry.second.number))
            return fail(error, "Logic snapshot: unknown or bad variable " + entry.first);
        next.values_[entry.first] = next.clamp(entry.first, entry.second.number);
    }
    for (const auto& entry : s.at("timers").obj) {
        const auto& t = entry.second;
        if (!logic_.timer(entry.first) || !exactFields(t, {"running", "remaining"}) || !t.at("running").isBool() ||
            !t.at("remaining").isNumber() || !std::isfinite(t.at("remaining").number))
            return fail(error, "Logic snapshot: unknown or bad timer " + entry.first);
        next.timers_[entry.first] = {t.at("running").boolean, t.at("remaining").number};
    }
    for (const auto& entry : s.at("ruleRuns").obj) {
        if (!logic_.rule(entry.first) || !entry.second.isNumber() || entry.second.number < 0 || entry.second.number > 4e9)
            return fail(error, "Logic snapshot: unknown or bad rule " + entry.first);
        next.runs_[entry.first] = static_cast<unsigned>(entry.second.number);
    }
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
    const auto& outcome = s.at("outcome").str;
    if (outcome == "won") next.outcome_ = GameOutcome::Won;
    else if (outcome == "lost") next.outcome_ = GameOutcome::Lost;
    else if (outcome != "playing") return fail(error, "Logic snapshot: bad outcome");
    next.outcomeText_ = s.at("outcomeText").str;
    next.elapsed_ = std::max(0.0, s.at("elapsed").number);
    next.started_ = s.at("started").boolean;
    *this = std::move(next);
    return true;
}

} // namespace fuhgame::runtime
