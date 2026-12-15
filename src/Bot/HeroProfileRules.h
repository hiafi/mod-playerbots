/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_HEROPROFILERULES_H
#define PLAYERBOTS_HEROPROFILERULES_H

// Custom: Classless Hero HC10. Pure rules of a Hero bot's profile class (the stock class it plays as), kept free of
// game objects so tests/hero_profile_rules_test.cpp can check them on the host.

#include "SharedDefines.h"
#include "UnitDefines.h"

namespace ai::hero_profile
{
    // A profile is a stock playable class: never 0, the Hero (10) or an unused id
    constexpr bool IsValidProfileClass(uint32 profileClass)
    {
        switch (profileClass)
        {
            case CLASS_WARRIOR:
            case CLASS_PALADIN:
            case CLASS_HUNTER:
            case CLASS_ROGUE:
            case CLASS_PRIEST:
            case CLASS_DEATH_KNIGHT:
            case CLASS_SHAMAN:
            case CLASS_MAGE:
            case CLASS_WARLOCK:
            case CLASS_DRUID:
                return true;
            default:
                return false;
        }
    }

    // The main power of the profile class, as a stock character of that class would have it: a Hero's own main power
    // is always mana, with rage, energy and runic power beside it. A druid follows its form like the core's shapeshift
    // handler does.
    constexpr Powers ProfilePowerType(uint8 profileClass, ShapeshiftForm form)
    {
        switch (profileClass)
        {
            case CLASS_WARRIOR:
                return POWER_RAGE;
            case CLASS_ROGUE:
                return POWER_ENERGY;
            case CLASS_DEATH_KNIGHT:
                return POWER_RUNIC_POWER;
            case CLASS_DRUID:
                if (form == FORM_CAT)
                    return POWER_ENERGY;
                if (form == FORM_BEAR || form == FORM_DIREBEAR)
                    return POWER_RAGE;
                return POWER_MANA;
            default:
                return POWER_MANA;
        }
    }
}

#endif
