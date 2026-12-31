/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "CompanionMgr.h"

#include "AccountMgr.h"
#include "AiFactory.h"
#include "ArenaTeam.h"
#include "ArenaTeamMgr.h"
#include "CharacterCache.h"
#include "Creature.h"
#include "DatabaseEnv.h"
#include "GameObject.h"
#include "Group.h"
#include "Guild.h"
#include "GuildMgr.h"
#include "HunterMechanics.h"
#include "Log.h"
#include "LootMgr.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotFactory.h"
#include "PlayerbotMgr.h"
#include "PlayerbotOperations.h"
#include "PlayerbotWorldThreadProcessor.h"
#include "Playerbots.h"
#include "PlayerbotsDatabase.h"
#include "QueryResult.h"
#include "Random.h"
#include "RandomPlayerbotFactory.h"
#include "RandomPlayerbotMgr.h"
#include "StringFormat.h"
#include "Timer.h"
#include "Util.h"
#include "WorldSession.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace
{
    // Must not start with a random bot account prefix ("rndbot", "rndcl"): the bot wipe and the pool pick by prefix
    constexpr char const* COMPANION_ACCOUNT = "COMPANIONS";

    // A companion made from scratch starts in plain gear, and never above this whatever the cap is set to
    constexpr uint32 START_GEAR_ITEM_LEVEL = 60;
    constexpr uint32 START_GEAR_QUALITY = ITEM_QUALITY_UNCOMMON;

    constexpr std::size_t MAX_TEAMS_PER_GUILD = 12;
    constexpr std::size_t MAX_TEAM_NAME_LETTERS = 24;
    constexpr std::size_t MAX_BUSY_NAMES = 5;

    uint32 PlainGearItemLevel()
    {
        uint32 const cap = sPlayerbotAIConfig.CompanionSelfGearItemLevel;
        return cap ? std::min(cap, START_GEAR_ITEM_LEVEL) : START_GEAR_ITEM_LEVEL;
    }

    // Weapons, armor and tier tokens above the item level; 0 = no limit
    bool IsGearAbove(ItemTemplate const* proto, uint32 itemLevel)
    {
        if (!itemLevel || !proto || proto->ItemLevel <= itemLevel)
            return false;

        // Tier tokens are epic junk
        if (proto->Class == ITEM_CLASS_MISC)
            return proto->SubClass == ITEM_SUBCLASS_JUNK && proto->Quality == ITEM_QUALITY_EPIC;

        return (proto->Class == ITEM_CLASS_WEAPON || proto->Class == ITEM_CLASS_ARMOR) &&
               proto->InventoryType != INVTYPE_BODY && proto->InventoryType != INVTYPE_TABARD;
    }

    PlayerbotFactory PlainGearFactory(Player* bot, uint32 level)
    {
        return PlayerbotFactory(bot, level, START_GEAR_QUALITY,
                                PlayerbotFactory::CalcMixedGearScore(PlainGearItemLevel(), START_GEAR_QUALITY));
    }

    // True when it took something off
    bool DestroyEquippedAbove(Player* bot, uint32 itemLevel)
    {
        bool removed = false;
        for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
        {
            Item* item = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (item && IsGearAbove(item->GetTemplate(), itemLevel))
            {
                bot->DestroyItem(INVENTORY_SLOT_BAG_0, slot, true);
                removed = true;
            }
        }

        return removed;
    }

    // The item is one the looter can hand out of the loot window it has open, not something the bot looted, made or
    // was rewarded with in the meantime
    bool IsHandedOut(Player* looter, Player* bot, uint32 itemId)
    {
        ObjectGuid const lootGuid = looter->GetLootGUID();
        Loot const* loot = nullptr;
        if (lootGuid.IsCreatureOrVehicle())
        {
            if (Creature* creature = ObjectAccessor::GetCreature(*looter, lootGuid))
                loot = &creature->loot;
        }
        else if (lootGuid.IsGameObject())
        {
            if (GameObject* go = ObjectAccessor::GetGameObject(*looter, lootGuid))
                loot = &go->loot;
        }

        if (!loot)
            return false;

        // With the same window open the bot can only take items under the threshold itself
        bool const sameWindow = bot->GetLootGUID() == lootGuid;
        auto const matches = [&](LootItem const& item)
        { return item.itemid == itemId && !item.is_looted && !(sameWindow && item.is_underthreshold); };

        return std::any_of(loot->items.begin(), loot->items.end(), matches) ||
               std::any_of(loot->quest_items.begin(), loot->quest_items.end(), matches);
    }

    std::string NameOf(ObjectGuid guid)
    {
        std::string name;
        if (!sCharacterCache->GetCharacterNameByGuid(guid, name))
            name = "That character";

        return name;
    }

    Player* MasterOf(Player* bot)
    {
        PlayerbotAI* botAI = bot ? GET_PLAYERBOT_AI(bot) : nullptr;
        return botAI ? botAI->GetMaster() : nullptr;
    }

    CompanionRole RoleOf(Player* bot)
    {
        if (PlayerbotAI::IsTank(bot, true))
            return CompanionRole::Tank;

        return PlayerbotAI::IsHeal(bot, true) ? CompanionRole::Healer : CompanionRole::Damage;
    }

    bool IsGearSlot(uint8 slot)
    {
        return slot < EQUIPMENT_SLOT_END && slot != EQUIPMENT_SLOT_BODY && slot != EQUIPMENT_SLOT_TABARD;
    }

    // Bot arena teams are part of the random pool. A team it leads passes to another member, or ends without one
    void LeaveArenaTeams(Player* bot)
    {
        ObjectGuid const guid = bot->GetGUID();
        for (uint8 slot = 0; slot < MAX_ARENA_SLOT; ++slot)
        {
            ArenaTeam* team = sArenaTeamMgr->GetArenaTeamById(bot->GetArenaTeamId(slot));
            if (!team)
                continue;

            if (team->GetCaptain() == guid)
            {
                ObjectGuid newCaptain;
                for (auto itr = team->m_membersBegin(); itr != team->m_membersEnd(); ++itr)
                {
                    if (itr->Guid != guid)
                        newCaptain = itr->Guid;
                }

                if (!newCaptain)
                {
                    team->Disband(nullptr);
                    delete team;
                    continue;
                }

                team->SetCaptain(newCaptain);
            }

            team->DelMember(guid, true);
        }
    }

    // Logs out a companion that has no guild or no master; queued because the caller still uses the player
    class CompanionLogoutOperation : public PlayerbotOperation
    {
    public:
        explicit CompanionLogoutOperation(ObjectGuid guid) : _guid(guid) {}

        bool Execute() override { return CompanionMgr::LogoutFromMaster(_guid); }

        ObjectGuid GetBotGuid() const override { return _guid; }
        uint32 GetPriority() const override { return 50; }
        std::string GetName() const override { return "CompanionLogout"; }

        bool IsValid() const override
        {
            Player* bot = ObjectAccessor::FindConnectedPlayer(_guid);
            return bot && (!bot->GetGuildId() || !MasterOf(bot));
        }

    private:
        ObjectGuid _guid;
    };

    // Builds and hands over a roster on the world thread
    class CompanionRosterOperation : public PlayerbotOperation
    {
    public:
        explicit CompanionRosterOperation(std::function<void()> build) : _build(std::move(build)) {}

        bool Execute() override
        {
            _build();
            return true;
        }

        uint32 GetPriority() const override { return 50; }
        std::string GetName() const override { return "CompanionRoster"; }

    private:
        std::function<void()> _build;
    };
}

void CompanionMgr::Load()
{
    uint32 const oldMSTime = getMSTime();
    std::unordered_map<ObjectGuid::LowType, Companion> companions;

    PlayerbotsDatabasePreparedStatement* stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_COMPANIONS);
    if (PreparedQueryResult result = PlayerbotsDatabase.Query(stmt))
    {
        do
        {
            Field* fields = result->Fetch();
            Companion companion;
            companion.GuildId = fields[1].Get<uint32>();
            companion.RecruiterGuid = fields[2].Get<uint32>();
            companion.StartLevel = fields[3].Get<uint8>();
            companion.SpecTab = fields[4].Get<uint8>();
            companion.Role = static_cast<CompanionRole>(fields[5].Get<uint8>());
            companions[fields[0].Get<uint32>()] = companion;
        } while (result->NextRow());
    }

    std::unordered_map<ObjectGuid::LowType, AssignedItem> items;
    stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_COMPANION_ITEMS);
    if (PreparedQueryResult result = PlayerbotsDatabase.Query(stmt))
    {
        do
        {
            Field* fields = result->Fetch();
            items[fields[0].Get<uint32>()] = {fields[1].Get<uint32>(), fields[2].Get<uint32>()};
        } while (result->NextRow());
    }

    _teams.clear();
    stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_COMPANION_TEAMS);
    if (PreparedQueryResult result = PlayerbotsDatabase.Query(stmt))
    {
        do
        {
            Field* fields = result->Fetch();
            _teams[fields[0].Get<uint32>()] = {fields[1].Get<uint32>(), fields[2].Get<std::string>(), {}};
        } while (result->NextRow());
    }

    stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_SEL_COMPANION_TEAM_MEMBERS);
    if (PreparedQueryResult result = PlayerbotsDatabase.Query(stmt))
    {
        do
        {
            Field* fields = result->Fetch();
            auto const itr = _teams.find(fields[0].Get<uint32>());
            if (itr != _teams.end())
                itr->second.Members.insert(fields[1].Get<uint32>());
        } while (result->NextRow());
    }

    std::size_t const count = companions.size();
    uint32 const accountId = AccountMgr::GetId(COMPANION_ACCOUNT);
    {
        std::unique_lock<std::shared_mutex> guard(_lock);
        _companions = std::move(companions);
        _assignedItems = std::move(items);
        _accountId = accountId;
    }

    LOG_INFO("server.loading", ">> Loaded {} bot companions in {} ms", count, GetMSTimeDiffToNow(oldMSTime));
}

bool CompanionMgr::Find(ObjectGuid guid, Companion& companion) const
{
    // The account check keeps a stale row harmless when a deleted character's guid is used again
    uint32 const accountId = sCharacterCache->GetCharacterAccountIdByGuid(guid);

    std::shared_lock<std::shared_mutex> guard(_lock);
    if (!accountId || accountId != _accountId)
        return false;

    auto const itr = _companions.find(guid.GetCounter());
    if (itr == _companions.end())
        return false;

    companion = itr->second;
    return true;
}

bool CompanionMgr::IsCompanion(ObjectGuid guid) const
{
    Companion companion;
    return Find(guid, companion);
}

bool CompanionMgr::IsCompanion(Player* bot) const { return bot && IsCompanion(bot->GetGUID()); }

bool CompanionMgr::IsPerson(Player* player) { return IsRealPlayer(player) || (player && IsSelfBot(player)); }

bool CompanionMgr::IsAboveSelfGearCap(Player* bot, ItemTemplate const* proto) const
{
    return IsGearAbove(proto, sPlayerbotAIConfig.CompanionSelfGearItemLevel) && IsCompanion(bot);
}

bool CompanionMgr::IsEquipBlocked(Player* bot, Item* item) const
{
    if (!item || !IsAboveSelfGearCap(bot, item->GetTemplate()))
        return false;

    // The owner and entry checks keep a stale mark harmless when an item guid is used again
    std::shared_lock<std::shared_mutex> guard(_lock);
    auto const itr = _assignedItems.find(item->GetGUID().GetCounter());
    return itr == _assignedItems.end() || itr->second.OwnerGuid != bot->GetGUID().GetCounter() ||
           itr->second.Entry != item->GetEntry();
}

void CompanionMgr::MarkAssigned(Player* bot, Item* item)
{
    if (!IsEquipBlocked(bot, item))
        return;

    ObjectGuid::LowType const itemGuid = item->GetGUID().GetCounter();
    AssignedItem const assigned = {bot->GetGUID().GetCounter(), item->GetEntry()};
    {
        std::unique_lock<std::shared_mutex> guard(_lock);
        _assignedItems[itemGuid] = assigned;
    }

    PlayerbotsDatabasePreparedStatement* stmt =
        PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_REP_COMPANION_ITEM);
    stmt->SetData(0, itemGuid);
    stmt->SetData(1, assigned.OwnerGuid);
    stmt->SetData(2, assigned.Entry);
    PlayerbotsDatabase.Execute(stmt);
}

void CompanionMgr::OnItemStored(Player* bot, Item* item)
{
    if (!IsEquipBlocked(bot, item))
        return;

    Group* group = bot->GetGroup();
    if (!group || group->GetLootMethod() != MASTER_LOOT)
        return;

    Player* looter = ObjectAccessor::FindConnectedPlayer(group->GetMasterLooterGuid());
    if (IsPerson(looter) && IsHandedOut(looter, bot, item->GetEntry()))
        MarkAssigned(bot, item);
}

void CompanionMgr::OnItemMoved(Player* bot, Item* item)
{
    if (!IsEquipBlocked(bot, item))
        return;

    // Still set while the trade moves its items
    Player* trader = bot->GetTrader();
    if (IsPerson(trader))
        MarkAssigned(bot, item);
}

void CompanionMgr::PruneAssigned(Player* bot)
{
    std::vector<ObjectGuid::LowType> gone;
    {
        std::unique_lock<std::shared_mutex> guard(_lock);
        for (auto itr = _assignedItems.begin(); itr != _assignedItems.end();)
        {
            if (itr->second.OwnerGuid == bot->GetGUID().GetCounter() &&
                !bot->GetItemByGuid(ObjectGuid::Create<HighGuid::Item>(itr->first)))
            {
                gone.push_back(itr->first);
                itr = _assignedItems.erase(itr);
            }
            else
                ++itr;
        }
    }

    for (ObjectGuid::LowType itemGuid : gone)
    {
        PlayerbotsDatabasePreparedStatement* stmt =
            PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_DEL_COMPANION_ITEM);
        stmt->SetData(0, itemGuid);
        PlayerbotsDatabase.Execute(stmt);
    }
}

void CompanionMgr::Store(ObjectGuid guid, Companion const& companion)
{
    {
        std::unique_lock<std::shared_mutex> guard(_lock);
        _companions[guid.GetCounter()] = companion;
    }

    PlayerbotsDatabasePreparedStatement* stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_REP_COMPANION);
    stmt->SetData(0, guid.GetCounter());
    stmt->SetData(1, companion.GuildId);
    stmt->SetData(2, companion.RecruiterGuid);
    stmt->SetData(3, companion.StartLevel);
    stmt->SetData(4, companion.SpecTab);
    stmt->SetData(5, static_cast<uint8>(companion.Role));
    PlayerbotsDatabase.Execute(stmt);
}

bool CompanionMgr::IsActiveIn(ObjectGuid guid, uint32 guildId) const
{
    Companion companion;
    return guildId && Find(guid, companion) && companion.GuildId == guildId &&
           sCharacterCache->GetCharacterGuildIdByGuid(guid) == guildId;
}

std::vector<ObjectGuid> CompanionMgr::GetActive(uint32 guildId) const
{
    std::vector<ObjectGuid> guids;
    {
        std::shared_lock<std::shared_mutex> guard(_lock);
        for (auto const& [lowGuid, companion] : _companions)
        {
            if (companion.GuildId == guildId)
                guids.push_back(ObjectGuid::Create<HighGuid::Player>(lowGuid));
        }
    }

    std::erase_if(guids, [&](ObjectGuid guid) { return !IsActiveIn(guid, guildId); });
    std::sort(guids.begin(), guids.end(), [](ObjectGuid a, ObjectGuid b) { return NameOf(a) < NameOf(b); });
    return guids;
}

uint32 CompanionMgr::EnsureAccount()
{
    if (_accountId)
        return _accountId;

    uint32 accountId = AccountMgr::GetId(COMPANION_ACCOUNT);
    if (!accountId)
    {
        // Nobody logs in to this account, so nobody needs the password
        std::string password;
        for (uint8 i = 0; i < MAX_PASS_STR; ++i)
            password += char(urand('A', 'Z'));

        sAccountMgr->CreateAccount(COMPANION_ACCOUNT, password);

        // The insert is async. This wait happens once in the life of the login database
        for (uint8 tries = 0; tries < 100 && !accountId; ++tries)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            accountId = AccountMgr::GetId(COMPANION_ACCOUNT);
        }
    }

    if (!accountId)
        LOG_ERROR("playerbots", "Could not create the companion account {}", COMPANION_ACCOUNT);

    std::unique_lock<std::shared_mutex> guard(_lock);
    _accountId = accountId;
    return accountId;
}

std::string CompanionMgr::CheckCanAdd(Player* caller) const
{
    if (!sPlayerbotAIConfig.MaxCompanionsPerGuild)
        return "Companions are turned off on this server.";

    // A Hero bot needs a profile class row, which companions do not handle yet
    if (Hunter::IsClasslessRealm())
        return "Companions are not available on this realm yet.";

    if (!caller->GetGuildId())
        return "Companions belong to a guild. Join or make one first.";

    if (GetActive(caller->GetGuildId()).size() >= sPlayerbotAIConfig.MaxCompanionsPerGuild)
        return Acore::StringFormat("Your guild already has {} companions, the most it can have.",
                                   sPlayerbotAIConfig.MaxCompanionsPerGuild);

    return "";
}

std::string CompanionMgr::Recruit(Player* caller, ObjectGuid targetGuid)
{
    std::string const error = CheckCanAdd(caller);
    if (!error.empty())
        return error;

    Guild* guild = sGuildMgr->GetGuildById(caller->GetGuildId());
    if (!guild)
        return "Your guild was not found.";

    std::string const name = NameOf(targetGuid);
    if (Player::TeamIdForRace(caller->getRace()) != sCharacterCache->GetCharacterTeamByGuid(targetGuid))
        return Acore::StringFormat("{} is not on your faction.", name);

    Companion companion;
    if (Find(targetGuid, companion))
        return BringBack(caller, guild, targetGuid, companion);

    Player* bot = ObjectAccessor::FindPlayer(targetGuid);
    if (!bot || !GET_PLAYERBOT_AI(bot) || !sRandomPlayerbotMgr.IsRandomBot(bot) ||
        !sRandomPlayerbotMgr.GetPlayerBot(targetGuid))
        return Acore::StringFormat("{} can't be recruited: only a random bot that is online can.", name);

    return RecruitRandomBot(caller, guild, bot);
}

std::string CompanionMgr::RecruitRandomBot(Player* caller, Guild* guild, Player* bot)
{
    ObjectGuid const guid = bot->GetGUID();
    std::string const name = bot->GetName();

    if (!bot->IsAlive() || bot->IsInCombat())
        return Acore::StringFormat("{} is dead or in combat. Try again in a moment.", name);

    if (bot->IsBeingTeleported() || bot->IsInFlight() || bot->GetSession()->IsLoggingOut())
        return Acore::StringFormat("{} is on the move. Try again in a moment.", name);

    if (bot->GetMap()->Instanceable() || bot->InBattlegroundQueue())
        return Acore::StringFormat("{} is in a dungeon, a battleground or its queue. Try again later.", name);

    Player* master = MasterOf(bot);
    if (master && master != caller && IsRealPlayer(master))
        return Acore::StringFormat("{} is with {}.", name, master->GetName());

    if (Group* group = bot->GetGroup())
    {
        if (group->isLFGGroup())
            return Acore::StringFormat("{} is in a Dungeon Finder group. Try again later.", name);
    }

    uint32 const oldGuildId = bot->GetGuildId();
    Guild* oldGuild = oldGuildId != guild->GetId() ? sGuildMgr->GetGuildById(oldGuildId) : nullptr;
    // By the leader's account: PlayerbotGuildMgr's cache does not know a new guild for up to an hour
    if (oldGuild && !sPlayerbotAIConfig.IsInRandomAccountList(
                        sCharacterCache->GetCharacterAccountIdByGuid(oldGuild->GetLeaderGUID())))
        return Acore::StringFormat("{} is in another player's guild.", name);

    uint32 const accountId = EnsureAccount();
    if (!accountId)
        return "The companion account could not be created. See the server log.";

    if (oldGuildId != guild->GetId())
    {
        if (oldGuild)
            oldGuild->DeleteMember(guid, false, false, true);

        if (!guild->AddMember(guid))
            return Acore::StringFormat("{} could not join your guild.", name);
    }

    LeaveArenaTeams(bot);

    // It keeps its gear up to the cap. White and grey items can pass the factory's score limit. Saved by the logout
    uint32 const cap = sPlayerbotAIConfig.CompanionSelfGearItemLevel;
    if (DestroyEquippedAbove(bot, cap))
    {
        PlainGearFactory(bot, bot->GetLevel()).InitEquipment(true);
        DestroyEquippedAbove(bot, cap);
    }

    // Out of the pool first, so the pool does not log it back in. Its spec slot stays stored
    sRandomPlayerbotMgr.RemoveFromPool(guid.GetCounter());
    sRandomPlayerbotMgr.LogoutPlayerBot(guid);  // deletes bot

    // Before the account change: the row counts only once the account matches, so a crash in between loses nothing
    Companion companion;
    companion.GuildId = guild->GetId();
    companion.RecruiterGuid = caller->GetGUID().GetCounter();
    Store(guid, companion);

    // Direct, so that the pool refill can't still find the character on its old account. The logout save, queued just
    // above, does not write the account
    CharacterDatabase.DirectExecute("UPDATE characters SET account = {} WHERE guid = {}", accountId, guid.GetCounter());
    sCharacterCache->UpdateCharacterAccountId(guid, accountId);

    LOG_INFO("playerbots", "Companion {} (guid {}) recruited by {} for guild {}", name, guid.GetCounter(),
             caller->GetName(), guild->GetId());

    Login(caller, guid);
    return Acore::StringFormat("{} is now a companion of your guild.", name);
}

std::string CompanionMgr::BringBack(Player* caller, Guild* guild, ObjectGuid guid, Companion companion)
{
    std::string const name = NameOf(guid);
    uint32 const currentGuildId = sCharacterCache->GetCharacterGuildIdByGuid(guid);

    if (IsActiveIn(guid, guild->GetId()))
        return Acore::StringFormat("{} is already a companion of your guild.", name);

    if (currentGuildId && currentGuildId != guild->GetId())
        return Acore::StringFormat("{} is in another guild.", name);

    uint32 const callerGuid = caller->GetGUID().GetCounter();
    if (companion.GuildId != guild->GetId() && companion.RecruiterGuid != callerGuid)
        return Acore::StringFormat("{} was another guild's companion. Only its recruiter can bring it back.", name);

    LogoutFromMaster(guid);

    if (!currentGuildId && !guild->AddMember(guid))
        return Acore::StringFormat("{} could not join your guild.", name);

    companion.GuildId = guild->GetId();
    companion.RecruiterGuid = callerGuid;
    Store(guid, companion);

    Login(caller, guid);
    return Acore::StringFormat("{} is back in your guild.", name);
}

std::string CompanionMgr::Create(Player* caller, uint8 cls, uint8 race, uint8 gender, std::string const& givenName)
{
    std::string const error = CheckCanAdd(caller);
    if (!error.empty())
        return error;

    Guild* guild = sGuildMgr->GetGuildById(caller->GetGuildId());
    if (!guild)
        return "Your guild was not found.";

    if (Player::TeamIdForRace(race) != Player::TeamIdForRace(caller->getRace()))
        return "That race is not on your faction.";

    if (!RandomPlayerbotFactory::CanCreate(race, cls))
        return "That race can't be that class here.";

    std::string name = givenName;
    if (!normalizePlayerName(name) || ObjectMgr::CheckPlayerName(name, true) != CHAR_NAME_SUCCESS)
        return "That name is not allowed.";

    if (sCharacterCache->GetCharacterGuidByName(name))
        return Acore::StringFormat("The name {} is taken.", name);

    uint32 const accountId = EnsureAccount();
    if (!accountId)
        return "The companion account could not be created. See the server log.";

    WorldSession session(accountId, "", 0x0, nullptr, SEC_PLAYER, EXPANSION_WRATH_OF_THE_LICH_KING, time_t(0),
                         LOCALE_enUS, 0, false, false, 0);
    Player* bot = RandomPlayerbotFactory::CreateCharacter(&session, race, cls, gender, name);
    if (!bot)
        return "The character could not be created. See the server log.";

    // Stored first, and kept even if the guild refuses the character, so its maker can bring it in later
    ObjectGuid const guid = bot->GetGUID();
    Companion companion;
    companion.GuildId = guild->GetId();
    companion.RecruiterGuid = caller->GetGUID().GetCounter();
    companion.StartLevel = std::max(caller->GetLevel(), bot->GetLevel());
    Store(guid, companion);

    // Committed before it joins the guild, which reads the character back from the database
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    bot->SaveToDB(trans, true, false);
    CharacterDatabase.DirectCommitTransaction(trans);

    sCharacterCache->AddCharacterCacheEntry(guid, accountId, name, gender, race, cls, bot->GetLevel());

    bot->CleanupsBeforeDelete();
    delete bot;

    LOG_INFO("playerbots", "Companion {} (guid {}) created by {} for guild {}", name, guid.GetCounter(),
             caller->GetName(), companion.GuildId);

    if (!guild->AddMember(guid))
        return Acore::StringFormat("{} was created but could not join your guild. Try .companion recruit {}.", name,
                                   name);

    Login(caller, guid);
    return Acore::StringFormat("{} is now a companion of your guild. It starts far away: say \"summon\" to it.", name);
}

std::string CompanionMgr::Login(Player* caller, ObjectGuid guid)
{
    std::string const name = NameOf(guid);
    if (!IsActiveIn(guid, caller->GetGuildId()))
        return Acore::StringFormat("{} is not a companion of your guild.", name);

    PlayerbotMgr* mgr = GET_PLAYERBOT_MGR(caller);
    if (!mgr)
        return "You can't control bots yet.";

    if (Player* bot = ObjectAccessor::FindConnectedPlayer(guid))
    {
        Player* master = MasterOf(bot);
        if (master == caller)
            return Acore::StringFormat("{} is already with you.", name);

        return master ? Acore::StringFormat("{} is already out with {}.", name, master->GetName())
                      : Acore::StringFormat("{} is already online.", name);
    }

    // Tells the caller itself when they have too many bots out
    mgr->AddPlayerBot(guid, caller->GetSession()->GetAccountId());
    return Acore::StringFormat("Calling {}.", name);
}

std::string CompanionMgr::LoginAll(Player* caller)
{
    uint32 called = 0;
    uint32 busy = 0;
    for (ObjectGuid guid : GetActive(caller->GetGuildId()))
    {
        if (ObjectAccessor::FindConnectedPlayer(guid))
        {
            ++busy;
            continue;
        }

        Login(caller, guid);
        ++called;
    }

    return Acore::StringFormat("Calling {} companions. {} are already online.", called, busy);
}

std::string CompanionMgr::Logout(Player* caller, ObjectGuid guid)
{
    std::string const name = NameOf(guid);
    PlayerbotMgr* mgr = GET_PLAYERBOT_MGR(caller);
    if (!IsCompanion(guid) || !mgr || !mgr->GetPlayerBot(guid))
        return Acore::StringFormat("{} is not a companion that is out with you.", name);

    mgr->LogoutPlayerBot(guid);
    return Acore::StringFormat("{} logged out.", name);
}

std::string CompanionMgr::LogoutAll(Player* caller)
{
    PlayerbotMgr* mgr = GET_PLAYERBOT_MGR(caller);
    if (!mgr)
        return "You have no companions out.";

    std::vector<ObjectGuid> guids;
    for (auto itr = mgr->GetPlayerBotsBegin(); itr != mgr->GetPlayerBotsEnd(); ++itr)
    {
        if (IsCompanion(itr->first))
            guids.push_back(itr->first);
    }

    for (ObjectGuid guid : guids)
        mgr->LogoutPlayerBot(guid);

    return Acore::StringFormat("{} companions logged out.", guids.size());
}

std::string CompanionMgr::Release(Player* caller, ObjectGuid guid)
{
    std::string const name = NameOf(guid);
    Companion companion;
    Guild* guild = sGuildMgr->GetGuildById(caller->GetGuildId());
    if (!guild || !IsActiveIn(guid, guild->GetId()) || !Find(guid, companion))
        return Acore::StringFormat("{} is not a companion of your guild.", name);

    if (companion.RecruiterGuid != caller->GetGUID().GetCounter() && guild->GetLeaderGUID() != caller->GetGUID())
        return Acore::StringFormat("Only the guild master or whoever recruited {} can release it.", name);

    if (guild->GetLeaderGUID() == guid)
        return Acore::StringFormat("{} leads your guild. Pass the leadership on first.", name);

    if (Player* bot = ObjectAccessor::FindConnectedPlayer(guid))
    {
        if (bot->IsInCombat())
            return Acore::StringFormat("{} is in combat.", name);

        if (!LogoutFromMaster(guid))
            return Acore::StringFormat("{} is online and could not be logged out.", name);
    }

    guild->DeleteMember(guid);
    return Acore::StringFormat("{} left the guild and keeps everything it has. \".companion recruit {}\" brings it "
                               "back.", name, name);
}

std::vector<std::string> CompanionMgr::List(Player* caller) const
{
    std::vector<std::string> lines;
    std::vector<ObjectGuid> const guids = GetActive(caller->GetGuildId());
    if (guids.empty())
    {
        lines.push_back("Your guild has no companions.");
        return lines;
    }

    lines.push_back(Acore::StringFormat("Companions of your guild: {} of {}.", guids.size(),
                                        sPlayerbotAIConfig.MaxCompanionsPerGuild));
    for (ObjectGuid guid : guids)
    {
        CharacterCacheEntry const* entry = sCharacterCache->GetCharacterCacheByGuid(guid);
        if (!entry)
            continue;

        std::string status = "available";
        if (Player* bot = ObjectAccessor::FindConnectedPlayer(guid))
        {
            Player* master = MasterOf(bot);
            status = master ? Acore::StringFormat("with {}", master->GetName()) : "online";
        }

        ChrClassesEntry const* cls = sChrClassesStore.LookupEntry(entry->Class);
        lines.push_back(Acore::StringFormat("{}: level {} {}, {}", entry->Name, entry->Level,
                                            cls ? cls->name[LOCALE_enUS] : "?", status));
    }

    return lines;
}

void CompanionMgr::OnBotLogin(Player* bot)
{
    Companion companion;
    if (!Find(bot->GetGUID(), companion))
        return;

    // Released, or its master logged out, while this login was still loading
    if (!bot->GetGuildId() || !MasterOf(bot))
    {
        OnGuildMemberRemoved(bot);
        return;
    }

    // A former random bot may carry it (RandomBotFixedLevel)
    bot->RemovePlayerFlag(PLAYER_FLAGS_NO_XP_GAIN);

    PruneAssigned(bot);

    if (!companion.StartLevel)
    {
        SaveSpec(bot);
        return;
    }

    PlainGearFactory(bot, companion.StartLevel).Randomize(false);

    // White and grey items can pass the factory's score limit
    DestroyEquippedAbove(bot, PlainGearItemLevel());

    bot->SaveToDB(false, false);

    companion.StartLevel = 0;
    Store(bot->GetGUID(), companion);
    SaveSpec(bot);
}

void CompanionMgr::SaveSpec(Player* bot)
{
    Companion companion;
    // Before the first login is done its talents are not picked yet
    if (!bot || !Find(bot->GetGUID(), companion) || companion.StartLevel)
        return;

    uint8 const specTab = AiFactory::GetPlayerSpecTab(bot);
    CompanionRole const role = RoleOf(bot);
    if (companion.SpecTab == specTab && companion.Role == role)
        return;

    companion.SpecTab = specTab;
    companion.Role = role;
    Store(bot->GetGUID(), companion);
}

std::vector<CompanionInfo> CompanionMgr::BuildRoster(Player* caller, GearByOwner const& offlineGear) const
{
    std::vector<CompanionInfo> roster;
    Guild* guild = sGuildMgr->GetGuildById(caller->GetGuildId());
    if (!guild)
        return roster;

    for (ObjectGuid guid : GetActive(guild->GetId()))
    {
        Companion companion;
        CharacterCacheEntry const* entry = sCharacterCache->GetCharacterCacheByGuid(guid);
        if (!entry || !Find(guid, companion))
            continue;

        CompanionInfo& info = roster.emplace_back();
        info.Guid = guid;
        info.Name = entry->Name;
        info.Class = entry->Class;
        info.Race = entry->Race;
        info.Gender = entry->Sex;
        info.Level = entry->Level;
        info.SpecTab = companion.SpecTab;
        info.Role = companion.Role;
        info.CanRelease = companion.RecruiterGuid == caller->GetGUID().GetCounter() ||
                          guild->GetLeaderGUID() == caller->GetGUID();

        Player* bot = ObjectAccessor::FindConnectedPlayer(guid);
        if (!bot)
        {
            auto const itr = offlineGear.find(guid.GetCounter());
            if (itr != offlineGear.end())
                info.Gear = itr->second;

            continue;
        }

        info.Level = bot->GetLevel();
        if (!companion.StartLevel)
        {
            info.SpecTab = AiFactory::GetPlayerSpecTab(bot);
            info.Role = RoleOf(bot);
        }

        Player* master = MasterOf(bot);
        if (master != caller)
            info.Status = CompanionStatus::WithOther;
        else if (caller->GetGroup() && bot->GetGroup() == caller->GetGroup())
            info.Status = CompanionStatus::InGroup;
        else
            info.Status = CompanionStatus::WithCaller;

        if (master)
            info.MasterName = master->GetName();

        for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
        {
            Item* item = IsGearSlot(slot) ? bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot) : nullptr;
            if (item)
                info.Gear.push_back({slot, item->GetEntry(), item->GetEnchantmentId(PERM_ENCHANTMENT_SLOT),
                                     item->GetItemRandomPropertyId()});
        }
    }

    return roster;
}

void CompanionMgr::RequestRoster(Player* caller, RosterCallback callback)
{
    std::string guids;
    for (ObjectGuid guid : GetActive(caller->GetGuildId()))
    {
        if (!ObjectAccessor::FindConnectedPlayer(guid))
            guids += Acore::StringFormat("{}{}", guids.empty() ? "" : ",", guid.GetCounter());
    }

    if (guids.empty())
    {
        callback(caller, BuildRoster(caller, {}));
        return;
    }

    // The enchantments start with the permanent one's id
    QueryCallback query = CharacterDatabase.AsyncQuery(Acore::StringFormat(
        "SELECT ci.guid, ci.slot, ii.itemEntry, ii.randomPropertyId, ii.enchantments FROM character_inventory ci "
        "JOIN item_instance ii ON ii.guid = ci.item WHERE ci.guid IN ({}) AND ci.bag = 0 AND ci.slot < {}",
        guids, uint32(EQUIPMENT_SLOT_END)));

    // The session runs its callbacks on a map thread too, and the roster reads bots on every map
    ObjectGuid const callerGuid = caller->GetGUID();
    caller->GetSession()->GetQueryProcessor().AddCallback(query.WithCallback(
        [callerGuid, callback = std::move(callback)](QueryResult result)
        {
            GearByOwner gear;
            if (result)
            {
                do
                {
                    Field* fields = result->Fetch();
                    uint8 const slot = fields[1].Get<uint8>();
                    if (IsGearSlot(slot))
                        gear[fields[0].Get<uint32>()].push_back(
                            {slot, fields[2].Get<uint32>(),
                             uint32(std::strtoul(fields[4].Get<std::string>().c_str(), nullptr, 10)),
                             fields[3].Get<int32>()});
                } while (result->NextRow());
            }

            PlayerbotWorldThreadProcessor::instance().QueueOperation(std::make_unique<CompanionRosterOperation>(
                [callerGuid, callback, gear = std::move(gear)]
                {
                    if (Player* caller = ObjectAccessor::FindConnectedPlayer(callerGuid))
                        callback(caller, Instance().BuildRoster(caller, gear));
                }));
        }));
}

CompanionMgr::Team* CompanionMgr::FindTeam(Player* caller, uint32 teamId)
{
    auto const itr = _teams.find(teamId);
    return itr != _teams.end() && caller->GetGuildId() && itr->second.GuildId == caller->GetGuildId() ? &itr->second
                                                                                                      : nullptr;
}

std::vector<CompanionTeam> CompanionMgr::GetTeams(Player* caller) const
{
    std::vector<CompanionTeam> teams;
    if (!caller->GetGuildId())
        return teams;

    for (auto const& [teamId, team] : _teams)
    {
        if (team.GuildId != caller->GetGuildId())
            continue;

        CompanionTeam& entry = teams.emplace_back();
        entry.Id = teamId;
        entry.Name = team.Name;
        for (ObjectGuid::LowType lowGuid : team.Members)
        {
            ObjectGuid const guid = ObjectGuid::Create<HighGuid::Player>(lowGuid);
            if (IsActiveIn(guid, team.GuildId))
                entry.Members.push_back(guid);
        }
    }

    return teams;
}

std::string CompanionMgr::CheckTeamName(uint32 guildId, std::string const& name, uint32 ignoreId) const
{
    // 0 letters for broken UTF-8 as well
    std::string copy = name;
    std::size_t const letters = utf8length(copy);
    if (!letters || letters > MAX_TEAM_NAME_LETTERS)
        return Acore::StringFormat("A team name has 1 to {} letters.", MAX_TEAM_NAME_LETTERS);

    // "|" starts a color or link code in the client
    if (name.find('|') != std::string::npos)
        return "That team name is not allowed.";

    for (auto const& [teamId, team] : _teams)
    {
        if (team.GuildId == guildId && teamId != ignoreId && StringEqualI(team.Name, name))
            return Acore::StringFormat("Your guild already has a team called {}.", team.Name);
    }

    return "";
}

void CompanionMgr::StoreTeam(uint32 teamId, Team const& team)
{
    PlayerbotsDatabasePreparedStatement* stmt = PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_REP_COMPANION_TEAM);
    stmt->SetData(0, teamId);
    stmt->SetData(1, team.GuildId);
    stmt->SetData(2, team.Name);
    PlayerbotsDatabase.Execute(stmt);
}

void CompanionMgr::EraseTeam(uint32 teamId)
{
    _teams.erase(teamId);
    for (PlayerbotsDatabaseStatements index :
         {PLAYERBOTS_DEL_COMPANION_TEAM, PLAYERBOTS_DEL_COMPANION_TEAM_MEMBERS})
    {
        PlayerbotsDatabasePreparedStatement* stmt = PlayerbotsDatabase.GetPreparedStatement(index);
        stmt->SetData(0, teamId);
        PlayerbotsDatabase.Execute(stmt);
    }
}

std::string CompanionMgr::CreateTeam(Player* caller, std::string const& name)
{
    uint32 const guildId = caller->GetGuildId();
    if (!guildId)
        return "Companions belong to a guild. Join or make one first.";

    std::string const error = CheckTeamName(guildId, name, 0);
    if (!error.empty())
        return error;

    std::size_t const count = std::count_if(_teams.begin(), _teams.end(),
                                            [&](auto const& entry) { return entry.second.GuildId == guildId; });
    if (count >= MAX_TEAMS_PER_GUILD)
        return Acore::StringFormat("Your guild already has {} teams, the most it can have.", MAX_TEAMS_PER_GUILD);

    uint32 const teamId = _teams.empty() ? 1 : _teams.rbegin()->first + 1;
    Team const team = {guildId, name, {}};
    _teams[teamId] = team;
    StoreTeam(teamId, team);
    return Acore::StringFormat("Team {} created.", name);
}

std::string CompanionMgr::RenameTeam(Player* caller, uint32 teamId, std::string const& name)
{
    Team* team = FindTeam(caller, teamId);
    if (!team)
        return "That team is gone.";

    std::string const error = CheckTeamName(team->GuildId, name, teamId);
    if (!error.empty())
        return error;

    team->Name = name;
    StoreTeam(teamId, *team);
    return Acore::StringFormat("The team is now called {}.", name);
}

std::string CompanionMgr::DeleteTeam(Player* caller, uint32 teamId)
{
    Team const* team = FindTeam(caller, teamId);
    if (!team)
        return "That team is gone.";

    std::string const name = team->Name;
    EraseTeam(teamId);
    return Acore::StringFormat("Team {} deleted. Its companions are still in your guild.", name);
}

std::string CompanionMgr::AddToTeam(Player* caller, uint32 teamId, ObjectGuid guid)
{
    Team* team = FindTeam(caller, teamId);
    if (!team)
        return "That team is gone.";

    std::string const name = NameOf(guid);
    if (!IsActiveIn(guid, team->GuildId))
        return Acore::StringFormat("{} is not a companion of your guild.", name);

    if (!team->Members.insert(guid.GetCounter()).second)
        return Acore::StringFormat("{} is already in {}.", name, team->Name);

    PlayerbotsDatabasePreparedStatement* stmt =
        PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_REP_COMPANION_TEAM_MEMBER);
    stmt->SetData(0, teamId);
    stmt->SetData(1, guid.GetCounter());
    PlayerbotsDatabase.Execute(stmt);
    return Acore::StringFormat("{} added to {}.", name, team->Name);
}

std::string CompanionMgr::RemoveFromTeam(Player* caller, uint32 teamId, ObjectGuid guid)
{
    Team* team = FindTeam(caller, teamId);
    if (!team)
        return "That team is gone.";

    std::string const name = NameOf(guid);
    if (!team->Members.erase(guid.GetCounter()))
        return Acore::StringFormat("{} is not in {}.", name, team->Name);

    PlayerbotsDatabasePreparedStatement* stmt =
        PlayerbotsDatabase.GetPreparedStatement(PLAYERBOTS_DEL_COMPANION_TEAM_MEMBER);
    stmt->SetData(0, teamId);
    stmt->SetData(1, guid.GetCounter());
    PlayerbotsDatabase.Execute(stmt);
    return Acore::StringFormat("{} removed from {}.", name, team->Name);
}

std::string CompanionMgr::CallTeam(Player* caller, uint32 teamId)
{
    Team const* team = FindTeam(caller, teamId);
    if (!team)
        return "That team is gone.";

    // A Dungeon Finder or battleground group takes nobody in from outside
    Group const* group = caller->GetGroup();
    bool const canInvite = !group || (!group->isLFGGroup() && !group->isBGGroup() && !group->isBFGroup());
    uint32 called = 0;
    uint32 here = 0;
    std::size_t busyCount = 0;
    std::string busy;
    for (ObjectGuid::LowType lowGuid : team->Members)
    {
        ObjectGuid const guid = ObjectGuid::Create<HighGuid::Player>(lowGuid);
        if (!IsActiveIn(guid, team->GuildId))
            continue;

        Player* bot = ObjectAccessor::FindConnectedPlayer(guid);
        if (!bot)
        {
            // Joins the caller's group by itself once it is in, which becomes a raid when it has to
            Login(caller, guid);
            ++called;
        }
        else if (MasterOf(bot) != caller)
        {
            if (++busyCount <= MAX_BUSY_NAMES)
                busy += (busy.empty() ? "" : ", ") + bot->GetName();
        }
        else
        {
            ++here;
            if (canInvite && !bot->GetGroup())
                PlayerbotWorldThreadProcessor::instance().QueueOperation(
                    std::make_unique<GroupInviteOperation>(caller->GetGUID(), guid));
        }
    }

    if (!called && !here && busy.empty())
        return Acore::StringFormat("{} has no companions yet.", team->Name);

    std::string text = Acore::StringFormat("Calling {} of {}.", called, team->Name);
    if (here)
        text += Acore::StringFormat(" {} already with you.", here);

    if (!busy.empty())
    {
        if (busyCount > MAX_BUSY_NAMES)
            busy += Acore::StringFormat(" and {} more", busyCount - MAX_BUSY_NAMES);

        text += Acore::StringFormat(" Out with someone else: {}.", busy);
    }

    return text;
}

std::string CompanionMgr::DismissTeam(Player* caller, uint32 teamId)
{
    Team const* team = FindTeam(caller, teamId);
    PlayerbotMgr* mgr = GET_PLAYERBOT_MGR(caller);
    if (!team || !mgr)
        return "That team is gone.";

    uint32 count = 0;
    for (ObjectGuid::LowType lowGuid : team->Members)
    {
        ObjectGuid const guid = ObjectGuid::Create<HighGuid::Player>(lowGuid);
        if (!IsCompanion(guid) || !mgr->GetPlayerBot(guid))
            continue;

        mgr->LogoutPlayerBot(guid);
        ++count;
    }

    return Acore::StringFormat("{} companions logged out.", count);
}

void CompanionMgr::OnGuildDisband(uint32 guildId)
{
    std::vector<uint32> teamIds;
    for (auto const& [teamId, team] : _teams)
    {
        if (team.GuildId == guildId)
            teamIds.push_back(teamId);
    }

    for (uint32 teamId : teamIds)
        EraseTeam(teamId);
}

void CompanionMgr::OnGuildMemberRemoved(Player* player)
{
    if (IsCompanion(player))
        PlayerbotWorldThreadProcessor::instance().QueueOperation(
            std::make_unique<CompanionLogoutOperation>(player->GetGUID()));
}

bool CompanionMgr::LogoutFromMaster(ObjectGuid guid)
{
    Player* master = MasterOf(ObjectAccessor::FindConnectedPlayer(guid));
    PlayerbotMgr* mgr = master ? GET_PLAYERBOT_MGR(master) : nullptr;
    if (mgr && mgr->GetPlayerBot(guid))
    {
        mgr->LogoutPlayerBot(guid);
        return true;
    }

    // Where a login ends up when its master is gone before it finishes
    if (!sRandomPlayerbotMgr.GetPlayerBot(guid))
        return false;

    sRandomPlayerbotMgr.LogoutPlayerBot(guid);
    return true;
}
