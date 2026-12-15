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
}

int main()
{
    TestIsValidProfileClass();
    TestProfilePowerType();
    return Report("hero_profile_rules_test");
}
