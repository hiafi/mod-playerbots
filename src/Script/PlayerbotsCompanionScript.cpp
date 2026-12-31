/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "Chat.h"
#include "CommandScript.h"
#include "CompanionMgr.h"
#include "Guild.h"
#include "GuildScript.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerScript.h"
#include "PlayerbotAIConfig.h"
#include "SharedDefines.h"
#include "Util.h"

#include <array>
#include <optional>
#include <string_view>
#include <utility>

using namespace Acore::ChatCommands;

namespace
{
    using NameEntry = std::pair<std::string_view, uint8>;

    constexpr std::array<NameEntry, 11> CLASS_NAMES = {{
        {"warrior", CLASS_WARRIOR}, {"paladin", CLASS_PALADIN}, {"hunter", CLASS_HUNTER}, {"rogue", CLASS_ROGUE},
        {"priest", CLASS_PRIEST}, {"deathknight", CLASS_DEATH_KNIGHT}, {"dk", CLASS_DEATH_KNIGHT},
        {"shaman", CLASS_SHAMAN}, {"mage", CLASS_MAGE}, {"warlock", CLASS_WARLOCK}, {"druid", CLASS_DRUID}
    }};

    constexpr std::array<NameEntry, 10> RACE_NAMES = {{
        {"human", RACE_HUMAN}, {"orc", RACE_ORC}, {"dwarf", RACE_DWARF}, {"nightelf", RACE_NIGHTELF},
        {"undead", RACE_UNDEAD_PLAYER}, {"tauren", RACE_TAUREN}, {"gnome", RACE_GNOME}, {"troll", RACE_TROLL},
        {"bloodelf", RACE_BLOODELF}, {"draenei", RACE_DRAENEI}
    }};

    constexpr std::array<NameEntry, 2> GENDER_NAMES = {{{"male", GENDER_MALE}, {"female", GENDER_FEMALE}}};

    template <std::size_t N>
    std::optional<uint8> Lookup(std::array<NameEntry, N> const& entries, std::string_view word)
    {
        for (auto const& [name, id] : entries)
        {
            if (StringEqualI(name, word))
                return id;
        }

        return std::nullopt;
    }
}

class companion_commandscript : public CommandScript
{
public:
    companion_commandscript() : CommandScript("companion_commandscript") {}

    ChatCommandTable GetCommands() const override
    {
        static ChatCommandTable companionCommandTable = {
            {"recruit", HandleRecruitCommand, SEC_PLAYER, Console::No},
            {"create", HandleCreateCommand, SEC_PLAYER, Console::No},
            {"list", HandleListCommand, SEC_PLAYER, Console::No},
            {"login", HandleLoginCommand, SEC_PLAYER, Console::No},
            {"logout", HandleLogoutCommand, SEC_PLAYER, Console::No},
            {"release", HandleReleaseCommand, SEC_PLAYER, Console::No},
        };

        static ChatCommandTable commandTable = {
            {"companion", companionCommandTable},
        };

        return commandTable;
    }

    static bool IsEnabled(ChatHandler* handler)
    {
        if (sPlayerbotAIConfig.Enabled)
            return true;

        handler->SendErrorMessage("The playerbot system is disabled.");
        return false;
    }

    // The selected player when no name is given
    static bool HandleRecruitCommand(ChatHandler* handler, Optional<PlayerIdentifier> target)
    {
        if (!IsEnabled(handler))
            return false;

        if (!target)
            target = PlayerIdentifier::FromTarget(handler);

        if (!target)
        {
            handler->SendErrorMessage("Target a random bot, or give a former companion's name.");
            return false;
        }

        handler->SendSysMessage(CompanionMgr::Instance().Recruit(handler->GetPlayer(), target->GetGUID()));
        return true;
    }

    static bool HandleCreateCommand(ChatHandler* handler, std::string cls, std::string race, std::string gender,
                                    std::string name)
    {
        if (!IsEnabled(handler))
            return false;

        std::optional<uint8> const classId = Lookup(CLASS_NAMES, cls);
        std::optional<uint8> const raceId = Lookup(RACE_NAMES, race);
        std::optional<uint8> const genderId = Lookup(GENDER_NAMES, gender);
        if (!classId || !raceId || !genderId)
        {
            handler->SendErrorMessage("Usage: .companion create <class> <race> <male|female> <name>, "
                                      "such as: .companion create priest nightelf female Elune");
            return false;
        }

        handler->SendSysMessage(
            CompanionMgr::Instance().Create(handler->GetPlayer(), *classId, *raceId, *genderId, name));
        return true;
    }

    static bool HandleListCommand(ChatHandler* handler)
    {
        for (std::string const& line : CompanionMgr::Instance().List(handler->GetPlayer()))
            handler->SendSysMessage(line);

        return true;
    }

    static bool HandleLoginCommand(ChatHandler* handler, Variant<EXACT_SEQUENCE("all"), PlayerIdentifier> who)
    {
        if (!IsEnabled(handler))
            return false;

        CompanionMgr& mgr = CompanionMgr::Instance();
        Player* caller = handler->GetPlayer();
        handler->SendSysMessage(who.holds_alternative<PlayerIdentifier>()
                                    ? mgr.Login(caller, who.get<PlayerIdentifier>().GetGUID())
                                    : mgr.LoginAll(caller));
        return true;
    }

    static bool HandleLogoutCommand(ChatHandler* handler, Variant<EXACT_SEQUENCE("all"), PlayerIdentifier> who)
    {
        CompanionMgr& mgr = CompanionMgr::Instance();
        Player* caller = handler->GetPlayer();
        handler->SendSysMessage(who.holds_alternative<PlayerIdentifier>()
                                    ? mgr.Logout(caller, who.get<PlayerIdentifier>().GetGUID())
                                    : mgr.LogoutAll(caller));
        return true;
    }

    static bool HandleReleaseCommand(ChatHandler* handler, PlayerIdentifier target)
    {
        handler->SendSysMessage(CompanionMgr::Instance().Release(handler->GetPlayer(), target.GetGUID()));
        return true;
    }
};

class CompanionGuildScript : public GuildScript
{
public:
    CompanionGuildScript() : GuildScript("CompanionGuildScript", {GUILDHOOK_ON_REMOVE_MEMBER, GUILDHOOK_ON_DISBAND}) {}

    void OnRemoveMember(Guild* /*guild*/, Player* player, bool /*isDisbanding*/, bool /*isKicked*/) override
    {
        CompanionMgr::Instance().OnGuildMemberRemoved(player);
    }

    void OnDisband(Guild* guild) override { CompanionMgr::Instance().OnGuildDisband(guild->GetId()); }
};

class CompanionPlayerScript : public PlayerScript
{
public:
    CompanionPlayerScript()
        : PlayerScript("CompanionPlayerScript", {PLAYERHOOK_CAN_EQUIP_ITEM, PLAYERHOOK_ON_STORE_NEW_ITEM,
                                                 PLAYERHOOK_ON_AFTER_MOVE_ITEM_TO_INVENTORY,
                                                 PLAYERHOOK_ON_BEFORE_LOGOUT})
    {
    }

    bool OnPlayerCanEquipItem(Player* player, uint8 /*slot*/, uint16& /*dest*/, Item* item, bool /*swap*/,
                              bool notLoading) override
    {
        // An item outside the world is only a probe ("would this be an upgrade?"), which must get a true answer
        return !notLoading || !item->IsInWorld() || !CompanionMgr::Instance().IsEquipBlocked(player, item);
    }

    void OnPlayerStoreNewItem(Player* player, Item* item, uint32 /*count*/) override
    {
        CompanionMgr::Instance().OnItemStored(player, item);
    }

    void OnPlayerAfterMoveItemToInventory(Player* player, Item* item, bool /*update*/) override
    {
        CompanionMgr::Instance().OnItemMoved(player, item);
    }

    void OnPlayerBeforeLogout(Player* player) override { CompanionMgr::Instance().SaveSpec(player); }
};

void AddPlayerbotsCompanionScripts()
{
    new CompanionPlayerScript();
    new companion_commandscript();
    new CompanionGuildScript();
}
