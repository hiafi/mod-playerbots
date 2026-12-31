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
// Gear: on its own a companion takes and wears weapons and armor up to Playerbots.CompanionSelfGearItemLevel. A better
// item needs a player to give it (master loot, a trade, the "e [item]" command), which marks that one item in
// playerbots_companion_item.
//
// Teams: named lists of companions that the whole guild shares. A released companion keeps its place, hidden until it
// is back.
//
// Everything but IsCompanion and the gear functions runs on the world thread.

#include "Define.h"
#include "ObjectGuid.h"

#include <functional>
#include <map>
#include <set>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>

class Guild;
class Item;
class Player;
struct ItemTemplate;

enum class CompanionRole : uint8
{
    Unknown = 0,
    Tank = 1,
    Healer = 2,
    Damage = 3
};

enum class CompanionStatus : uint8
{
    Offline = 0,
    WithCaller = 1,
    WithOther = 2,  // with another player, or online without a master
    InGroup = 3     // with the caller and in its group
};

struct CompanionGear
{
    uint8 Slot = 0;
    uint32 Entry = 0;
    uint32 Enchant = 0;
    int32 RandomProperty = 0;
};

// One line of the roster window
struct CompanionInfo
{
    static constexpr uint8 SPEC_UNKNOWN = 255;

    ObjectGuid Guid;
    std::string Name;
    uint8 Class = 0;
    uint8 Race = 0;
    uint8 Gender = 0;
    uint8 Level = 0;
    uint8 SpecTab = SPEC_UNKNOWN;
    CompanionRole Role = CompanionRole::Unknown;
    CompanionStatus Status = CompanionStatus::Offline;
    bool CanRelease = false;
    std::string MasterName;
    std::vector<CompanionGear> Gear;
};

struct CompanionTeam
{
    uint32 Id = 0;
    std::string Name;
    std::vector<ObjectGuid> Members;
};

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

    // Someone at the keyboard, self bots included
    static bool IsPerson(Player* player);

    // Gear; any thread. An item this companion must not take on its own (rolls, vendors, quest choices)
    bool IsAboveSelfGearCap(Player* bot, ItemTemplate const* proto) const;
    // An item it owns but must not equip: above the cap and not given by a player
    bool IsEquipBlocked(Player* bot, Item* item) const;
    // A player gave it this item. Does nothing for other bots and for items under the cap
    void MarkAssigned(Player* bot, Item* item);
    // An item entered its bags: marks it when a player master looted or traded it over
    void OnItemStored(Player* bot, Item* item);
    void OnItemMoved(Player* bot, Item* item);

    // The player commands; each returns the line to show the caller
    std::string Recruit(Player* caller, ObjectGuid targetGuid);
    std::string Create(Player* caller, uint8 cls, uint8 race, uint8 gender, std::string const& name);
    std::string Login(Player* caller, ObjectGuid guid);
    std::string LoginAll(Player* caller);
    std::string Logout(Player* caller, ObjectGuid guid);
    std::string LogoutAll(Player* caller);
    std::string Release(Player* caller, ObjectGuid guid);
    std::vector<std::string> List(Player* caller) const;

    // The active companions of the caller's guild with what they wear, live when online and from the database when not.
    // The callback runs later on the world thread, and not at all when the caller has left by then
    using RosterCallback = std::function<void(Player*, std::vector<CompanionInfo> const&)>;
    void RequestRoster(Player* caller, RosterCallback callback);

    std::vector<CompanionTeam> GetTeams(Player* caller) const;
    std::string CreateTeam(Player* caller, std::string const& name);
    std::string RenameTeam(Player* caller, uint32 teamId, std::string const& name);
    std::string DeleteTeam(Player* caller, uint32 teamId);
    std::string AddToTeam(Player* caller, uint32 teamId, ObjectGuid guid);
    std::string RemoveFromTeam(Player* caller, uint32 teamId, ObjectGuid guid);
    // Logs in the members that are offline and groups the ones that are already with the caller
    std::string CallTeam(Player* caller, uint32 teamId);
    std::string DismissTeam(Player* caller, uint32 teamId);
    void OnGuildDisband(uint32 guildId);

    // Remembers the spec and role a companion has right now, for the roster while it is offline
    void SaveSpec(Player* bot);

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
        uint8 SpecTab = CompanionInfo::SPEC_UNKNOWN;
        CompanionRole Role = CompanionRole::Unknown;
    };

    struct Team
    {
        uint32 GuildId = 0;
        std::string Name;
        std::set<ObjectGuid::LowType> Members;
    };

    struct AssignedItem
    {
        ObjectGuid::LowType OwnerGuid = 0;
        uint32 Entry = 0;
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
    // The caller's guild's team with this id, or nullptr
    Team* FindTeam(Player* caller, uint32 teamId);
    // Empty when the name is fine for a team of the guild; ignoreId is the team being renamed
    std::string CheckTeamName(uint32 guildId, std::string const& name, uint32 ignoreId) const;
    void StoreTeam(uint32 teamId, Team const& team);
    void EraseTeam(uint32 teamId);
    using GearByOwner = std::unordered_map<ObjectGuid::LowType, std::vector<CompanionGear>>;
    std::vector<CompanionInfo> BuildRoster(Player* caller, GearByOwner const& offlineGear) const;
    // Forgets marks on items the companion no longer has
    void PruneAssigned(Player* bot);
    std::string BringBack(Player* caller, Guild* guild, ObjectGuid guid, Companion companion);

    mutable std::shared_mutex _lock;
    std::unordered_map<ObjectGuid::LowType, Companion> _companions;
    std::unordered_map<ObjectGuid::LowType, AssignedItem> _assignedItems;  // by item guid
    std::map<uint32, Team> _teams;  // world thread only, like everything that uses it
    uint32 _accountId = 0;
};

#endif
