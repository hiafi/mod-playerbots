/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ZGHELPERS_H
#define PLAYERBOTS_ZGHELPERS_H

#include "Define.h"

namespace ZulGurubHelpers
{
constexpr uint32 ZG_MAP_ID = 309;

enum class ZulGurubSpells : uint32
{
    // Hakkar
    SPELL_POISONOUS_BLOOD = 24321,
    // Custom: the Zul'Gurub rework's Poisonous Blood (mod-dungeon-bosses ZgHakkar::kPoisonousBloodCopy, Df-28). A
    // pool's poison that Blood Siphon reads like the stock one.
    SPELL_POISONOUS_BLOOD_REWORK = 216195,
};

// Custom: every Poisonous Blood the bots keep on during Hakkar (the stock spell and the rework's copy).
inline constexpr ZulGurubSpells POISONOUS_BLOOD_SPELLS[] = {ZulGurubSpells::SPELL_POISONOUS_BLOOD,
                                                            ZulGurubSpells::SPELL_POISONOUS_BLOOD_REWORK};
}  // namespace ZulGurubHelpers

#endif
