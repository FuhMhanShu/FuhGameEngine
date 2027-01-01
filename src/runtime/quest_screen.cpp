#include <fuhgame/runtime/quest_screen.hpp>
#include <fuhgame/runtime/texts.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace fuhgame::runtime {
namespace {
std::string words(const fuhglgraphics::io::Json& value) {
    if (value.isBool()) return text(value.boolean ? "engine.quest.yes" : "engine.quest.no");
    if (value.isString()) return text(value.str);
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), std::trunc(value.number) == value.number ? "%.0f" : "%.1f", value.number);
    return buffer;
}
std::vector<const QuestJournalEntry*> entries(const QuestRuntime& quests) {
    std::vector<const QuestJournalEntry*> list;
    for (const auto& item : quests.journal()) if (item.second.state != project::QuestJournalState::Hidden) list.push_back(&item.second);
    std::stable_sort(list.begin(), list.end(), [](const auto* a, const auto* b) {
        const bool openA = a->state == project::QuestJournalState::Active, openB = b->state == project::QuestJournalState::Active;
        return openA != openB ? openA : a->tick > b->tick;
    });
    return list;
}
} // namespace

std::string questText(const std::string& key, const QuestBindings& arguments) {
    std::map<std::string, std::string> values;
    for (const auto& [name, value] : arguments) values.emplace(name, words(value));
    return text(key, values);
}

const QuestOffer* shownQuestOffer(const QuestRuntime& quests) {
    for (const auto& offer : quests.offers()) if (offer.audience != "external") return &offer;
    return nullptr;
}

void showQuestOffer(hud::GameHud& hud, const QuestOffer& offer, bool hasPicture) {
    hud::HudDialog dialog;
    if (!offer.speaker.empty()) {
        const auto key = "speaker." + offer.speaker;
        dialog.title = hasText(key) ? text(key) : offer.speaker;
        if (hasPicture) dialog.picture = key;
    }
    dialog.text = questText(offer.text, offer.arguments);
    const auto add = [&](const std::string& id, const std::string& title, bool enabled) {
        hud::HudButton button;
        button.id = "quest." + id;
        button.title = title;
        button.enabled = enabled;
        if (dialog.options.size() < 9) button.key = std::to_string(dialog.options.size() + 1);
        dialog.options.push_back(std::move(button));
    };
    if (offer.options.empty()) add("next", text("engine.quest.next"), true);
    for (const auto& option : offer.options) add(option.id, questText(option.text.empty() ? option.id : option.text, offer.arguments), option.available);
    dialog.bottom = hud.style.talkBelow;
    hud.dialog = std::move(dialog);
    hud::makeRoom(hud);
}

std::optional<QuestDecision> questAnswer(const QuestOffer& offer, const std::string& button) {
    if (offer.options.empty())
        return button == "quest.next" ? std::optional<QuestDecision>{{offer.instance, offer.node, offer.activation, {}}} : std::nullopt;
    for (const auto& option : offer.options)
        if (option.available && button == "quest." + option.id) return QuestDecision{offer.instance, offer.node, offer.activation, option.id};
    return std::nullopt;
}

std::optional<QuestDecision> questAnswer(const QuestOffer& offer, int key) {
    if (offer.options.empty()) return key == 0 || key == 1 ? questAnswer(offer, std::string("quest.next")) : std::nullopt;
    if (key < 1 || std::size_t(key) > offer.options.size()) return std::nullopt;
    return questAnswer(offer, "quest." + offer.options[std::size_t(key) - 1].id);
}

void showQuestGoal(hud::GameHud& hud, const QuestRuntime& quests) {
    if (hud.guide) return;
    const auto list = entries(quests);
    if (list.empty() || list.front()->state != project::QuestJournalState::Active) return;
    hud.guide = hud::HudGuide{{}, questText(list.front()->title, list.front()->arguments), questText(list.front()->text, list.front()->arguments), 0, 0};
}

hud::HudBoard questJournal(const QuestRuntime& quests) {
    hud::HudBoard board;
    board.title = text("engine.quest.journal");
    const auto list = entries(quests);
    const std::size_t rows = std::min<std::size_t>(list.size(), 8);
    for (std::size_t i = 0; i < rows; ++i) {
        const auto& entry = *list[i];
        const char* mark = entry.state == project::QuestJournalState::Active ? "" : entry.state == project::QuestJournalState::Done ? "engine.quest.done" : "engine.quest.failed";
        board.labels.push_back({questText(entry.title.empty() ? entry.entry : entry.title, entry.arguments) + (*mark ? " (" + text(mark) + ")" : std::string{}),
                                0.5f, (float(i) + 0.35f) / 8.f, 17.f});
        if (!entry.text.empty()) board.labels.push_back({questText(entry.text, entry.arguments), 0.5f, (float(i) + 0.72f) / 8.f, 12.f});
    }
    if (list.empty()) board.labels.push_back({text("engine.quest.empty"), 0.5f, 0.5f, 15.f});
    const auto open = std::count_if(list.begin(), list.end(), [](const auto* entry) { return entry->state == project::QuestJournalState::Active; });
    board.details.push_back(textOf("engine.quest.open", long(open)));
    hud::HudButton close;
    close.id = "quest.journal";
    close.title = text("engine.quest.close");
    close.key = "J";
    board.buttons.push_back(std::move(close));
    return board;
}

} // namespace fuhgame::runtime
