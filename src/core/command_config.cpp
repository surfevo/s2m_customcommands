#include "command_config.h"
#include "mini_json.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace s2m_customcommands
{

namespace
{

CommandVisibility ParseVisibility(std::string_view sv)
{
    const std::string low = CommandConfig::ToLowerAscii(sv);
    if (low == "all" || low == "herkes") return CommandVisibility::All;
    if (low == "team" || low == "takim") return CommandVisibility::Team;
    if (low == "admins" || low == "admin") return CommandVisibility::Admins;
    return CommandVisibility::Self;
}

const char* VisibilityToString(CommandVisibility v)
{
    switch (v)
    {
        case CommandVisibility::All:    return "all";
        case CommandVisibility::Team:   return "team";
        case CommandVisibility::Admins: return "admins";
        default:                        return "self";
    }
}

void ReadStringArray(const JsonValue* v, std::vector<std::string>& out, bool lowercase = false)
{
    if (!v || !v->IsArray()) return;
    out.clear();
    for (const auto& elem : v->AsArray())
    {
        if (!elem.IsString()) continue;
        std::string s = CommandConfig::Trim(elem.AsString());
        if (lowercase) s = CommandConfig::ToLowerAscii(s);
        if (!s.empty()) out.push_back(std::move(s));
    }
}

JsonValue MakeStringArray(const std::vector<std::string>& vec)
{
    JsonValue arr = JsonValue::MakeArray();
    for (const auto& s : vec)
        arr.Push(s);
    return arr;
}

std::string NormalizeTrigger(std::string_view raw)
{
    std::string t = CommandConfig::ToLowerAscii(CommandConfig::Trim(raw));
    while (!t.empty() && (t.front() == '!' || t.front() == '/'))
        t.erase(t.begin());
    return t;
}

void ReplaceAll(std::string& target, std::string_view from, std::string_view to)
{
    if (from.empty()) return;
    size_t pos = 0;
    while ((pos = target.find(from, pos)) != std::string::npos)
    {
        target.replace(pos, from.size(), to);
        pos += to.size();
    }
}

} // namespace

void CooldownTracker::Clear()
{
    m_globalLastUsed.clear();
    m_playerLastUsed.clear();
}

void CooldownTracker::ClearPlayer(int slot)
{
    for (auto& [_, perPlayer] : m_playerLastUsed)
        perPlayer.erase(slot);
}

float CooldownTracker::GetRemainingSeconds(const CustomCommandDef& cmd, int slot, double nowSec) const
{
    float rem = 0.0f;
    if (cmd.cooldownGlobal > 0.0f)
    {
        if (auto it = m_globalLastUsed.find(cmd.id); it != m_globalLastUsed.end())
        {
            const double elapsed = nowSec - it->second;
            if (elapsed >= 0.0 && elapsed < static_cast<double>(cmd.cooldownGlobal))
                rem = std::max(rem, static_cast<float>(cmd.cooldownGlobal) - static_cast<float>(elapsed));
        }
    }
    if (cmd.cooldownPlayer > 0.0f && slot >= 0)
    {
        if (auto itCmd = m_playerLastUsed.find(cmd.id); itCmd != m_playerLastUsed.end())
        {
            if (auto itPl = itCmd->second.find(slot); itPl != itCmd->second.end())
            {
                const double elapsed = nowSec - itPl->second;
                if (elapsed >= 0.0 && elapsed < static_cast<double>(cmd.cooldownPlayer))
                    rem = std::max(rem, static_cast<float>(cmd.cooldownPlayer) - static_cast<float>(elapsed));
            }
        }
    }
    return rem;
}

void CooldownTracker::RecordUse(const CustomCommandDef& cmd, int slot, double nowSec)
{
    if (cmd.cooldownGlobal > 0.0f)
        m_globalLastUsed[cmd.id] = nowSec;
    if (cmd.cooldownPlayer > 0.0f && slot >= 0)
        m_playerLastUsed[cmd.id][slot] = nowSec;
}

std::string CommandConfig::ToLowerAscii(std::string_view sv)
{
    std::string out(sv);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

std::string CommandConfig::Trim(std::string_view sv)
{
    size_t start = 0;
    while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start])))
        ++start;
    size_t end = sv.size();
    while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1])))
        --end;
    return std::string(sv.substr(start, end - start));
}

bool CommandConfig::WildcardMatch(std::string_view pattern, std::string_view value)
{
    const std::string p = ToLowerAscii(pattern);
    const std::string v = ToLowerAscii(value);

    size_t pi = 0, vi = 0, starIdx = std::string::npos, matchIdx = 0;
    while (vi < v.size())
    {
        if (pi < p.size() && (p[pi] == '?' || p[pi] == v[vi]))
        {
            ++pi;
            ++vi;
        }
        else if (pi < p.size() && p[pi] == '*')
        {
            starIdx = pi++;
            matchIdx = vi;
        }
        else if (starIdx != std::string::npos)
        {
            pi = starIdx + 1;
            vi = ++matchIdx;
        }
        else
        {
            return false;
        }
    }
    while (pi < p.size() && p[pi] == '*')
        ++pi;
    return pi == p.size();
}

bool CommandConfig::MatchesTeamFilter(const std::vector<std::string>& allowedTeams, int teamNum)
{
    if (allowedTeams.empty())
        return true;

    std::string cur;
    if (teamNum == 2) cur = "t";
    else if (teamNum == 3) cur = "ct";
    else if (teamNum == 1) cur = "spec";
    else cur = "none";

    for (const auto& t : allowedTeams)
    {
        const std::string low = ToLowerAscii(t);
        if (low == "all" || low == "herkes" || low == cur)
            return true;
        if (low == "terrorist" && cur == "t")
            return true;
        if ((low == "counter-terrorist" || low == "counterterrorist") && cur == "ct")
            return true;
        if ((low == "spectator" || low == "izleyici") && cur == "spec")
            return true;
    }
    return false;
}

bool CommandConfig::MatchesMapFilter(const std::vector<std::string>& allowedMaps, std::string_view mapName)
{
    if (allowedMaps.empty())
        return true;
    for (const auto& pat : allowedMaps)
    {
        if (WildcardMatch(pat, mapName))
            return true;
    }
    return false;
}

std::string CommandConfig::SanitizeCommandArg(std::string_view raw)
{
    std::string out;
    out.reserve(raw.size());
    for (char c : raw)
    {
        if (c == ';' || c == '\n' || c == '\r' || c == '\0')
            continue;
        out.push_back(c);
    }
    return out;
}

std::string CommandConfig::TeamDisplayName(int teamNum)
{
    switch (teamNum)
    {
        case 2:  return "T";
        case 3:  return "CT";
        case 1:  return "SPEC";
        default: return "Unassigned";
    }
}

std::string CommandConfig::ExpandPlaceholders(std::string_view tmpl, const CommandContextData& ctx, bool sanitizeArgsForCommand)
{
    std::string out(tmpl);
    const std::string safeName = sanitizeArgsForCommand ? SanitizeCommandArg(ctx.playerName) : ctx.playerName;
    const std::string safeArgs = sanitizeArgsForCommand ? SanitizeCommandArg(ctx.rawArgs) : ctx.rawArgs;
    auto getArg = [&](size_t idx) -> std::string {
        if (idx >= ctx.args.size()) return {};
        return sanitizeArgsForCommand ? SanitizeCommandArg(ctx.args[idx]) : ctx.args[idx];
    };

    ReplaceAll(out, "{prefix}", ctx.prefix);
    ReplaceAll(out, "{name}", safeName);
    ReplaceAll(out, "{slot}", std::to_string(ctx.slot));
    ReplaceAll(out, "{userid}", std::to_string(ctx.userId));
    ReplaceAll(out, "{steamid}", std::to_string(ctx.steamId));
    ReplaceAll(out, "{team}", TeamDisplayName(ctx.teamNum));
    ReplaceAll(out, "{map}", ctx.mapName);
    ReplaceAll(out, "{args}", safeArgs);
    ReplaceAll(out, "{arg1}", getArg(0));
    ReplaceAll(out, "{arg2}", getArg(1));
    ReplaceAll(out, "{arg3}", getArg(2));
    return out;
}

std::string CommandConfig::FormatChatColors(std::string_view text)
{
    std::string out(text);
    // CS2 Source2Mod chat color codes
    ReplaceAll(out, "{default}", "\x01");
    ReplaceAll(out, "{white}", "\x01");
    ReplaceAll(out, "{darkred}", "\x02");
    ReplaceAll(out, "{purple}", "\x03");
    ReplaceAll(out, "{magenta}", "\x0E");
    ReplaceAll(out, "{green}", "\x04");
    ReplaceAll(out, "{lightgreen}", "\x05");
    ReplaceAll(out, "{lime}", "\x06");
    ReplaceAll(out, "{red}", "\x07");
    ReplaceAll(out, "{lightred}", "\x0F");
    ReplaceAll(out, "{grey}", "\x08");
    ReplaceAll(out, "{gray}", "\x08");
    ReplaceAll(out, "{silver}", "\x0A");
    ReplaceAll(out, "{yellow}", "\x09");
    ReplaceAll(out, "{gold}", "\x10");
    ReplaceAll(out, "{orange}", "\x10");
    ReplaceAll(out, "{lightblue}", "\x0B");
    ReplaceAll(out, "{blue}", "\x0C");
    ReplaceAll(out, "{darkblue}", "\x0C");
    return out;
}

const CustomCommandDef* CommandConfig::FindByTrigger(const PluginConfig& cfg, std::string_view triggerLower)
{
    const std::string key = NormalizeTrigger(triggerLower);
    if (key.empty()) return nullptr;
    for (const auto& cmd : cfg.commands)
    {
        for (const auto& trig : cmd.triggers)
        {
            if (trig == key)
                return &cmd;
        }
    }
    return nullptr;
}

bool CommandConfig::IsHelpTrigger(const PluginConfig& cfg, std::string_view triggerLower)
{
    const std::string key = NormalizeTrigger(triggerLower);
    if (key.empty()) return false;
    for (const auto& trig : cfg.helpTriggers)
    {
        if (trig == key)
            return true;
    }
    return false;
}

PluginConfig CommandConfig::MakeDefaultConfig()
{
    PluginConfig cfg;
    cfg.chatPrefix = "[Sunucu]";
    cfg.reloadPermission = "customcommands.admin";
    cfg.helpTriggers = { "komutlar", "help", "commands" };

    CustomCommandDef discord;
    discord.id = "discord";
    discord.triggers = { "discord", "dc" };
    discord.description = "Discord sunucu davet baglantisi";
    discord.cooldownPlayer = 5.0f;
    discord.visibility = CommandVisibility::Self;
    discord.chatLines = {
        "{prefix} {lightblue}Discord sunucumuza katil: {white}discord.gg/sunucunuz"
    };
    discord.centerHtml = "<font color='#5865F2'><b>DISCORD SUNUCUMUZ</b></font><br><font color='#FFFFFF'>discord.gg/sunucunuz</font>";
    discord.centerHtmlDuration = 6;
    cfg.commands.push_back(std::move(discord));

    CustomCommandDef rules;
    rules.id = "kurallar";
    rules.triggers = { "kurallar", "rules" };
    rules.description = "Sunucu kurallarini gosterir";
    rules.cooldownPlayer = 10.0f;
    rules.visibility = CommandVisibility::Self;
    rules.chatLines = {
        "{prefix} {gold}--- Sunucu Kurallari ---",
        "{green}1.{white} Hile, script ve bug kullanimi kalici ban sebebidir.",
        "{green}2.{white} Saygili olun, kufur/hakaret ve reklam yasaktir.",
        "{green}3.{white} Admin kararlarina itiraz icin Discord'u kullanin."
    };
    rules.centerHtml = "<font color='#F59E0B'><b>SUNUCU KURALLARI</b></font><br><font color='#E2E8F0'>1. Hile/Bug Yasak<br>2. Kufur/Reklam Yasak<br>3. Sohbete Saygi</font>";
    rules.centerHtmlDuration = 8;
    cfg.commands.push_back(std::move(rules));

    CustomCommandDef vip;
    vip.id = "vip";
    vip.triggers = { "vip", "market" };
    vip.description = "VIP ozellikleri ve satin alma bilgisi";
    vip.cooldownPlayer = 5.0f;
    vip.visibility = CommandVisibility::Self;
    vip.chatLines = {
        "{prefix} {gold}VIP Ozellikleri: {white}Ozel skinler, bicaklar, etiketler ve oncelikli slot!",
        "{prefix} {green}Detaylar icin Discord: {white}!dc"
    };
    vip.centerHtml = "<font color='#FACC15'><b>VIP UYELIK</b></font><br><font color='#FFFFFF'>Ozel Skinler &bull; Bicak &bull; Eldiven &bull; Tag</font>";
    vip.centerHtmlDuration = 6;
    cfg.commands.push_back(std::move(vip));

    CustomCommandDef site;
    site.id = "website";
    site.triggers = { "website", "site", "web" };
    site.description = "Sunucu web sitesi";
    site.cooldownPlayer = 5.0f;
    site.visibility = CommandVisibility::Self;
    site.chatLines = {
        "{prefix} {green}Web Sitemiz: {white}https://sunucunuz.com"
    };
    cfg.commands.push_back(std::move(site));

    CustomCommandDef skinAlias;
    skinAlias.id = "skin_alias";
    skinAlias.triggers = { "skin", "bicak", "eldiven" };
    skinAlias.description = "Skin menusunu acar (ws kisayolu)";
    skinAlias.silent = true;
    skinAlias.visibility = CommandVisibility::Self;
    skinAlias.clientCommands = { "ws {args}" };
    cfg.commands.push_back(std::move(skinAlias));

    CustomCommandDef zoneAlias;
    zoneAlias.id = "bolge_alias";
    zoneAlias.triggers = { "bolge", "bolgekur" };
    zoneAlias.description = "Bolge menusunu acar (zones kisayolu)";
    zoneAlias.permission = "zones.admin";
    zoneAlias.silent = true;
    zoneAlias.visibility = CommandVisibility::Self;
    zoneAlias.clientCommands = { "zones {args}" };
    cfg.commands.push_back(std::move(zoneAlias));

    return cfg;
}

bool CommandConfig::LoadFromJson(std::string_view jsonText, PluginConfig& outCfg, std::string* outErr)
{
    JsonValue root;
    if (!MiniJson::Parse(jsonText, root, outErr))
        return false;
    if (!root.IsObject())
    {
        if (outErr) *outErr = "Root JSON value must be an object";
        return false;
    }

    PluginConfig cfg;
    cfg.chatPrefix = root.GetString("chat_prefix", cfg.chatPrefix);
    cfg.reloadPermission = root.GetString("reload_permission", cfg.reloadPermission);
    ReadStringArray(root.Find("help_triggers"), cfg.helpTriggers, true);
    if (cfg.helpTriggers.empty())
        cfg.helpTriggers = { "komutlar", "help", "commands" };

    cfg.noPermissionMsg = root.GetString("no_permission_msg", cfg.noPermissionMsg);
    cfg.cooldownMsg = root.GetString("cooldown_msg", cfg.cooldownMsg);
    cfg.teamDeniedMsg = root.GetString("team_denied_msg", cfg.teamDeniedMsg);
    cfg.mapDeniedMsg = root.GetString("map_denied_msg", cfg.mapDeniedMsg);
    cfg.aliveOnlyMsg = root.GetString("alive_only_msg", cfg.aliveOnlyMsg);

    if (const JsonValue* cmdsArr = root.Find("commands"); cmdsArr && cmdsArr->IsArray())
    {
        size_t idx = 0;
        for (const auto& item : cmdsArr->AsArray())
        {
            ++idx;
            if (!item.IsObject()) continue;

            CustomCommandDef def;
            def.id = item.GetString("id", "cmd_" + std::to_string(idx));
            ReadStringArray(item.Find("triggers"), def.triggers, true);
            for (auto& t : def.triggers)
                t = NormalizeTrigger(t);
            def.triggers.erase(std::remove_if(def.triggers.begin(), def.triggers.end(), [](const std::string& s) {
                return s.empty();
            }), def.triggers.end());

            if (def.triggers.empty())
                continue;

            def.description = item.GetString("description", "");
            def.hidden = item.GetBool("hidden", false);
            def.silent = item.GetBool("silent", false);
            def.permission = item.GetString("permission", "");
            def.cooldownPlayer = std::max(0.0f, item.GetFloat("cooldown_player", 0.0f));
            def.cooldownGlobal = std::max(0.0f, item.GetFloat("cooldown_global", 0.0f));
            ReadStringArray(item.Find("teams"), def.teams, true);
            ReadStringArray(item.Find("maps"), def.maps, true);
            def.aliveOnly = item.GetBool("alive_only", false);
            def.visibility = ParseVisibility(item.GetString("visibility", "self"));

            ReadStringArray(item.Find("chat_lines"), def.chatLines, false);
            if (def.chatLines.empty())
            {
                const std::string singleChat = item.GetString("chat", "");
                if (!singleChat.empty())
                    def.chatLines.push_back(singleChat);
            }
            def.centerHtml = item.GetString("center_html", "");
            def.centerHtmlDuration = std::clamp(item.GetInt("center_html_duration", 5), 1, 30);
            def.alertText = item.GetString("alert", "");
            ReadStringArray(item.Find("client_commands"), def.clientCommands, false);
            ReadStringArray(item.Find("server_commands"), def.serverCommands, false);

            cfg.commands.push_back(std::move(def));
        }
    }

    outCfg = std::move(cfg);
    return true;
}

std::string CommandConfig::SaveToJson(const PluginConfig& cfg)
{
    JsonValue root = JsonValue::MakeObject();
    root.Set("chat_prefix", cfg.chatPrefix);
    root.Set("reload_permission", cfg.reloadPermission);
    root.Set("help_triggers", MakeStringArray(cfg.helpTriggers));
    root.Set("no_permission_msg", cfg.noPermissionMsg);
    root.Set("cooldown_msg", cfg.cooldownMsg);
    root.Set("team_denied_msg", cfg.teamDeniedMsg);
    root.Set("map_denied_msg", cfg.mapDeniedMsg);
    root.Set("alive_only_msg", cfg.aliveOnlyMsg);

    JsonValue arr = JsonValue::MakeArray();
    for (const auto& cmd : cfg.commands)
    {
        JsonValue co = JsonValue::MakeObject();
        co.Set("id", cmd.id);
        co.Set("triggers", MakeStringArray(cmd.triggers));
        co.Set("description", cmd.description);
        if (cmd.hidden) co.Set("hidden", true);
        if (cmd.silent) co.Set("silent", true);
        if (!cmd.permission.empty()) co.Set("permission", cmd.permission);
        if (cmd.cooldownPlayer > 0.0f) co.Set("cooldown_player", cmd.cooldownPlayer);
        if (cmd.cooldownGlobal > 0.0f) co.Set("cooldown_global", cmd.cooldownGlobal);
        if (!cmd.teams.empty()) co.Set("teams", MakeStringArray(cmd.teams));
        if (!cmd.maps.empty()) co.Set("maps", MakeStringArray(cmd.maps));
        if (cmd.aliveOnly) co.Set("alive_only", true);
        co.Set("visibility", VisibilityToString(cmd.visibility));
        if (!cmd.chatLines.empty()) co.Set("chat_lines", MakeStringArray(cmd.chatLines));
        if (!cmd.centerHtml.empty())
        {
            co.Set("center_html", cmd.centerHtml);
            co.Set("center_html_duration", cmd.centerHtmlDuration);
        }
        if (!cmd.alertText.empty()) co.Set("alert", cmd.alertText);
        if (!cmd.clientCommands.empty()) co.Set("client_commands", MakeStringArray(cmd.clientCommands));
        if (!cmd.serverCommands.empty()) co.Set("server_commands", MakeStringArray(cmd.serverCommands));
        arr.Push(std::move(co));
    }
    root.Set("commands", std::move(arr));
    return MiniJson::Serialize(root, true);
}

} // namespace s2m_customcommands
