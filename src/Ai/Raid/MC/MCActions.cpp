/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "MCActions.h"
#include "Playerbots.h"
#include <algorithm>

bool McMoveFromLavaAction::Execute(Event /*event*/)
{
    // Escape to the nearest raid member on dry ground: raids fight on the
    // rock shelves, so a dry teammate marks the closest safe floor.
    Unit* dryTarget = nullptr;
    float bestDist = 100.0f;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->GetSource();
            if (!member || member == bot || !member->IsAlive() || member->GetMapId() != bot->GetMapId())
                continue;

            if (member->GetLiquidData().Flags & MAP_LIQUID_TYPE_MAGMA)
                continue;

            float dist = bot->GetDistance(member);
            if (dist < bestDist)
            {
                bestDist = dist;
                dryTarget = member;
            }
        }
    }

    // No dry raid member in range: stay put and let the in-lava trigger fire
    // again — any other destination (the current target included) can path
    // straight back into the pool.
    if (!dryTarget)
        return false;

    bot->CastStop();

    if (!MoveTo(dryTarget->GetMapId(), dryTarget->GetPositionX(), dryTarget->GetPositionY(),
                dryTarget->GetPositionZ(), false, false, false, true, MovementPriority::MOVEMENT_FORCED))
        return false;

    // Hold the AI so rotation/facing actions can't interrupt the escape spline
    // mid-lava. Capped at 2s on purpose: the in-lava trigger refires and
    // re-issues the escape while the bot is still swimming.
    constexpr uint32 MAX_ESCAPE_HOLD_MS = 2000;
    constexpr float MIN_ESCAPE_SPEED = 0.1f;

    float const speed = bot->GetSpeed(MOVE_RUN);
    if (speed > MIN_ESCAPE_SPEED)
        botAI->SetNextCheckDelay(
            std::min(MAX_ESCAPE_HOLD_MS, uint32(IN_MILLISECONDS * bot->GetDistance(dryTarget) / speed)));

    return true;
}
