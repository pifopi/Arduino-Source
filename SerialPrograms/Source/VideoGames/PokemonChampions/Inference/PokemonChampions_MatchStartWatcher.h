/*  Match Start Watcher
 *
 *  From: https://github.com/PokemonAutomation/
 *
 *  Wait for a match to start, and read what is on the screen before `MatchWatcher` can take over.
 */

#ifndef PokemonAutomation_PokemonChampions_MatchStartWatcher_H
#define PokemonAutomation_PokemonChampions_MatchStartWatcher_H

#include <array>
#include <string>
#include <vector>
#include "CommonFramework/ImageTypes/ImageRGB32.h"
#include "CommonFramework/Language.h"
#include "CommonTools/InferenceCallbacks/VisualInferenceCallback.h"
#include "PokemonChampions_BattleFormatReader.h"
#include "PokemonChampions_BattlePopupReader.h"
#include "PokemonChampions_BattleTextReader.h"
#include "PokemonChampions_MatchWatcher.h"
#include "PokemonChampions_TeamPreviewReader.h"

namespace PokemonAutomation{

class Logger;
class UnitTestDatabase;

namespace NintendoSwitch{
namespace PokemonChampions{


struct MatchStart{
    BattleFormat format = BattleFormat::UNKNOWN;

    //  Form slugs. The ones that can't be read are empty.
    std::array<std::string, TEAM_PREVIEW_SLOTS> opponent_team;
    //  Empty if the battle had already started.
    ImageRGB32 team_preview;

    //  If the battle had already started: what happened before the first menu that was seen.
    //  Give this to `MatchWatcher`.
    std::vector<TimedBattleEvent> events;
};


//  It stops the inference session when the team preview or the menu of a turn is on the screen.
//
//  Only the menu tells the format of a battle that has already started. But there are messages before
//  it, like who was sent out and the weather. So this keeps them.
class MatchStartWatcher : public VisualInferenceCallback{
public:
    MatchStartWatcher(Logger& logger, Language language);

    virtual void make_overlays(VideoOverlaySet& items) const override;
    virtual bool process_frame(const ImageViewRGB32& frame, WallClock timestamp) override;

    //  Only use this when the inference session is over.
    const MatchStart& start() const{ return m_start; }

private:
    void on_event(const BattleEvent& event, WallClock timestamp);

private:
    Logger& m_logger;
    BattleTextWatcher m_text_watcher;
    BattlePopupWatcher m_popup_watcher;

    WallClock m_last_check;
    std::array<std::string, TEAM_PREVIEW_SLOTS> m_last_team;

    MatchStart m_start;
};


void add_tests_MatchStartWatcher(UnitTestDatabase& database);


}
}
}
#endif
