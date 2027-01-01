#pragma once

/// @file quest_screen.hpp
/// @brief Default presentation of quest lines, choices and the journal as
/// HUD data (QE-07). GL-free; a game may read QuestView and draw its own.

#include <fuhgame/hud/game_hud.hpp>
#include <fuhgame/runtime/quest_runtime.hpp>

namespace fuhgame::runtime {

/// A text key or plain text in the current language with its {placeholders}.
std::string questText(const std::string& text, const QuestBindings& arguments);

/// The line or player choice to show now: the one that has waited longest.
/// External decisions are never shown. Null: nobody speaks.
const QuestOffer* shownQuestOffer(const QuestRuntime& quests);

/// Puts the offer into the HUD. The speaker "warden" is named by the text
/// "speaker.warden" and has the picture of the same name, if `hasPicture`.
/// Buttons are "quest.next" or "quest.<option>", with the keys 1, 2, ...
void showQuestOffer(hud::GameHud& hud, const QuestOffer& offer, bool hasPicture);
/// The decision behind a button or number key (1..9, 0 = go on); nothing for
/// other buttons and locked options.
std::optional<QuestDecision> questAnswer(const QuestOffer& offer, const std::string& button);
std::optional<QuestDecision> questAnswer(const QuestOffer& offer, int key);

/// The goal changed last, where the HUD has no guide of its own.
void showQuestGoal(hud::GameHud& hud, const QuestRuntime& quests);
/// All entries but hidden ones, open goals first, newest first.
hud::HudBoard questJournal(const QuestRuntime& quests);

} // namespace fuhgame::runtime
