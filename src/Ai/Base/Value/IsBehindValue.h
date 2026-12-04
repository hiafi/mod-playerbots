/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ISBEHINDVALUE_H
#define PLAYERBOTS_ISBEHINDVALUE_H

#include "NamedObjectContext.h"
#include "ObjectGuid.h"
#include "Value.h"

#include <utility>

class PlayerbotAI;

class IsBehindValue : public BoolCalculatedValue, public Qualified
{
public:
    IsBehindValue(PlayerbotAI* botAI) : BoolCalculatedValue(botAI) {}

    bool Calculate() override;
};

// The target and the time (getMSTime) at which "set behind" found no point on the navmesh behind or beside it. While
// the entry is fresh, "is not behind target" stays quiet for that target so the bot does not retry every tick.
constexpr uint32 SET_BEHIND_GIVE_UP_MS = 10000;
using SetBehindGiveUp = std::pair<ObjectGuid, uint32>;

class SetBehindGiveUpValue : public ManualSetValue<SetBehindGiveUp&>
{
public:
    SetBehindGiveUpValue(PlayerbotAI* botAI, std::string const name = "set behind give up")
        : ManualSetValue<SetBehindGiveUp&>(botAI, data, name)
    {
    }

private:
    SetBehindGiveUp data = {ObjectGuid::Empty, 0};
};

#endif
