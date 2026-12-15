/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_HEROPROFILERULES_H
#define PLAYERBOTS_HEROPROFILERULES_H

// Custom: Classless Hero HC10. Pure rules of a Hero bot's profile class (the stock class it plays as), kept free of
// game objects so tests/hero_profile_rules_test.cpp can check them on the host (HeroMechanics.h only forward-declares
// the game classes).

#include "HeroMechanics.h"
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

    // The spec tabs of the profile classes (index in the class's three talent trees, the order of the HUNTER_TABS ...
    // WARRIOR_TABS enums in PlayerbotAI.h; PlayerbotFactory.cpp static_asserts they match)
    inline constexpr uint8 PALADIN_HOLY_TAB = 0;
    inline constexpr uint8 PRIEST_SHADOW_TAB = 2;
    inline constexpr uint8 DRUID_BALANCE_TAB = 0;
    inline constexpr uint8 DRUID_FERAL_TAB = 1;
    inline constexpr uint8 SHAMAN_ELEMENTAL_TAB = 0;
    inline constexpr uint8 SHAMAN_ENHANCEMENT_TAB = 1;

    // The stat focus a Hero bot starts with (ruling 109A): the focus whose stat the profile class's spec lives on.
    // Strength: Warrior, Death Knight, Retribution and Protection Paladin. Agility: Rogue, Hunter, Feral Druid,
    // Enhancement Shaman. Intellect: Mage, Warlock, Shadow Priest, Balance Druid, Elemental Shaman. Spirit: the healer
    // specs (Holy and Discipline Priest, Holy Paladin, Restoration Druid and Shaman). StatFocus::None for an invalid
    // profile class or spec tab (the caller picks nothing).
    constexpr Hero::StatFocus ProfileFocus(uint8 profileClass, uint8 specTab)
    {
        if (specTab > 2)
            return Hero::StatFocus::None;

        switch (profileClass)
        {
            case CLASS_WARRIOR:
            case CLASS_DEATH_KNIGHT:
                return Hero::StatFocus::Strength;
            case CLASS_PALADIN:
                return specTab == PALADIN_HOLY_TAB ? Hero::StatFocus::Spirit : Hero::StatFocus::Strength;
            case CLASS_ROGUE:
            case CLASS_HUNTER:
                return Hero::StatFocus::Agility;
            case CLASS_MAGE:
            case CLASS_WARLOCK:
                return Hero::StatFocus::Intellect;
            case CLASS_PRIEST:
                return specTab == PRIEST_SHADOW_TAB ? Hero::StatFocus::Intellect : Hero::StatFocus::Spirit;
            case CLASS_DRUID:
                if (specTab == DRUID_BALANCE_TAB)
                    return Hero::StatFocus::Intellect;

                return specTab == DRUID_FERAL_TAB ? Hero::StatFocus::Agility : Hero::StatFocus::Spirit;
            case CLASS_SHAMAN:
                if (specTab == SHAMAN_ELEMENTAL_TAB)
                    return Hero::StatFocus::Intellect;

                return specTab == SHAMAN_ENHANCEMENT_TAB ? Hero::StatFocus::Agility : Hero::StatFocus::Spirit;
            default:
                return Hero::StatFocus::None;
        }
    }
}

#endif
