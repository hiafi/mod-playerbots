/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_COMPANIONMGR_H
#define PLAYERBOTS_COMPANIONMGR_H

// Custom: bot companions (docs/companions.md). A companion is a persistent bot that belongs to a player guild: a row in
// playerbots_companion, on the shared companion account. Off the random bot accounts it drops out of everything that
// randomizes, regears, teleports or wipes random bots.
//
// There is no stored "parked" state: a companion is active while it is a member of the guild in its row, so a kick from
// the guild window, a release and a disband all park it, and it can always be recruited back by name.
//
// Everything but IsCompanion runs on the world thread.

#include "Define.h"
#include "ObjectGuid.h"

#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>

class Guild;
class Player;

class CompanionMgr
{
public:
    static CompanionMgr& Instance()
    {
        static CompanionMgr instance;

        return instance;
    }

    // Startup, after the config
    void Load();

    // Any thread. True for parked companions too
    bool IsCompanion(ObjectGuid guid) const;
    bool IsCompanion(Player* bot) const;

    // The player commands; each returns the line to show the caller
    std::string Recruit(Player* caller, ObjectGuid targetGuid);
    std::string Create(Player* caller, uint8 cls, uint8 race, uint8 gender, std::string const& name);
    std::string Login(Player* caller, ObjectGuid guid);
    std::string LoginAll(Player* caller);
    std::string Logout(Player* caller, ObjectGuid guid);
    std::string LogoutAll(Player* caller);
    std::string Release(Player* caller, ObjectGuid guid);
    std::vector<std::string> List(Player* caller) const;

    // A bot finished logging in: a companion made from scratch gets its level, spells and gear once
    void OnBotLogin(Player* bot);
    // A companion that leaves its guild while online logs out
    void OnGuildMemberRemoved(Player* player);
    // Logs the companion out of whichever player's bots it is in; false when it is not in any
    static bool LogoutFromMaster(ObjectGuid guid);

private:
    struct Companion
    {
        uint32 GuildId = 0;
        uint32 RecruiterGuid = 0;
        uint8 StartLevel = 0;  // level still to be given at the first login, 0 once done
    };

    CompanionMgr() = default;
    ~CompanionMgr() = default;

    CompanionMgr(CompanionMgr const&) = delete;
    CompanionMgr& operator=(CompanionMgr const&) = delete;
    CompanionMgr(CompanionMgr&&) = delete;
    CompanionMgr& operator=(CompanionMgr&&) = delete;

    bool Find(ObjectGuid guid, Companion& companion) const;
    void Store(ObjectGuid guid, Companion const& companion);
    // The active companions of a guild, by name
    std::vector<ObjectGuid> GetActive(uint32 guildId) const;
    bool IsActiveIn(ObjectGuid guid, uint32 guildId) const;

    // Creates the companion account the first time it is needed; 0 on failure
    uint32 EnsureAccount();
    // Checks shared by recruit and create; empty when the caller's guild can take one more
    std::string CheckCanAdd(Player* caller) const;
    std::string RecruitRandomBot(Player* caller, Guild* guild, Player* bot);
    std::string BringBack(Player* caller, Guild* guild, ObjectGuid guid, Companion companion);

    mutable std::shared_mutex _lock;
    std::unordered_map<ObjectGuid::LowType, Companion> _companions;
    uint32 _accountId = 0;
};

#endif
