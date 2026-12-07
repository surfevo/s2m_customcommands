#include "../src/core/command_config.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>

using namespace s2m_customcommands;

namespace
{

void TestDefaultConfigRoundTrip()
{
    const PluginConfig defCfg = CommandConfig::MakeDefaultConfig();
    assert(!defCfg.commands.empty());

    const std::string json = CommandConfig::SaveToJson(defCfg);
    PluginConfig loaded;
    std::string err;
    assert(CommandConfig::LoadFromJson(json, loaded, &err));
    assert(loaded.chatPrefix == defCfg.chatPrefix);
    assert(loaded.commands.size() == defCfg.commands.size());

    const auto* dc = CommandConfig::FindByTrigger(loaded, "!DC");
    assert(dc != nullptr && dc->id == "discord");

    const auto* skin = CommandConfig::FindByTrigger(loaded, "/skin");
    assert(skin != nullptr && skin->silent && !skin->clientCommands.empty());

    assert(CommandConfig::IsHelpTrigger(loaded, "!komutlar"));
    assert(CommandConfig::IsHelpTrigger(loaded, "help"));

    std::printf("[PASS] TestDefaultConfigRoundTrip\n");
}

void TestPlaceholderExpansionAndInjectionSanitization()
{
    CommandContextData ctx;
    ctx.playerName = "Devrim;quit";
    ctx.slot = 3;
    ctx.userId = 3;
    ctx.steamId = 76561198000000001ULL;
    ctx.teamNum = 3;
    ctx.mapName = "de_mirage";
    ctx.prefix = "[Test]";
    ctx.rawArgs = "hello; rcon_password 123\nstatus";
    ctx.args = { "hello;", "rcon_password", "123" };

    const std::string chatExpanded = CommandConfig::ExpandPlaceholders(
        "{prefix} {name} ({team}) on {map}: {arg1} | {args}", ctx, false);
    assert(chatExpanded.find("[Test] Devrim;quit (CT) on de_mirage: hello;") != std::string::npos);

    const std::string cmdExpanded = CommandConfig::ExpandPlaceholders(
        "say {name} {args}", ctx, true);
    assert(cmdExpanded.find(';') == std::string::npos);
    assert(cmdExpanded.find('\n') == std::string::npos);
    assert(cmdExpanded.find('\r') == std::string::npos);

    const std::string colored = CommandConfig::FormatChatColors("{green}OK {red}ERR {default}END");
    assert(colored.find('\x04') != std::string::npos);
    assert(colored.find('\x07') != std::string::npos);
    assert(colored.find('\x01') != std::string::npos);

    std::printf("[PASS] TestPlaceholderExpansionAndInjectionSanitization\n");
}

void TestFiltersAndCooldowns()
{
    assert(CommandConfig::WildcardMatch("de_*", "de_mirage"));
    assert(!CommandConfig::WildcardMatch("de_*", "surf_utopia"));
    assert(CommandConfig::MatchesMapFilter({ "jb_*", "de_mirage" }, "DE_MIRAGE"));
    assert(!CommandConfig::MatchesMapFilter({ "jb_*" }, "de_dust2"));

    assert(CommandConfig::MatchesTeamFilter({ "ct" }, 3));
    assert(!CommandConfig::MatchesTeamFilter({ "ct" }, 2));
    assert(CommandConfig::MatchesTeamFilter({}, 2));

    CustomCommandDef cmd;
    cmd.id = "vip";
    cmd.cooldownPlayer = 5.0f;
    cmd.cooldownGlobal = 2.0f;

    CooldownTracker tracker;
    assert(tracker.GetRemainingSeconds(cmd, 1, 100.0) == 0.0f);
    tracker.RecordUse(cmd, 1, 100.0);

    // Global cooldown blocks player 2 for 2s
    assert(std::fabs(tracker.GetRemainingSeconds(cmd, 2, 101.0) - 1.0f) < 0.01f);
    // Player 1 is blocked for 5s
    assert(std::fabs(tracker.GetRemainingSeconds(cmd, 1, 102.5) - 2.5f) < 0.01f);
    // Player 2 is ready at 102.5s
    assert(tracker.GetRemainingSeconds(cmd, 2, 102.5) == 0.0f);
    // Clear player 1
    tracker.ClearPlayer(1);
    assert(tracker.GetRemainingSeconds(cmd, 1, 102.5) == 0.0f);

    std::printf("[PASS] TestFiltersAndCooldowns\n");
}

} // namespace

int main()
{
    TestDefaultConfigRoundTrip();
    TestPlaceholderExpansionAndInjectionSanitization();
    TestFiltersAndCooldowns();
    std::printf("All s2m_customcommands core unit tests passed.\n");
    return 0;
}
