/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "ControlBreakUtils.h"
#include "ControlBreakRules.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "Unit.h"
#include <algorithm>
#include <atomic>

namespace ai::control
{

namespace
{
    // Custom: mod-boss-mechanics hook (Sunken Temple R-ST2 B) - see SetKeepControlHook
    std::atomic<KeepControlHook> sKeepControlHook{ nullptr };

    bool Matches(AuraApplication const* app, std::initializer_list<AuraType> types, uint64 mechanicMask)
    {
        Aura const* aura = app->GetBase();
        SpellInfo const* info = aura->GetSpellInfo();
        if (info->Mechanic && (mechanicMask & (1ULL << info->Mechanic)))
            return true;

        for (uint8 i = 0; i < MAX_SPELL_EFFECTS; ++i)
        {
            if (!app->HasEffect(i))
                continue;

            if (info->Effects[i].Effect && info->Effects[i].Mechanic &&
                (mechanicMask & (1ULL << info->Effects[i].Mechanic)))
                return true;

            AuraEffect const* effect = aura->GetEffect(i);
            if (effect && std::find(types.begin(), types.end(), effect->GetAuraType()) != types.end())
                return true;
        }

        return false;
    }
}

void SetKeepControlHook(KeepControlHook hook) { sKeepControlHook.store(hook, std::memory_order_relaxed); }

bool IsKeptControl(Unit const* unit, uint32 auraId)
{
    KeepControlHook const hook = sKeepControlHook.load(std::memory_order_relaxed);
    return hook && unit && hook(unit, auraId);
}

bool HasBreakableControl(Unit const* unit, std::initializer_list<AuraType> types, uint64 mechanicMask)
{
    if (!unit)
        return false;

    bool matched = false;
    bool kept = false;
    for (auto const& [id, app] : unit->GetAppliedAuras())
    {
        if (!Matches(app, types, mechanicMask))
            continue;

        matched = true;
        if (IsKeptControl(unit, id))
        {
            kept = true;
            break;
        }
    }

    return BreakWanted(matched, kept);
}

}  // namespace ai::control
