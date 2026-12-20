/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Custom: host test of ControlBreakRules.h (run by tests/run.sh, not part of the module build). Sunken Temple R-ST2 B
// (CLEAR1): the bots never break a control aura a boss asks them to keep (the Shade of Eranikus's Deep Slumber).

#include "ControlBreakRules.h"
#include "check.h"

using namespace ai::control;

namespace
{
    void TestBreakWanted()
    {
        // No matching control: nothing to break.
        CHECK(!BreakWanted(false, false));
        // A plain stun, fear or sleep: break it, as stock.
        CHECK(BreakWanted(true, false));
        // Deep Slumber alone, or with another control the breaker also ends: keep it, so no break.
        CHECK(!BreakWanted(true, true));
    }
}

int main()
{
    TestBreakWanted();
    return Report("control_break_rules_test");
}
