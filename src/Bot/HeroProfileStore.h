/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_HEROPROFILESTORE_H
#define PLAYERBOTS_HEROPROFILESTORE_H

// Custom: Classless Hero HC10. The profile class of each Hero (class 10) bot: the stock class whose AI, gear, talents
// and role it plays. Persisted in playerbots_hero_profile and held in memory for every reader (map threads, offline
// lookups such as the addclass cache). Only the Classless realm fills it; on a realm without Heroes it stays empty.

#include "Define.h"

#include <shared_mutex>
#include <unordered_map>

class HeroProfileStore
{
public:
    static HeroProfileStore& Instance()
    {
        static HeroProfileStore instance;

        return instance;
    }

    // Startup, world thread: loads every row, skipping (and logging) any that is not a stock playable class
    void Load();

    // The stored profile class, 0 when the guid has none
    uint8 Get(uint32 guid) const;
    bool Has(uint32 guid) const { return Get(guid) != 0; }

    // Stores the profile in memory and writes it to the database (async)
    void Set(uint32 guid, uint8 profileClass);
    // Stores the profile in memory only (sims: their actors never write the shared playerbots database)
    void SetMemoryOnly(uint32 guid, uint8 profileClass);
    // Drops the profile from memory and the database (async)
    void Remove(uint32 guid);

private:
    HeroProfileStore() = default;
    ~HeroProfileStore() = default;

    HeroProfileStore(HeroProfileStore const&) = delete;
    HeroProfileStore& operator=(HeroProfileStore const&) = delete;
    HeroProfileStore(HeroProfileStore&&) = delete;
    HeroProfileStore& operator=(HeroProfileStore&&) = delete;

    bool SetInMemory(uint32 guid, uint8 profileClass);

    mutable std::shared_mutex _lock;
    std::unordered_map<uint32, uint8> _profiles;
};

#endif
