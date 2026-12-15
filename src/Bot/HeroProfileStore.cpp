/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Custom: Classless Hero HC10, see HeroProfileStore.h

#include "HeroProfileStore.h"

#include "DatabaseEnv.h"
#include "Field.h"
#include "HeroProfileRules.h"
#include "Log.h"
#include "PlayerbotsDatabase.h"
#include "QueryResult.h"  // Required due to a poor implementation by AC
#include "Timer.h"

#include <mutex>

void HeroProfileStore::Load()
{
    uint32 const oldMSTime = getMSTime();
    std::unordered_map<uint32, uint8> profiles;

    PlayerbotsDatabasePreparedStatement* stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_HERO_PROFILES);
    if (PreparedQueryResult result = PlayerbotsDatabase.Query(stmt))
    {
        do
        {
            Field* fields = result->Fetch();
            uint32 const guid = fields[0].Get<uint32>();
            uint8 const profileClass = fields[1].Get<uint8>();

            if (!ai::hero_profile::IsValidProfileClass(profileClass))
            {
                LOG_ERROR("playerbots", "playerbots_hero_profile: guid {} has profile class {}, not a stock playable "
                    "class; skipped", guid, profileClass);
                continue;
            }

            profiles[guid] = profileClass;
        } while (result->NextRow());
    }

    std::size_t const count = profiles.size();
    {
        std::unique_lock<std::shared_mutex> guard(_lock);
        _profiles = std::move(profiles);
    }

    LOG_INFO("server.loading", ">> Loaded {} Hero bot profiles in {} ms", count, GetMSTimeDiffToNow(oldMSTime));
}

uint8 HeroProfileStore::Get(uint32 guid) const
{
    std::shared_lock<std::shared_mutex> guard(_lock);
    auto const itr = _profiles.find(guid);
    return itr == _profiles.end() ? 0 : itr->second;
}

bool HeroProfileStore::SetInMemory(uint32 guid, uint8 profileClass)
{
    if (!ai::hero_profile::IsValidProfileClass(profileClass))
    {
        LOG_ERROR("playerbots", "HeroProfileStore: refused profile class {} for guid {}", profileClass, guid);
        return false;
    }

    std::unique_lock<std::shared_mutex> guard(_lock);
    _profiles[guid] = profileClass;
    return true;
}

void HeroProfileStore::Set(uint32 guid, uint8 profileClass)
{
    if (!SetInMemory(guid, profileClass))
        return;

    PlayerbotsDatabasePreparedStatement* stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_REP_HERO_PROFILE);
    stmt->SetData(0, guid);
    stmt->SetData(1, profileClass);
    PlayerbotsDatabase.Execute(stmt);
}

void HeroProfileStore::SetMemoryOnly(uint32 guid, uint8 profileClass) { SetInMemory(guid, profileClass); }

void HeroProfileStore::Remove(uint32 guid)
{
    {
        std::unique_lock<std::shared_mutex> guard(_lock);
        _profiles.erase(guid);
    }

    PlayerbotsDatabasePreparedStatement* stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_DEL_HERO_PROFILE);
    stmt->SetData(0, guid);
    PlayerbotsDatabase.Execute(stmt);
}
