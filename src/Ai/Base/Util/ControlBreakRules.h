/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_CONTROLBREAKRULES_H
#define PLAYERBOTS_CONTROLBREAKRULES_H

// Custom: Sunken Temple R-ST2 B (CLEAR1). Pure rule for the bots' loss-of-control breakers (Every Man for Himself,
// Will of the Forsaken, Berserker Rage, Lichborne, a Tremor Totem for a party member): a boss may ask the bots to keep
// a control aura on (the Shade of Eranikus's Deep Slumber shelters the sleeper from Waking Nightmare). A breaker ends
// every control of the kinds it matches at once (a mechanic dispel), the kept one with the rest, so a breaker is wanted
// only while some aura matches its check and none of the matching auras is kept. Kept free of game objects so
// tests/control_break_rules_test.cpp can check it on the host; ai::control::HasBreakableControl reads the auras.
namespace ai::control
{

constexpr bool BreakWanted(bool anyMatched, bool anyMatchedKept)
{
    return anyMatched && !anyMatchedKept;
}

}  // namespace ai::control

#endif
