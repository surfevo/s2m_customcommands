#pragma once

#include "types.h"

#include <string>
#include <string_view>
#include <unordered_map>

namespace s2m_customcommands
{

class CooldownTracker
{
public:
    void Clear();
    void ClearPlayer(int slot);

    // Returns remaining cooldown in seconds (0.0f if ready)
    float GetRemainingSeconds(const CustomCommandDef& cmd, int slot, double nowSec) const;
    void RecordUse(const CustomCommandDef& cmd, int slot, double nowSec);

private:
    std::unordered_map<std::string, double> m_globalLastUsed;
    std::unordered_map<std::string, std::unordered_map<int, double>> m_playerLastUsed;
};

class CommandConfig
{
public:
    static PluginConfig MakeDefaultConfig();
    static bool LoadFromJson(std::string_view jsonText, PluginConfig& outCfg, std::string* outErr = nullptr);
    static std::string SaveToJson(const PluginConfig& cfg);

    static std::string ToLowerAscii(std::string_view sv);
    static std::string Trim(std::string_view sv);
    static bool WildcardMatch(std::string_view pattern, std::string_view value);
    static bool MatchesTeamFilter(const std::vector<std::string>& allowedTeams, int teamNum);
    static bool MatchesMapFilter(const std::vector<std::string>& allowedMaps, std::string_view mapName);

    // Strip ;, \n, \r from player-supplied fields when expanding commands to prevent command injection
    static std::string SanitizeCommandArg(std::string_view raw);

    static std::string ExpandPlaceholders(std::string_view tmpl, const CommandContextData& ctx, bool sanitizeArgsForCommand = false);
    static std::string FormatChatColors(std::string_view text);
    static std::string TeamDisplayName(int teamNum);

    static const CustomCommandDef* FindByTrigger(const PluginConfig& cfg, std::string_view triggerLower);
    static bool IsHelpTrigger(const PluginConfig& cfg, std::string_view triggerLower);
};

} // namespace s2m_customcommands
