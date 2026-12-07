/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SPELLCASTSTAMPS_H
#define PLAYERBOTS_SPELLCASTSTAMPS_H

#include "Common.h"
#include <array>
#include <chrono>
#include <limits>
#include <optional>

namespace ai::spell
{

// When the bot last started a cast of each spell, stamped by PlayerbotAI::CastSpell once the cast was accepted. A
// fixed table, one slot per spell id: a repeat cast overwrites its own slot, a new spell replaces the oldest stamp, so
// casting something else in between never clears a stamp unless more than CAPACITY other spells were cast since.
// Written and read on the bot's map thread. Independent of "last spell cast".
class SpellCastStamps
{
public:
    static constexpr uint8 CAPACITY = 16;
    // What MsSince returns for a spell with no stamp: longer ago than any comparison against it.
    static constexpr double NEVER = std::numeric_limits<double>::infinity();

    // `nowMs` is getMSTime(), the clock mod-dpssim drives (GameTime and time() stay on the real clock in the sim).
    void Stamp(uint32 spellId, uint32 nowMs);

    // Ms since the last Stamp of `spellId`, or NEVER.
    double MsSince(uint32 spellId, uint32 nowMs) const;

private:
    struct Slot
    {
        uint32 SpellId = 0;  // 0: unused
        uint32 StampMs = 0;
    };

    std::array<Slot, CAPACITY> _slots;
};

// The end of each spell's own cooldown as last seen, for ready_for(). SpellHistory erases an expired entry on the
// owner's next update, so how long a spell has been ready is only known from an end seen while its cooldown ran. A
// fixed table like SpellCastStamps: a new spell replaces the slot with the earliest end. Written and read on the bot's
// map thread.
class CooldownEnds
{
public:
    using TimePoint = std::chrono::system_clock::time_point;  // SpellHistory::Clock
    static constexpr uint8 CAPACITY = 16;
    static constexpr double NEVER = std::numeric_limits<double>::infinity();

    // Ms the spell has been off its own cooldown at `now` (GameTime::GetSystemTime, SpellHistory's clock).
    // `liveEnd` is the end of the spell's own SpellHistory entry, nullopt when it has none. With an entry: 0 while it
    // runs, else ms since its end; the end is remembered. Without one: ms since the remembered end; an end still ahead
    // (a cut or reset ended the cooldown early) is moved to `now`; NEVER when no end was seen (never cast, or evicted).
    double ReadyForMs(uint32 spellId, std::optional<TimePoint> liveEnd, TimePoint now);

private:
    struct Slot
    {
        uint32 SpellId = 0;  // 0: unused
        TimePoint End{};
    };

    std::array<Slot, CAPACITY> _slots;
};

}  // namespace ai::spell

#endif
