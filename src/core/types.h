#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace s2m_customcommands
{

enum class CommandVisibility : uint8_t
{
    Self = 0,
    All,
    Team,
    Admins
};

struct CustomCommandDef
{
    std::string id;
    std::vector<std::string> triggers; // lowercase bare names without ! or /
    std::string description;
    bool hidden = false;
    bool silent = false;
    std::string permission;
    float cooldownPlayer = 0.0f;
    float cooldownGlobal = 0.0f;
    std::vector<std::string> teams; // "t", "ct", "spec"; empty = all
    std::vector<std::string> maps;  // wildcard patterns e.g. "de_*"; empty = all
    bool aliveOnly = false;
    CommandVisibility visibility = CommandVisibility::Self;

    std::vector<std::string> chatLines;
    std::string centerHtml;
    int centerHtmlDuration = 5;
    std::string alertText;

    std::vector<std::string> clientCommands;
    std::vector<std::string> serverCommands;
};

struct PluginConfig
{
    std::string chatPrefix = "[Sunucu]";
    std::string reloadPermission = "customcommands.admin";
    std::vector<std::string> helpTriggers = { "komutlar", "help", "commands" };

    std::string noPermissionMsg = "{red}Bu komutu kullanmak icin yetkiniz yok.";
    std::string cooldownMsg = "{gold}Bu komutu tekrar kullanmak icin {white}{seconds}sn {gold}bekleyin.";
    std::string teamDeniedMsg = "{red}Bu komut mevcut takiminizda kullanilamaz.";
    std::string mapDeniedMsg = "{red}Bu komut bu haritada kullanilamaz.";
    std::string aliveOnlyMsg = "{red}Bu komutu kullanmak icin hayatta olmalisiniz.";

    std::vector<CustomCommandDef> commands;
};

struct CommandContextData
{
    std::string playerName;
    int slot = -1;
    int userId = 0;
    uint64_t steamId = 0;
    int teamNum = 0; // 1=SPEC, 2=T, 3=CT
    bool isAlive = false;
    std::string mapName;
    std::string prefix;
    std::string rawArgs;
    std::vector<std::string> args; // arg1 = args[0], arg2 = args[1], ...
};

} // namespace s2m_customcommands
