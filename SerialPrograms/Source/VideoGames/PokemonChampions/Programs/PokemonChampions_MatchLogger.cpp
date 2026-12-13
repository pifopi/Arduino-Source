/*  Match Logger
 *
 *  From: https://github.com/PokemonAutomation/
 *
 */

#include <format>
#include <string>
#include <vector>
#include "Common/Cpp/Filesystem/FileIO.h"
#include "Common/Cpp/Filesystem/Filesystem.h"
#include "Common/Cpp/PrettyPrint.h"
#include "Common/Cpp/Time.h"
#include "CommonFramework/GlobalAutoPaths.h"
#include "CommonFramework/Notifications/ProgramNotifications.h"
#include "CommonFramework/StaticGlobals.h"
#include "CommonFramework/VideoPipeline/VideoFeed.h"
#include "CommonTools/Async/InferenceRoutines.h"
#include "Pokemon/Pokemon_Strings.h"
#include "VideoGames/PokemonChampions/Inference/PokemonChampions_BattleFormatReader.h"
#include "VideoGames/PokemonChampions/Inference/PokemonChampions_MatchStartWatcher.h"
#include "VideoGames/PokemonChampions/Inference/PokemonChampions_MatchWatcher.h"
#include "VideoGames/PokemonChampions/Inference/PokemonChampions_TeamPreviewReader.h"
#include "PokemonChampions_MatchLogger.h"

namespace PokemonAutomation{
namespace NintendoSwitch{
namespace PokemonChampions{

using namespace Pokemon;


namespace{

constexpr std::chrono::milliseconds TRAINING_FRAME_PERIOD(500);

}


MatchLogger_Descriptor::MatchLogger_Descriptor()
    : SingleSwitchProgramDescriptor(
        "PokemonChampions:MatchLogger",
        STRING_POKEMON + " Champions", "Match Logger",
        "Programs/PokemonChampions/MatchLogger.html",
        "Read your opponent's team, then log everything that happens in the battle.",
        PanelQualityStanding::OFFICIAL_BETA,
        ProgramControllerClass::StandardController_NoRestrictions,
        FeedbackType::REQUIRED,
        AllowCommandsWhenRunning::ENABLE_COMMANDS
    )
{}


MatchLogger::MatchLogger()
    : LANGUAGE(
        "<b>Game Language:</b>",
        {
            Language::English,
            Language::Japanese,
            Language::Spanish,
            Language::French,
            Language::German,
            Language::Italian,
            Language::Korean,
            Language::ChineseSimplified,
            Language::ChineseTraditional,
        },
        LockMode::LOCK_WHILE_RUNNING,
        true
    )
    , SAVE_TRAINING_FRAMES(
        "<b>Save Training Frames:</b><br>"
        "Save the screen as PNG every 500 ms during the battle, to the debug folder. This takes a lot of disk space.",
        LockMode::LOCK_WHILE_RUNNING,
        true
    )
    , NOTIFICATION_OPPONENT_TEAM("Opponent Team", true, false, ImageAttachmentMode::PNG)
    , NOTIFICATION_MATCH_LOG("Match Log", true, false)
    , NOTIFICATIONS({
        &NOTIFICATION_OPPONENT_TEAM,
        &NOTIFICATION_MATCH_LOG,
        &NOTIFICATION_ERROR_FATAL,
    })
{
    LANGUAGE.set(Language::English);
    PA_ADD_STATIC(LINKS);
    PA_ADD_OPTION(LANGUAGE);
    if (STATIC_GLOBALS.DEVELOPER_MODE){
        PA_ADD_OPTION(SAVE_TRAINING_FRAMES);
    }
    PA_ADD_OPTION(NOTIFICATIONS);
}


void MatchLogger::program(SingleSwitchProgramEnvironment& env, ProControllerContext& context){
    LINKS.clear();
    env.log("Waiting for the team preview...");
    MatchStartWatcher start_watcher(env.console, LANGUAGE);
    wait_until(env.console, context, WallClock::max(), {start_watcher});
    const MatchStart& start = start_watcher.start();
    if (start.team_preview){
        LINKS.show_and_send(
            env, env.console.logger(), NOTIFICATION_OPPONENT_TEAM,
            start.format, start.opponent_team, start.team_preview
        );
    }

    const std::string folder = USER_FILE_PATH() + "PokemonChampions-MatchLogs/";
    const std::string match_name = now_to_filestring();
    const std::string path = folder + match_name + ".txt";
    Filesystem::create_directories(Filesystem::Path(folder));
    FileIO file(Filesystem::Path(path), FileMode::WRITE | FileMode::BINARY);
    if (file.is_open()){
        env.console.log("Match log: " + path);
    }else{
        env.console.log("Unable to write the match log: " + path, COLOR_RED);
    }

    auto log = [&](const std::string& text){
        env.console.log(text, COLOR_BLUE);
        if (file.is_open()){
            //  Flush each time, so that the log is there even if the program is stopped.
            file.write("[" + current_time_to_str() + "] " + text + "\n");
            file.flush();
        }
    };

    std::vector<std::string> opponent_team;
    std::string team;
    for (const std::string& slug : start.opponent_team){
        if (!slug.empty()){
            opponent_team.emplace_back(slug);
            team += "- " + champions_form_display_name(slug) + "\n";
        }
    }
    if (team.empty()){
        team = "(unknown: the battle had already started)\n";
    }
    log("Format: " + battle_format_name(start.format));
    log("Opponent's team:\n" + team);

    MatchWatcher watcher(env.console, LANGUAGE, start.format, opponent_team, log);
    watcher.add_earlier_events(start.events);
    if (SAVE_TRAINING_FRAMES){
        run_until<ProControllerContext>(
            env.console, context,
            [&](ProControllerContext& context){
                const std::string frame_folder = DEBUG_PATH() + "PokemonChampions-MatchLogger/" + match_name + "/";
                while (true){
                    const WallClock next = current_time() + TRAINING_FRAME_PERIOD;
                    const VideoSnapshot screen = env.console.video().snapshot();
                    if (screen){
                        screen->save(frame_folder + now_to_filestring() + ".png");
                    }
                    context.wait_until(next);
                }
            },
            {watcher}
        );
    }else{
        wait_until(env.console, context, WallClock::max(), {watcher});
    }

    const std::string result = watcher.result().empty() ? "(unknown)" : watcher.result();
    const size_t turns = watcher.tracker().turn();
    log(std::format("===== End of the battle =====\n{}Result: {}\nTurns: {}", watcher.tracker().to_str(), result, turns));
    file.close();

    send_program_notification_with_file(
        env, NOTIFICATION_MATCH_LOG,
        COLOR_BLUE,
        "Match Log",
        {
            {"Format", battle_format_name(start.format)},
            {"Opponent's Team", team},
            {"Result", result},
            {"Turns", std::to_string(turns)},
        },
        "",
        path
    );
}



}
}
}
