/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "SpellCastStamps.h"
#include "Timer.h"

namespace ai::spell
{

void SpellCastStamps::Stamp(uint32 spellId, uint32 nowMs)
{
    if (!spellId)
        return;

    Slot* target = &_slots[0];
    for (Slot& slot : _slots)
    {
        if (slot.SpellId == spellId)
        {
            slot.StampMs = nowMs;
            return;
        }

        // an unused slot first, else the oldest stamp
        if (target->SpellId &&
            (!slot.SpellId || getMSTimeDiff(slot.StampMs, nowMs) > getMSTimeDiff(target->StampMs, nowMs)))
            target = &slot;
    }

    *target = Slot{spellId, nowMs};
}

double SpellCastStamps::MsSince(uint32 spellId, uint32 nowMs) const
{
    if (!spellId)
        return NEVER;

    for (Slot const& slot : _slots)
    {
        if (slot.SpellId == spellId)
            return getMSTimeDiff(slot.StampMs, nowMs);
    }

    return NEVER;
}

double CooldownEnds::ReadyForMs(uint32 spellId, std::optional<TimePoint> liveEnd, TimePoint now)
{
    if (!spellId)
        return NEVER;

    auto const msSince = [now](TimePoint end) -> double
    {
        return end >= now ? 0.0 : double(std::chrono::duration_cast<std::chrono::milliseconds>(now - end).count());
    };

    Slot* found = nullptr;
    Slot* target = &_slots[0];
    for (Slot& slot : _slots)
    {
        if (slot.SpellId == spellId)
        {
            found = &slot;
            break;
        }

        // an unused slot first, else the earliest end
        if (target->SpellId && (!slot.SpellId || slot.End < target->End))
            target = &slot;
    }

    if (liveEnd)
    {
        if (found)
            found->End = *liveEnd;
        else
            *target = Slot{spellId, *liveEnd};

        return msSince(*liveEnd);
    }

    if (!found)
        return NEVER;

    if (found->End > now)
        found->End = now;

    return msSince(found->End);
}

}  // namespace ai::spell
