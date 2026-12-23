/*  Match Start Watcher
 *
 *  From: https://github.com/PokemonAutomation/
 *
 */

#include "Common/Cpp/TestRunners/UnitTestDatabase.h"
#include "CommonFramework/ImageTypes/ImageViewRGB32.h"
#include "Tests/ImageUnitTest.h"
#include "PokemonChampions_BattleHudReader.h"
#include "PokemonChampions_BattleMenuDetector.h"
#include "PokemonChampions_MatchStartWatcher.h"

namespace PokemonAutomation{
namespace NintendoSwitch{
namespace PokemonChampions{

using namespace std::chrono_literals;

namespace{

//  How often to look for the team preview and for the menu.
constexpr std::chrono::milliseconds CHECK_PERIOD = 500ms;

}


MatchStartWatcher::MatchStartWatcher(Logger& logger, Language language)
    : VisualInferenceCallback("MatchStartWatcher")
    , m_logger(logger)
    , m_text_watcher(
        logger, language, BattleFormat::UNKNOWN,
        [this](const BattleEvent& event, WallClock timestamp){ on_event(event, timestamp); }
    )
    , m_popup_watcher(
        logger, language,
        [this](const BattleEvent& event, WallClock timestamp){ on_event(event, timestamp); }
    )
    , m_last_check(WallClock::min())
{}

void MatchStartWatcher::make_overlays(VideoOverlaySet& items) const{
    m_text_watcher.make_overlays(items);
    m_popup_watcher.make_overlays(items);
}

void MatchStartWatcher::on_event(const BattleEvent& event, WallClock timestamp){
    if (event.type == BattleEventType::BATTLE_ENDED){
        //  This was the end of the last match.
        m_start.events.clear();
        return;
    }
    m_start.events.emplace_back(TimedBattleEvent{event, timestamp});
}

bool MatchStartWatcher::process_frame(const ImageViewRGB32& frame, WallClock timestamp){
    if (!frame){
        return false;
    }
    m_text_watcher.process_frame(frame, timestamp);
    m_popup_watcher.process_frame(frame, timestamp);

    if (m_last_check != WallClock::min() && timestamp - m_last_check < CHECK_PERIOD){
        return false;
    }
    m_last_check = timestamp;

    if (is_team_preview(m_logger, frame)){
        //  Anything before this is from another match.
        m_start.events.clear();

        //  The sprites slide in. So read them until they don't change.
        std::array<std::string, TEAM_PREVIEW_SLOTS> team = read_opponent_team(m_logger, frame);
        if (team != m_last_team){
            m_last_team = std::move(team);
            return false;
        }
        m_start.format = read_battle_format(m_logger, frame);
        m_start.opponent_team = std::move(team);
        m_start.team_preview = frame.copy();
        return true;
    }

    if (BattleTurnDetector().detect(frame)){
        const bool doubles =
            detect_battle_plate(frame, BattleSlot::OWN_RIGHT) ||
            detect_battle_plate(frame, BattleSlot::OPPONENT_LEFT);
        m_start.format = doubles ? BattleFormat::DOUBLES : BattleFormat::SINGLES;
        return true;
    }
    return false;
}



//  Show each image for a while. The last one has to be the one that starts the match.
class Test_MatchStartWatcher : public ImageUnitTest{
public:
    //  `expected_events`: `BattleEvent::to_str()` of each one.
    Test_MatchStartWatcher(
        std::string name, std::vector<std::string> images,
        BattleFormat expected_format, bool expected_team_preview, std::vector<std::string> expected_events
    )
        : ImageUnitTest("PokemonChampions::MatchStartWatcher - " + name, std::move(images))
        , m_expected_format(expected_format)
        , m_expected_team_preview(expected_team_preview)
        , m_expected_events(std::move(expected_events))
    {
        m_memory += PADDLE_OCR_SINGLE_LINE_MEMORY_ESTIMATE;
    }

private:
    UnitTestResult run_on_images(
        Logger& logger, CancellableScope&,
        const std::vector<ImageRGB32>& images
    ) const override{
        MatchStartWatcher watcher(logger, Language::English);
        WallClock now = current_time();
        bool started = false;
        for (size_t i = 0; i < images.size(); i++){
            for (size_t c = 0; c < 20 && !started; c++){
                started = watcher.process_frame(images[i], now);
                now += 100ms;
            }
            if (started != (i + 1 == images.size())){
                return started ? "The match started too early." : "The match didn't start.";
            }
        }

        const MatchStart& start = watcher.start();
        if (start.format != m_expected_format){
            return "Wrong format: " + battle_format_name(start.format);
        }
        if ((bool)start.team_preview != m_expected_team_preview){
            return m_expected_team_preview ? "The team preview is missing." : "This isn't a team preview.";
        }
        std::vector<std::string> received;
        std::string str;
        for (const TimedBattleEvent& item : start.events){
            received.emplace_back(item.event.to_str());
            str += "\"" + received.back() + "\" ";
        }
        if (received != m_expected_events){
            return "Received " + str;
        }
        return true;
    }

    const BattleFormat m_expected_format;
    const bool m_expected_team_preview;
    const std::vector<std::string> m_expected_events;
};

void add_tests_MatchStartWatcher(UnitTestDatabase& database){
    const std::string BATTLE = "PokemonChampions/Battle/";
    const std::string PREVIEW = "PokemonChampions/TeamPreviewReader/";
    //  The program was started after the team preview.
    database.add<Test_MatchStartWatcher>(
        "Doubles", std::vector<std::string>{
            BATTLE + "Text_English_8.png", BATTLE + "Popup_English_3.png", BATTLE + "Doubles_5.png",
        },
        BattleFormat::DOUBLES, false,
        std::vector<std::string>{
            "sent-out: \"Anubi\", opponent gengar, opponent kangaskhan",
            "weather-started snow",
            "ability-revealed: own ninetales, snow-warning",
        }
    );
    database.add<Test_MatchStartWatcher>(
        "Singles", std::vector<std::string>{BATTLE + "Singles_1.png"},
        BattleFormat::SINGLES, false, std::vector<std::string>{}
    );
    //  The message is from the last match.
    database.add<Test_MatchStartWatcher>(
        "Team preview", std::vector<std::string>{
            BATTLE + "Text_English_2.png", PREVIEW + "RankedDoubles_1.png",
        },
        BattleFormat::DOUBLES, true, std::vector<std::string>{}
    );
    database.add<Test_MatchStartWatcher>(
        "Last match ended", std::vector<std::string>{
            BATTLE + "Text_English_2.png", BATTLE + "Text_English_5.png", BATTLE + "Singles_1.png",
        },
        BattleFormat::SINGLES, false, std::vector<std::string>{}
    );
}


}
}
}
