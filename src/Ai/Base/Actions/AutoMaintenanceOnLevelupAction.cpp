/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AutoMaintenanceOnLevelupAction.h"
#include "AiFactory.h"
#include "BroadcastHelper.h"
#include "CompanionMgr.h"
#include "DeathKnightReworkIds.h"
#include "HeroMechanics.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotFactory.h"
#include "RandomPlayerbotMgr.h"
#include "RogueReworkUtils.h"
#include "SharedDefines.h"
#include "SpellMgr.h"

bool AutoMaintenanceOnLevelupAction::Execute(Event /*event*/)
{
    AutoPickTalents();

    // Custom: the bots whose talents were just picked, see AutoPickTalents
    bool const levelsAlone = sRandomPlayerbotMgr.IsRandomBot(bot) || CompanionMgr::Instance().IsCompanion(bot);

    // Rework: a Blood Death Knight becomes a tank at level 10 (Blood Presence). The engines cache the strategy type
    // when they start, so rebuild the strategies once, now that the talents are picked
    // Custom: HC10 profile class
    if (PlayerbotAI::BotClass(bot) == CLASS_DEATH_KNIGHT && bot->GetLevel() == ai::dk_rework::TANK_MIN_LEVEL &&
        levelsAlone)
        botAI->ResetStrategies();

    // Rework: a rogue's spec, and with it the tank role of the Combat tank build, starts with its first talent point.
    // The engines cache the strategy type when they start, so rebuild the strategies once, now that it is picked
    // Custom: HC10 profile class
    if (PlayerbotAI::BotClass(bot) == CLASS_ROGUE && bot->GetLevel() == ai::rogue_rework::FIRST_TALENT_LEVEL &&
        levelsAlone)
        botAI->ResetStrategies();

    AutoLearnSpell();
    AutoTeleportForLevel();
    AutoUpgradeEquip();

    return true;
}

void AutoMaintenanceOnLevelupAction::AutoTeleportForLevel()
{
    if (!sPlayerbotAIConfig.AutoTeleportForLevel || !sRandomPlayerbotMgr.IsRandomBot(bot))
        return;

    if (botAI->HasGameClientMaster())
        return;

    sRandomPlayerbotMgr.RandomTeleportForLevel(bot);
    return;
}

void AutoMaintenanceOnLevelupAction::AutoPickTalents()
{
    // Custom: a companion levels its talents like a random bot does
    bool const isRandomBot = sRandomPlayerbotMgr.IsRandomBot(bot) || CompanionMgr::Instance().IsCompanion(bot);
    if (!(isRandomBot ? sPlayerbotAIConfig.AutoPickTalents
                      : sPlayerbotAIConfig.AutoPickTalentsForPlayerControlledBots))
        return;

    if (bot->GetFreeTalentPoints() <= 0)
        return;

    // Rework: a Death Knight's first talent point rolls its premade slot (the 6.0 to 6.3 Blood / Frost split); keep
    // the slot it landed on, so the later level-ups top up the same link. A rogue's first point re-rolls a missing or
    // unnamed slot (4.1 / 4.6 would drift to the tab's first slot, 4.0 / 4.5), so it is kept the same way. A warrior
    // (S2) likewise keeps the 1.0 / 1.1 / 1.3 / 1.4 slot its first point rolled
    std::map<uint8, uint32> tabs = AiFactory::GetPlayerSpecTabs(bot);
    bool const noTalentPoints = tabs[0] + tabs[1] + tabs[2] == 0;
    // Custom: HC10 profile class
    bool const firstDeathKnightPoint = PlayerbotAI::BotClass(bot) == CLASS_DEATH_KNIGHT && noTalentPoints;
    bool const firstRoguePoint = PlayerbotAI::BotClass(bot) == CLASS_ROGUE && noTalentPoints;
    bool const firstWarriorPoint = PlayerbotAI::BotClass(bot) == CLASS_WARRIOR && noTalentPoints;

    PlayerbotFactory factory(bot, bot->GetLevel());
    uint32 const specIndex = factory.InitTalentsTree(true, true, isRandomBot);
    if (firstDeathKnightPoint || firstRoguePoint || firstWarriorPoint)
        sRandomPlayerbotMgr.SetValue(bot->GetGUID().GetCounter(), "specNo", specIndex + 1);

    factory.InitPetTalents();
}

void AutoMaintenanceOnLevelupAction::AutoLearnSpell()
{
    std::ostringstream out;
    LearnSpells(&out);

    if (!out.str().empty())
    {
        std::string const temp = out.str();
        out.seekp(0);
        out << "Learned spells: ";
        out << temp;
        out.seekp(-2, out.cur);
        out << ".";
        botAI->TellMaster(out);
    }
    return;
}

void AutoMaintenanceOnLevelupAction::LearnSpells(std::ostringstream* out)
{
    BroadcastHelper::BroadcastLevelup(botAI, bot);
    // Custom: a companion learns its spells like a random bot does
    bool const learnsAlone = sRandomPlayerbotMgr.IsRandomBot(bot) || CompanionMgr::Instance().IsCompanion(bot);
    if (sPlayerbotAIConfig.AutoLearnTrainerSpells && learnsAlone)
        LearnTrainerSpells(out);
    // Custom: Classless Hero HC10 - an addclass Hero bot has no class trainer (core refuses a Hero at every one), so
    // it learns its profile kit up to the new level here; a stock addclass bot still goes to its trainer
    else if (sPlayerbotAIConfig.AutoLearnTrainerSpells && Hero::IsHero(bot))
        PlayerbotFactory(bot, bot->GetLevel()).InitClassSpells();

    if (sPlayerbotAIConfig.AutoLearnQuestSpells && learnsAlone)
        LearnQuestSpells(out);
}

void AutoMaintenanceOnLevelupAction::LearnTrainerSpells(std::ostringstream* /*out*/)
{
    PlayerbotFactory factory(bot, bot->GetLevel());
    factory.InitSkills();
    factory.InitClassSpells();
    factory.InitAvailableSpells();
    factory.InitPet();
}

void AutoMaintenanceOnLevelupAction::LearnQuestSpells(std::ostringstream* out)
{
    // Custom: Classless Hero HC10 - a Hero passes every class's class quests (HC8), so this would teach a Hero bot the
    // quest spells of every class; its kit comes from the Hero ability learn instead
    if (Hero::IsHero(bot))
        return;

    ObjectMgr::QuestMap const& questTemplates = sObjectMgr->GetQuestTemplates();
    for (ObjectMgr::QuestMap::const_iterator i = questTemplates.begin(); i != questTemplates.end(); ++i)
    {
        Quest const* quest = i->second;

        if (!quest->GetRequiredClasses() || quest->IsRepeatable() || quest->GetMinLevel() < 10 ||
            quest->GetMinLevel() > bot->GetLevel())
        {
            continue;
        }

        if (!bot->SatisfyQuestClass(quest, false) || !bot->SatisfyQuestRace(quest, false) ||
            !bot->SatisfyQuestSkill(quest, false))
        {
            continue;
        }

        int32 spellId = quest->GetRewSpellCast();
        if (!spellId)
            continue;

        SpellInfo const* spellInfo = sSpellMgr->GetSpellInfo(spellId);
        if (!spellInfo)
            continue;

        bool found = false;
        for (uint8 i = 0; i < MAX_SPELL_EFFECTS; ++i)
        {
            if (spellInfo->Effects[i].Effect == SPELL_EFFECT_LEARN_SPELL && spellInfo->Effects[i].TriggerSpell &&
                !bot->HasSpell(spellInfo->Effects[i].TriggerSpell))
            {
                if (SpellInfo const* triggeredInfo = sSpellMgr->GetSpellInfo(spellInfo->Effects[i].TriggerSpell))
                    if (triggeredInfo->Effects[0].Effect == SPELL_EFFECT_TRADE_SKILL)
                        break;

                found = true;
                break;
            }
        }

        if (!found)
            continue;

        bot->CastSpell(bot, spellId, true);

        uint32 rewSpellId = quest->GetRewSpell();
        if (rewSpellId)
        {
            if (SpellInfo const* rewSpellInfo = sSpellMgr->GetSpellInfo(rewSpellId))
            {
                *out << FormatSpell(rewSpellInfo) << ", ";
                continue;
            }
        }

        *out << FormatSpell(spellInfo) << ", ";
    }
}

std::string const AutoMaintenanceOnLevelupAction::FormatSpell(SpellInfo const* sInfo)
{
    std::ostringstream out;
    std::string const rank = sInfo->Rank[0];

    if (rank.empty())
        out << "|cffffffff|Hspell:" << sInfo->Id << "|h[" << sInfo->SpellName[LOCALE_enUS] << "]|h|r";
    else
        out << "|cffffffff|Hspell:" << sInfo->Id << "|h[" << sInfo->SpellName[LOCALE_enUS] << " " << rank << "]|h|r";

    return out.str();
}

void AutoMaintenanceOnLevelupAction::AutoUpgradeEquip()
{
    if (!sRandomPlayerbotMgr.IsRandomBot(bot))
        return;

    PlayerbotFactory factory(bot, bot->GetLevel());

    factory.CleanupConsumables();

    factory.InitAmmo();
    factory.InitReagents();
    factory.InitFood();
    factory.InitConsumables();
    factory.InitPotions();

    if (sPlayerbotAIConfig.AutoUpgradeEquip)
        factory.InitEquipment(true);
}
