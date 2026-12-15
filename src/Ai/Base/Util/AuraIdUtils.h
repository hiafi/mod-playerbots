/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_AURAIDUTILS_H
#define PLAYERBOTS_AURAIDUTILS_H

#include "Common.h"
#include "ObjectGuid.h"
#include <vector>

class Aura;
class Unit;

// Id-based aura checks. Name-based checks are ambiguous because reworked spells share names with hidden
// auras. Every function takes a list of ids (one per rank); an empty caster matches any caster.
namespace ai::aura
{

// First aura on `unit` whose spell id is in `ids` (cast by `caster` if non-empty), else nullptr.
Aura* FindAura(Unit* unit, std::vector<uint32> const& ids, ObjectGuid caster = ObjectGuid::Empty);
bool HasAnyAura(Unit* unit, std::vector<uint32> const& ids, ObjectGuid caster = ObjectGuid::Empty);
// Stack count of the found aura, 0 if absent.
uint8 AuraStacks(Unit* unit, std::vector<uint32> const& ids, ObjectGuid caster = ObjectGuid::Empty);
// Charge count of the found aura, 0 if absent. Charges are separate from stacks: a charged aura keeps one stack.
uint8 AuraCharges(Unit* unit, std::vector<uint32> const& ids, ObjectGuid caster = ObjectGuid::Empty);
// Amount of effect `effIndex` (0-2) of the found aura, 0 if absent or the aura lacks that effect. For a
// SPELL_AURA_SCHOOL_ABSORB effect it is the absorb left, which drops as damage is absorbed.
int32 AuraEffectAmount(Unit* unit, std::vector<uint32> const& ids, uint8 effIndex,
                       ObjectGuid caster = ObjectGuid::Empty);
// Remaining duration in ms; 0 if absent; -1 if permanent.
int32 AuraRemainingMs(Unit* unit, std::vector<uint32> const& ids, ObjectGuid caster = ObjectGuid::Empty);
// Time elapsed since the found aura was applied or last refreshed, in ms: max duration minus remaining. 0 if absent or
// permanent.
int32 AuraElapsedMs(Unit* unit, std::vector<uint32> const& ids, ObjectGuid caster = ObjectGuid::Empty);
// True if `unit` has an aura with id `spellId` applied by any caster other than `unit` itself.
bool HasAuraFromOtherCaster(Unit* unit, uint32 spellId);
// True if `spellId` cast by `caster` would not stick on `target`: a stronger effect of the same "highest wins" group
// is already there (Devotion Aura under Stoneskin Totem, Battle Shout under Blessing of Might). The core refuses a
// pure-aura single-target cast with SPELL_FAILED_AURA_BOUNCED; an area or mixed-effect cast lands nothing. Either way
// an "aura missing" trigger keeps firing for as long as the other effect lasts, so a buff choice skips such a spell.
bool OutrankedByOtherBuff(Unit* caster, Unit* target, uint32 spellId);

}  // namespace ai::aura

#endif
