/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Custom: host test of HeroProfileRules.h (Classless Hero HC10; run by tests/run.sh, not part of the module build).

#include "HeroProfileRules.h"
#include "check.h"
#include <initializer_list>

using namespace ai::hero_profile;

namespace
{
    constexpr uint8 CLASS_HERO = 10;

    void TestIsValidProfileClass()
    {
        for (uint32 cls = CLASS_WARRIOR; cls <= CLASS_DRUID; ++cls)
            CHECK(IsValidProfileClass(cls) == (cls != CLASS_HERO));

        CHECK(!IsValidProfileClass(0));
        CHECK(!IsValidProfileClass(CLASS_HERO));
        CHECK(!IsValidProfileClass(12));
        CHECK(!IsValidProfileClass(255));
        CHECK(!IsValidProfileClass(256 + CLASS_WARRIOR));
    }

    void TestProfilePowerType()
    {
        CHECK(ProfilePowerType(CLASS_WARRIOR, FORM_NONE) == POWER_RAGE);
        CHECK(ProfilePowerType(CLASS_WARRIOR, FORM_BATTLESTANCE) == POWER_RAGE);
        CHECK(ProfilePowerType(CLASS_ROGUE, FORM_NONE) == POWER_ENERGY);
        CHECK(ProfilePowerType(CLASS_ROGUE, FORM_STEALTH) == POWER_ENERGY);
        CHECK(ProfilePowerType(CLASS_DEATH_KNIGHT, FORM_NONE) == POWER_RUNIC_POWER);

        CHECK(ProfilePowerType(CLASS_DRUID, FORM_NONE) == POWER_MANA);
        CHECK(ProfilePowerType(CLASS_DRUID, FORM_CAT) == POWER_ENERGY);
        CHECK(ProfilePowerType(CLASS_DRUID, FORM_BEAR) == POWER_RAGE);
        CHECK(ProfilePowerType(CLASS_DRUID, FORM_DIREBEAR) == POWER_RAGE);
        CHECK(ProfilePowerType(CLASS_DRUID, FORM_MOONKIN) == POWER_MANA);
        CHECK(ProfilePowerType(CLASS_DRUID, FORM_TREE) == POWER_MANA);
        CHECK(ProfilePowerType(CLASS_DRUID, FORM_TRAVEL) == POWER_MANA);

        for (uint8 cls : {CLASS_PALADIN, CLASS_HUNTER, CLASS_PRIEST, CLASS_SHAMAN, CLASS_MAGE, CLASS_WARLOCK})
            CHECK(ProfilePowerType(cls, FORM_NONE) == POWER_MANA);

        // Forms of another class's kit never change a non-druid's answer
        CHECK(ProfilePowerType(CLASS_PRIEST, FORM_SHADOW) == POWER_MANA);
        CHECK(ProfilePowerType(CLASS_MAGE, FORM_CAT) == POWER_MANA);
        CHECK(ProfilePowerType(CLASS_HERO, FORM_BEAR) == POWER_MANA);
    }

    // Ruling 109A, every profile class and spec tab (tab order as the module's *_TABS enums)
    void TestProfileFocus()
    {
        using Hero::StatFocus;

        struct Row
        {
            uint8 cls;
            StatFocus tabs[3];
        };

        constexpr StatFocus S = StatFocus::Strength;
        constexpr StatFocus A = StatFocus::Agility;
        constexpr StatFocus I = StatFocus::Intellect;
        constexpr StatFocus P = StatFocus::Spirit;

        Row const rows[] = {
            {CLASS_WARRIOR, {S, S, S}},       // Arms, Fury, Protection
            {CLASS_PALADIN, {P, S, S}},       // Holy, Protection, Retribution
            {CLASS_HUNTER, {A, A, A}},        // Beast Mastery, Marksmanship, Survival
            {CLASS_ROGUE, {A, A, A}},         // Assassination, Combat, Subtlety
            {CLASS_PRIEST, {P, P, I}},        // Discipline, Holy, Shadow
            {CLASS_DEATH_KNIGHT, {S, S, S}},  // Blood, Frost, Unholy
            {CLASS_SHAMAN, {I, A, P}},        // Elemental, Enhancement, Restoration
            {CLASS_MAGE, {I, I, I}},          // Arcane, Fire, Frost
            {CLASS_WARLOCK, {I, I, I}},       // Affliction, Demonology, Destruction
            {CLASS_DRUID, {I, A, P}},         // Balance, Feral, Restoration
        };

        for (Row const& row : rows)
            for (uint8 tab = 0; tab < 3; ++tab)
                CHECK(ProfileFocus(row.cls, tab) == row.tabs[tab]);

        // Every valid profile class answers a real focus (never None, never Hybrid) for each tab
        for (uint32 cls = CLASS_WARRIOR; cls <= CLASS_DRUID; ++cls)
        {
            if (!IsValidProfileClass(cls))
                continue;

            for (uint8 tab = 0; tab < 3; ++tab)
            {
                StatFocus const focus = ProfileFocus(uint8(cls), tab);
                CHECK(focus != StatFocus::None && focus != StatFocus::Hybrid);
            }
        }

        // An invalid profile class or spec tab picks nothing
        CHECK(ProfileFocus(0, 0) == StatFocus::None);
        CHECK(ProfileFocus(CLASS_HERO, 0) == StatFocus::None);
        CHECK(ProfileFocus(12, 1) == StatFocus::None);
        CHECK(ProfileFocus(255, 2) == StatFocus::None);
        CHECK(ProfileFocus(CLASS_MAGE, 3) == StatFocus::None);
        CHECK(ProfileFocus(CLASS_WARRIOR, 255) == StatFocus::None);

        // The wire ids of the focus (CABL protocol, characters DB) are the enum values
        CHECK(uint8(StatFocus::Strength) == 1);
        CHECK(uint8(StatFocus::Agility) == 2);
        CHECK(uint8(StatFocus::Intellect) == 3);
        CHECK(uint8(StatFocus::Spirit) == 4);
        CHECK(uint8(StatFocus::Hybrid) == 5);
    }
}

int main()
{
    TestIsValidProfileClass();
    TestProfilePowerType();
    TestProfileFocus();
    return Report("hero_profile_rules_test");
}
