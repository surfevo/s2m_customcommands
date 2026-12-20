#include "core/command_config.h"
#include "core/types.h"

#include <source2mod/ISource2ModApi.h>
#include <source2mod/ISource2ModClients.h>
#include <source2mod/ISource2ModCommands.h>
#include <source2mod/ISource2ModHooks.h>
#include <source2mod/ISource2ModMaps.h>
#include <source2mod/ISource2ModPaths.h>
#include <source2mod/ISource2ModPermissions.h>
#include <source2mod/ISource2ModPlugin.h>
#include <source2mod/sdk/schema/classes/CCSPlayerController.h>
#include <source2mod/sdk/schema/classes/CCSPlayerPawn.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace s2m_customcommands;

SOURCE2MOD_GLOBALVARS();

namespace
{

std::string ResolveConfigFilePath()
{
    if (g_pSource2ModPaths)
    {
        if (const char* cfgDir = PLUGIN_CONFIG_DIR(); cfgDir && cfgDir[0] != '\0')
            return (fs::path(cfgDir) / "commands.json").string();
        if (const char* rootCfg = SOURCE2MOD_CONFIGS_DIR(); rootCfg && rootCfg[0] != '\0')
            return (fs::path(rootCfg) / "s2m_customcommands" / "commands.json").string();
    }
    return "addons/source2mod/configs/s2m_customcommands/commands.json";
}

bool ReadTextFile(const std::string& path, std::string& out)
{
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) return false;
    std::ostringstream ss;
    ss << ifs.rdbuf();
    out = ss.str();
    return true;
}

bool WriteTextFile(const std::string& path, const std::string& content)
{
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;
    ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
    return ofs.good();
}

void ParseChatInvocation(std::string_view message, bool& outIsTrigger, bool& outIsSilent, std::string& outCmd, std::string& outRawArgs, std::vector<std::string>& outArgs)
{
    outIsTrigger = false;
    outIsSilent = false;
    outCmd.clear();
    outRawArgs.clear();
    outArgs.clear();

    std::string trimmed = CommandConfig::Trim(message);
    if (trimmed.size() >= 2 && trimmed.front() == '"' && trimmed.back() == '"')
        trimmed = CommandConfig::Trim(std::string_view(trimmed).substr(1, trimmed.size() - 2));

    if (trimmed.size() < 2) return;
    if (trimmed[0] != '!' && trimmed[0] != '/') return;

    outIsTrigger = true;
    outIsSilent = (trimmed[0] == '/');

    std::string_view body(trimmed);
    body.remove_prefix(1);
    while (!body.empty() && std::isspace(static_cast<unsigned char>(body.front())))
        body.remove_prefix(1);
    if (body.empty())
    {
        outIsTrigger = false;
        return;
    }

    size_t sp = 0;
    while (sp < body.size() && !std::isspace(static_cast<unsigned char>(body[sp])))
        ++sp;

    outCmd = CommandConfig::ToLowerAscii(body.substr(0, sp));
    if (sp < body.size())
    {
        outRawArgs = CommandConfig::Trim(body.substr(sp));
        // Tokenize arguments (respecting double quotes)
        size_t i = 0;
        while (i < outRawArgs.size())
        {
            while (i < outRawArgs.size() && std::isspace(static_cast<unsigned char>(outRawArgs[i]))) ++i;
            if (i >= outRawArgs.size()) break;
            std::string tok;
            if (outRawArgs[i] == '"')
            {
                ++i;
                while (i < outRawArgs.size() && outRawArgs[i] != '"')
                    tok.push_back(outRawArgs[i++]);
                if (i < outRawArgs.size() && outRawArgs[i] == '"') ++i;
            }
            else
            {
                while (i < outRawArgs.size() && !std::isspace(static_cast<unsigned char>(outRawArgs[i])))
                    tok.push_back(outRawArgs[i++]);
            }
            outArgs.push_back(std::move(tok));
        }
    }
}

double NowSeconds()
{
    if (CGlobalVars* gv = (g_pSource2ModAPI ? g_pSource2ModAPI->GetGlobalVars() : nullptr); gv && gv->curtime > 0.0f)
        return static_cast<double>(gv->curtime);
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration<double>(now).count();
}

} // namespace

class S2MCustomCommandsPlugin final : public ISource2ModPlugin, public ISource2ModListener
{
public:
    bool Load(ISource2ModAPI* api, char* error, size_t maxlen, bool late) override;
    bool Unload(char* error, size_t maxlen) override;

    const char* GetAuthor() override { return "Devrim"; }
    const char* GetName() override { return "S2M CustomCommands"; }
    const char* GetDescription() override { return "JSON-driven Custom Chat/Info Commands, Aliases, CenterHTML & Server/Client Dispatch"; }
    const char* GetVersion() override { return "1.0.0"; }

private:
    bool ReloadConfig(std::string* outErr = nullptr);
    void RegisterStaticCommands();
    void UnregisterStaticCommands();

    HookReturn<void> OnPlayerChat(PlayerChatContext& ctx, bool post);
    HookReturn<void> OnClientDisconnect(ClientDisconnectContext& ctx, bool post);

    void OnReloadCommand(const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args, bool post);
    void OnHelpCommand(const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args, bool post);

    bool HasPermission(CCSPlayerController* player, const std::string& perm) const;
    std::string CurrentMapName() const;
    CommandContextData BuildPlayerContext(CCSPlayerController* player, std::string_view rawArgs, const std::vector<std::string>& args) const;

    void SendFormattedChat(int slot, std::string_view rawText, const CommandContextData& ctx) const;
    void SendHelpList(CCSPlayerController* player, const CommandContextData& ctx) const;
    void ExecuteCustomCommand(CCSPlayerController* player, const CustomCommandDef& cmd, const CommandContextData& ctx);

    PluginConfig m_config;
    CooldownTracker m_cooldowns;
    std::string m_configPath;

    Source2ModHookId m_hPlayerChat = 0;
    Source2ModHookId m_hDisconnect = 0;
    std::vector<Source2ModCommandId> m_cmdIds;
};

S2MCustomCommandsPlugin g_Plugin;
SOURCE2MOD_EXPOSE(g_Plugin);

bool S2MCustomCommandsPlugin::Load(ISource2ModAPI* api, char* error, size_t maxlen, bool late)
{
    SOURCE2MOD_SAVEVARS();
    (void)error;
    (void)maxlen;
    api->AddListener(this);

    m_configPath = ResolveConfigFilePath();
    std::string loadErr;
    if (!ReloadConfig(&loadErr))
    {
        SOURCE2MOD_LOG("Config yukleme uyarisi (%s): %s. Varsayilan yukleniyor.\n",
                       m_configPath.c_str(), loadErr.c_str());
    }

    RegisterStaticCommands();

    if (g_pSource2ModHooks)
    {
        m_hPlayerChat = g_pSource2ModHooks->Hook(
            HookPoint::PlayerChat,
            HookTarget::All(),
            [this](PlayerChatContext& ctx, bool post) { return OnPlayerChat(ctx, post); },
            false);

        m_hDisconnect = g_pSource2ModHooks->Hook(
            HookPoint::ClientDisconnect,
            HookTarget::All(),
            [this](ClientDisconnectContext& ctx, bool post) { return OnClientDisconnect(ctx, post); },
            false);
    }

    SOURCE2MOD_LOG("Loaded v%s%s (%zu custom commands from %s).\n",
                   GetVersion(),
                   late ? " [hot reload]" : "",
                   m_config.commands.size(),
                   m_configPath.c_str());
    return true;
}

bool S2MCustomCommandsPlugin::Unload(char* error, size_t maxlen)
{
    (void)error;
    (void)maxlen;

    if (g_pSource2ModHooks)
    {
        if (m_hPlayerChat != 0)
        {
            g_pSource2ModHooks->Unhook(m_hPlayerChat);
            m_hPlayerChat = 0;
        }
        if (m_hDisconnect != 0)
        {
            g_pSource2ModHooks->Unhook(m_hDisconnect);
            m_hDisconnect = 0;
        }
    }

    UnregisterStaticCommands();
    m_cooldowns.Clear();
    return true;
}

bool S2MCustomCommandsPlugin::ReloadConfig(std::string* outErr)
{
    std::string raw;
    if (!ReadTextFile(m_configPath, raw))
    {
        m_config = CommandConfig::MakeDefaultConfig();
        WriteTextFile(m_configPath, CommandConfig::SaveToJson(m_config));
        m_cooldowns.Clear();
        return true;
    }

    PluginConfig parsed;
    if (!CommandConfig::LoadFromJson(raw, parsed, outErr))
    {
        if (m_config.commands.empty())
            m_config = CommandConfig::MakeDefaultConfig();
        return false;
    }

    m_config = std::move(parsed);
    m_cooldowns.Clear();
    return true;
}

void S2MCustomCommandsPlugin::RegisterStaticCommands()
{
    if (!g_pSource2ModCommands) return;
    UnregisterStaticCommands();

    auto reg = [this](const char* name, auto fn, const char* perm) {
        const auto id = g_pSource2ModCommands->RegisterConCommand(name, fn, perm);
        if (id != 0) m_cmdIds.push_back(id);
    };

    const char* reloadPerm = m_config.reloadPermission.empty() ? nullptr : m_config.reloadPermission.c_str();
    auto reloadFn = [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args, bool post) {
        OnReloadCommand(ctx, args, post);
    };
    reg("s2m_cc_reload", reloadFn, reloadPerm);
    reg("ccreload", reloadFn, reloadPerm);

    auto helpFn = [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args, bool post) {
        OnHelpCommand(ctx, args, post);
    };
    for (const auto& trig : m_config.helpTriggers)
    {
        if (!trig.empty())
            reg(trig.c_str(), helpFn, nullptr);
    }
}

void S2MCustomCommandsPlugin::UnregisterStaticCommands()
{
    if (!g_pSource2ModCommands) return;
    for (const auto id : m_cmdIds)
        g_pSource2ModCommands->UnregisterConCommand(id);
    m_cmdIds.clear();
}

bool S2MCustomCommandsPlugin::HasPermission(CCSPlayerController* player, const std::string& perm) const
{
    if (perm.empty() || !player) return true;
    if (!g_pSource2ModPermissions) return false;
    return g_pSource2ModPermissions->PlayerHasPermission(player->GetPlayerSlot(), perm.c_str());
}

std::string S2MCustomCommandsPlugin::CurrentMapName() const
{
    if (g_pSource2ModMaps)
    {
        if (const char* m = g_pSource2ModMaps->GetCurrentMap())
            return m;
    }
    return {};
}

CommandContextData S2MCustomCommandsPlugin::BuildPlayerContext(
    CCSPlayerController* player,
    std::string_view rawArgs,
    const std::vector<std::string>& args) const
{
    CommandContextData ctx;
    ctx.prefix = m_config.chatPrefix;
    ctx.mapName = CurrentMapName();
    ctx.rawArgs = std::string(rawArgs);
    ctx.args = args;

    if (player)
    {
        ctx.slot = player->GetSlot();
        ctx.userId = player->GetPlayerSlot().Get();
        ctx.steamId = player->GetSteamID();
        const char* pName = player->GetPlayerName();
        ctx.playerName = (pName && pName[0]) ? pName : "Player";
        ctx.teamNum = player->m_iTeamNum;
        if (CCSPlayerPawn* pawn = player->GetPlayerPawn())
            ctx.isAlive = pawn->IsAlive();
    }
    return ctx;
}

void S2MCustomCommandsPlugin::SendFormattedChat(int slot, std::string_view rawText, const CommandContextData& ctx) const
{
    if (!g_pSource2ModClients || rawText.empty()) return;
    CCSPlayerController* p = CBasePlayerController::FromSlot(slot);
    if (!p || p->IsBot() || !p->IsConnected()) return;
    const std::string expanded = CommandConfig::ExpandPlaceholders(rawText, ctx, false);
    const std::string colored = CommandConfig::FormatChatColors(expanded);
    g_pSource2ModClients->PrintToChat(CPlayerSlot(slot), colored.c_str());
}

void S2MCustomCommandsPlugin::SendHelpList(CCSPlayerController* player, const CommandContextData& ctx) const
{
    if (!player) return;
    const int slot = player->GetSlot();
    const std::string mapName = CurrentMapName();

    std::vector<std::string> items;
    for (const auto& cmd : m_config.commands)
    {
        if (cmd.hidden || cmd.triggers.empty()) continue;
        if (!HasPermission(player, cmd.permission)) continue;
        if (!CommandConfig::MatchesMapFilter(cmd.maps, mapName)) continue;

        std::string entry = "{green}!" + cmd.triggers.front();
        if (!cmd.description.empty())
            entry += " {grey}- {white}" + cmd.description;
        items.push_back(std::move(entry));
    }

    if (items.empty())
    {
        SendFormattedChat(slot, "{prefix} {grey}Kullanabileceginiz ozel komut bulunamadi.", ctx);
        return;
    }

    SendFormattedChat(slot, "{prefix} {gold}Kullanilabilir Ozel Komutlar:", ctx);
    for (const auto& line : items)
        SendFormattedChat(slot, line, ctx);
}

void S2MCustomCommandsPlugin::ExecuteCustomCommand(CCSPlayerController* player, const CustomCommandDef& cmd, const CommandContextData& ctx)
{
    if (!player) return;
    const int slot = player->GetSlot();

    if (!HasPermission(player, cmd.permission))
    {
        SendFormattedChat(slot, "{prefix} " + m_config.noPermissionMsg, ctx);
        return;
    }

    if (!CommandConfig::MatchesMapFilter(cmd.maps, ctx.mapName))
    {
        SendFormattedChat(slot, "{prefix} " + m_config.mapDeniedMsg, ctx);
        return;
    }

    if (!CommandConfig::MatchesTeamFilter(cmd.teams, ctx.teamNum))
    {
        SendFormattedChat(slot, "{prefix} " + m_config.teamDeniedMsg, ctx);
        return;
    }

    if (cmd.aliveOnly && !ctx.isAlive)
    {
        SendFormattedChat(slot, "{prefix} " + m_config.aliveOnlyMsg, ctx);
        return;
    }

    const double now = NowSeconds();
    const float rem = m_cooldowns.GetRemainingSeconds(cmd, slot, now);
    if (rem > 0.05f)
    {
        char secBuf[16];
        std::snprintf(secBuf, sizeof(secBuf), "%d", static_cast<int>(std::ceil(rem)));
        std::string msg = "{prefix} " + m_config.cooldownMsg;
        size_t pos = 0;
        while ((pos = msg.find("{seconds}", pos)) != std::string::npos)
        {
            msg.replace(pos, 9, secBuf);
            pos += std::strlen(secBuf);
        }
        SendFormattedChat(slot, msg, ctx);
        return;
    }

    m_cooldowns.RecordUse(cmd, slot, now);

    // Collect recipients for visibility
    std::vector<int> recipients;
    if (cmd.visibility == CommandVisibility::Self)
    {
        recipients.push_back(slot);
    }
    else
    {
        CGlobalVars* gv = (g_pSource2ModAPI ? g_pSource2ModAPI->GetGlobalVars() : nullptr);
        const int maxClients = gv ? gv->maxClients : 64;
        for (int s = 0; s < maxClients; ++s)
        {
            CCSPlayerController* target = CBasePlayerController::FromSlot(s);
            if (!target || target->IsBot() || !target->IsConnected()) continue;
            if (cmd.visibility == CommandVisibility::Team && target->m_iTeamNum != ctx.teamNum)
                continue;
            if (cmd.visibility == CommandVisibility::Admins && !HasPermission(target, m_config.reloadPermission))
                continue;
            recipients.push_back(s);
        }
    }

    // Chat output
    for (const auto& line : cmd.chatLines)
    {
        for (int targetSlot : recipients)
            SendFormattedChat(targetSlot, line, ctx);
    }

    // CenterHTML output
    if (!cmd.centerHtml.empty() && g_pSource2ModClients)
    {
        const std::string html = CommandConfig::ExpandPlaceholders(cmd.centerHtml, ctx, false);
        for (int targetSlot : recipients)
            g_pSource2ModClients->PrintToCenterHtml(CPlayerSlot(targetSlot), html.c_str(), cmd.centerHtmlDuration, false);
    }

    // Center Alert output
    if (!cmd.alertText.empty() && g_pSource2ModClients)
    {
        const std::string alert = CommandConfig::ExpandPlaceholders(cmd.alertText, ctx, false);
        for (int targetSlot : recipients)
            g_pSource2ModClients->PrintToCenterAlert(CPlayerSlot(targetSlot), alert.c_str());
    }

    // Client command forwarding
    if (!cmd.clientCommands.empty() && g_pSource2ModCommands)
    {
        for (const auto& rawCmd : cmd.clientCommands)
        {
            const std::string expanded = CommandConfig::Trim(CommandConfig::ExpandPlaceholders(rawCmd, ctx, true));
            if (!expanded.empty())
                g_pSource2ModCommands->ExecuteClientCommandFromServer(CPlayerSlot(slot), expanded.c_str());
        }
    }

    // Server console command execution
    if (!cmd.serverCommands.empty() && g_pEngineServer)
    {
        for (const auto& rawCmd : cmd.serverCommands)
        {
            const std::string expanded = CommandConfig::Trim(CommandConfig::ExpandPlaceholders(rawCmd, ctx, true));
            if (!expanded.empty())
                g_pEngineServer->ServerCommand((expanded + "\n").c_str());
        }
    }
}

HookReturn<void> S2MCustomCommandsPlugin::OnPlayerChat(PlayerChatContext& ctx, bool post)
{
    if (post || !ctx.controller || !ctx.message)
        return Action::Ignore;

    bool isTrigger = false;
    bool isSilent = false;
    std::string cmdName;
    std::string rawArgs;
    std::vector<std::string> args;
    ParseChatInvocation(ctx.message, isTrigger, isSilent, cmdName, rawArgs, args);

    if (!isTrigger || cmdName.empty())
        return Action::Ignore;

    const CustomCommandDef* cmd = CommandConfig::FindByTrigger(m_config, cmdName);
    if (!cmd)
        return Action::Ignore;

    const CommandContextData pCtx = BuildPlayerContext(ctx.controller, rawArgs, args);
    ExecuteCustomCommand(ctx.controller, *cmd, pCtx);

    return (isSilent || cmd->silent) ? Action::Supersede : Action::Ignore;
}

HookReturn<void> S2MCustomCommandsPlugin::OnClientDisconnect(ClientDisconnectContext& ctx, bool post)
{
    if (!post)
        m_cooldowns.ClearPlayer(ctx.slot.Get());
    return Action::Ignore;
}

void S2MCustomCommandsPlugin::OnReloadCommand(const Source2ModCommandContext& ctx, const Source2ModCommandArgs&, bool post)
{
    if (post) return;
    std::string err;
    if (ReloadConfig(&err))
    {
        RegisterStaticCommands();
        REPLY_TO_COMMAND(ctx, "%s %zu ozel komut yeniden yuklendi.", m_config.chatPrefix.c_str(), m_config.commands.size());
    }
    else
    {
        REPLY_TO_COMMAND(ctx, "%s Yeniden yukleme hatasi: %s", m_config.chatPrefix.c_str(), err.c_str());
    }
}

void S2MCustomCommandsPlugin::OnHelpCommand(const Source2ModCommandContext& ctx, const Source2ModCommandArgs&, bool post)
{
    if (post) return;
    const int slot = ctx.GetPlayerSlot().Get();
    CCSPlayerController* player = (slot >= 0) ? CBasePlayerController::FromSlot(slot) : nullptr;
    if (!player)
    {
        REPLY_TO_COMMAND(ctx, "%s %zu ozel komut yuklu.", m_config.chatPrefix.c_str(), m_config.commands.size());
        return;
    }
    const CommandContextData pCtx = BuildPlayerContext(player, "", {});
    SendHelpList(player, pCtx);
}
