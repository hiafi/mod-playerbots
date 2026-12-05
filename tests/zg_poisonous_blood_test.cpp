/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Custom: host test of ZGHelpers.h (run by tests/run.sh, not part of the module build). The core's
// apps/dbc-tools/source/npcs/zul_gurub/hakkar.py defines the rework's Poisonous Blood 216195 (Df-28); the bots must
// keep it on a player for Hakkar's Blood Siphon like the stock 24321.

#include "ZGHelpers.h"
#include "check.h"
#include <algorithm>
#include <iterator>

using namespace ZulGurubHelpers;

namespace
{
    bool Held(uint32 spellId)
    {
        return std::any_of(std::begin(POISONOUS_BLOOD_SPELLS), std::end(POISONOUS_BLOOD_SPELLS),
                           [spellId](ZulGurubSpells spell) { return static_cast<uint32>(spell) == spellId; });
    }

    void TestPoisonousBloodSpells()
    {
        CHECK(Held(24321));   // stock
        CHECK(Held(216195));  // the rework's copy
        CHECK(!Held(24328));  // Corrupted Blood is not Poisonous Blood
        CHECK(std::size(POISONOUS_BLOOD_SPELLS) == 2);
    }
}

int main()
{
    TestPoisonousBloodSpells();
    return Report("zg_poisonous_blood_test");
}
