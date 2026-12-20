/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_CONTROLBREAKUTILS_H
#define PLAYERBOTS_CONTROLBREAKUTILS_H

#include "Define.h"
#include "SpellAuraDefines.h"
#include <initializer_list>

class Unit;

// Custom: mod-boss-mechanics hook (Sunken Temple R-ST2 B) - ai::control::SetKeepControlHook exists
#define PLAYERBOTS_HAS_KEEP_CONTROL_HOOK 1

// Custom: Sunken Temple R-ST2 B (CLEAR1). The loss-of-control checks the bots' breakers fire on, minus the auras a
// boss asks them to keep (ControlBreakRules.h).
namespace ai::control
{

// Custom: mod-boss-mechanics hook (Sunken Temple R-ST2 B) - does a boss on `unit`'s map ask the bots never to break
// aura `auraId` on it (a boss descriptor's keepControls)? Set once at startup by a module, on the world thread;
// nullptr (the default) keeps nothing. Called from the bot's map thread, only for units on that map (the bot itself,
// or a party member in heal range), so the hook may read the unit's map.
using KeepControlHook = bool (*)(Unit const* unit, uint32 auraId);
void SetKeepControlHook(KeepControlHook hook);

// The hook's answer; false with no hook.
bool IsKeptControl(Unit const* unit, uint32 auraId);

// `unit` carries an aura with an applied effect of one of `types`, or with one of the mechanics in `mechanicMask`
// (bits 1 << MECHANIC_*, the spell's or an applied effect's, as Unit::HasAuraWithMechanic reads them), and none of
// those matching auras is kept (IsKeptControl). The stock checks were Unit::HasAuraType / HasAuraWithMechanic.
bool HasBreakableControl(Unit const* unit, std::initializer_list<AuraType> types, uint64 mechanicMask);

}  // namespace ai::control

#endif
