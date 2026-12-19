/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_INSANETEAMMATERULES_H
#define PLAYERBOTS_INSANETEAMMATERULES_H

// Custom: Sunken Temple PB-ST (F79). Pure rules for a player that an aura which sets its faction
// (SPELL_AURA_MOD_FACTION) has turned against its group with no charm: the Avatar of Hakkar's heroic Cause Insanity.
// The core sets the player's faction and clears UNIT_FLAG_PLAYER_CONTROLLED (AuraEffect::HandleAuraModFaction), so the
// "same group is friendly" rule of Unit::GetReactionTo no longer applies and the pair reacts by faction; the player
// keeps control. Kept free of game objects so tests/insane_teammate_rules_test.cpp can check them on the host;
// AttackersValue::IsInsaneTeammate and IsInsane read the game state into them.
namespace ai::insanity
{

// What a bot reads about a unit (a player, or a player's pet or guardian) to decide whether it is an insane teammate
struct TeammateRead
{
    bool self = false;          // the unit is the bot itself
    bool groupMember = false;   // the unit's player (itself, or its charmer or owner) is in the bot's group or raid
    bool charmed = false;       // that player or the bot is charmed: the charm rules (IsHostileTeammate) decide
    bool duelOpponent = false;  // that player is the bot's duel opponent: a duel stays a duel
    bool friendly = true;       // the core's reaction: bot->IsFriendlyTo(unit)
};

// A group member the core no longer calls friendly, with no charm and no duel: either it wears the aura (seen by a
// sane bot) or the bot does (an insane bot looking at its group). Such a unit is never a target, and no heal, buff or
// cure is aimed at it (the core refuses to assist a hostile unit and keeps a negative aura from a hostile dispeller).
constexpr bool IsInsaneTeammate(TeammateRead const& read)
{
    return read.groupMember && !read.self && !read.charmed && !read.duelOpponent && !read.friendly;
}

// The bot itself is insane: it wears the aura with no charm, in a group, in a dungeon. A faction aura out of a group
// or in the open world (a quest disguise) is left alone.
constexpr bool IsInsane(bool hasFactionAura, bool charmed, bool inGroup, bool inDungeon)
{
    return hasFactionAura && !charmed && inGroup && inDungeon;
}

// An insane bot casts no area spell of its own, and breaks off one it is casting or channeling: its group is hostile to
// it until the aura ends and would take the hits. Its pet's spells are the pet's (a pet keeps its faction).
constexpr bool RefusesAreaSpell(bool insane, bool affectsArea, bool petSpell)
{
    return insane && affectsArea && !petSpell;
}

}  // namespace ai::insanity

#endif
