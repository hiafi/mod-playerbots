/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Custom: host test of InsaneTeammateRules.h (run by tests/run.sh, not part of the module build). Sunken Temple PB-ST
// (F79): the Avatar of Hakkar's heroic Cause Insanity sets a player's faction with no charm.

#include "InsaneTeammateRules.h"
#include "check.h"

using namespace ai::insanity;

namespace
{
    // A group member the core reads as hostile: the insane teammate (or the group seen by an insane bot)
    TeammateRead Insane()
    {
        TeammateRead read;
        read.groupMember = true;
        read.friendly = false;
        return read;
    }

    void TestInsaneTeammateIsNoTarget()
    {
        CHECK(IsInsaneTeammate(Insane()));

        TeammateRead sane = Insane();
        sane.friendly = true;  // no aura on either side: the core's "same group is friendly" rule holds
        CHECK(!IsInsaneTeammate(sane));
        CHECK(!IsInsaneTeammate(TeammateRead()));
    }

    void TestOtherRulesDecide()
    {
        TeammateRead stranger = Insane();
        stranger.groupMember = false;  // a hostile player out of the group: the PvP rules decide
        CHECK(!IsInsaneTeammate(stranger));

        TeammateRead charmed = Insane();
        charmed.charmed = true;  // a charm (Arugal's Turned, a mind control): IsHostileTeammate and the stock rules
        CHECK(!IsInsaneTeammate(charmed));

        TeammateRead duel = Insane();
        duel.duelOpponent = true;  // a duel inside the group stays a duel
        CHECK(!IsInsaneTeammate(duel));

        TeammateRead self = Insane();
        self.self = true;
        CHECK(!IsInsaneTeammate(self));
    }

    void TestInsaneBot()
    {
        CHECK(IsInsane(true, false, true, true));
        CHECK(!IsInsane(false, false, true, true));  // no faction aura
        CHECK(!IsInsane(true, true, true, true));    // charmed: the charm rules
        CHECK(!IsInsane(true, false, false, true));  // no group: nobody to hurt
        CHECK(!IsInsane(true, false, true, false));  // open world: a quest disguise is left alone
    }

    void TestNoAreaSpells()
    {
        CHECK(RefusesAreaSpell(true, true, false));
        CHECK(!RefusesAreaSpell(true, false, false));  // a single-target or self spell still goes
        CHECK(!RefusesAreaSpell(true, true, true));    // the pet's own spell: the pet keeps its faction
        CHECK(!RefusesAreaSpell(false, true, false));  // a sane bot keeps its AoE
    }

    // Custom: Sunken Temple F-1b (R-1 BOT N4): a bot's pet or guardian never fights an insane teammate
    void TestMinionOnVictim()
    {
        CHECK(MinionOnVictim(false, true) == MinionMove::Keep);   // on the boss: nothing to do
        CHECK(MinionOnVictim(false, false) == MinionMove::Keep);
        CHECK(MinionOnVictim(true, true) == MinionMove::Switch);  // on the insane human: back to the bot's target
        CHECK(MinionOnVictim(true, false) == MinionMove::Stop);   // the bot has none it may take: stop
    }
}

int main()
{
    TestInsaneTeammateIsNoTarget();
    TestOtherRulesDecide();
    TestInsaneBot();
    TestNoAreaSpells();
    TestMinionOnVictim();
    return Report("insane_teammate_rules_test");
}
