/*  Match Watcher
 *
 *  From: https://github.com/PokemonAutomation/
 *
 *  Follow a whole battle, and describe what happens.
 *
 */

#ifndef PokemonAutomation_PokemonChampions_MatchWatcher_H
#define PokemonAutomation_PokemonChampions_MatchWatcher_H

#include <array>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "CommonFramework/ImageTypes/ImageRGB32.h"
#include "CommonFramework/Language.h"
#include "CommonTools/InferenceCallbacks/VisualInferenceCallback.h"
#include "PokemonChampions_BattleFormatReader.h"
#include "PokemonChampions_BattleHudReader.h"
#include "PokemonChampions_BattleMenuDetector.h"
#include "PokemonChampions_BattlePopupReader.h"
#include "PokemonChampions_BattleTextReader.h"
#include "PokemonChampions_BattleTracker.h"
#include "PokemonChampions_FieldEffectReader.h"

namespace PokemonAutomation{

class Logger;
class UnitTestDatabase;

namespace NintendoSwitch{
namespace PokemonChampions{


//  An event, and when it was on the screen.
struct TimedBattleEvent{
    BattleEvent event;
    WallClock timestamp;
};


//  Start it before the battle, or during it. It stops the inference session when the battle is over.
class MatchWatcher : public VisualInferenceCallback{
public:
    //  Called for each thing that happens, and with the whole state at the start of each turn.
    //  The text can be on several lines. It is called from the thread that runs the inference.
    using LogCallback = std::function<void(const std::string& text)>;

    //  `opponent_team`: form slugs from the team preview. Leave out the ones that aren't known.
    MatchWatcher(
        Logger& logger, Language language,
        BattleFormat format, const std::vector<std::string>& opponent_team,
        LogCallback on_log
    );

    //  What happened in this battle before the first frame. Call this before the inference session.
    void add_earlier_events(const std::vector<TimedBattleEvent>& events);

    virtual void make_overlays(VideoOverlaySet& items) const override;
    virtual bool process_frame(const ImageViewRGB32& frame, WallClock timestamp) override;

    //  Only use these when the inference session is over.
    const BattleTracker& tracker() const{ return m_tracker; }
    //  e.g. "win". Empty if it isn't known. See `BattleEventType::BATTLE_ENDED`.
    std::string result() const;

private:
    void on_event(BattleEvent event, WallClock timestamp);
    void on_effect(const FieldEffectTurns& effect, WallClock timestamp);
    //  If the first message with the opponent's name has nothing readable there, ignore what the OCR
    //  makes of it in the other messages.
    void check_opponent_name(BattleEvent& event);

    //  Read the plates that changed.
    void watch_plates(const ImageViewRGB32& frame, WallClock timestamp);
    void apply_plate(const ImageViewRGB32& frame, BattleSlot slot, const BattlePokemon& pokemon);
    //  Read a plate that went away before it was read.
    void read_missed_plate(BattleSlot slot);

    void watch_turn(const ImageViewRGB32& frame, WallClock timestamp);
    bool is_over(const ImageViewRGB32& frame, WallClock timestamp);

private:
    struct Plate{
        std::optional<double> hp_ratio;
        WallClock stable_since;
        bool read = false;
        //  It is on `m_unread_frame`, and it wasn't read yet.
        bool on_unread_frame = false;
    };

    Logger& m_logger;
    const Language m_language;
    const BattleFormat m_format;
    const LogCallback m_on_log;

    BattleTracker m_tracker;
    BattleTextWatcher m_text_watcher;
    BattlePopupWatcher m_popup_watcher;
    FieldEffectWatcher m_effect_watcher;
    BattleTurnDetector m_turn_detector;

    std::array<Plate, 4> m_plates;
    WallClock m_last_plate_check;
    //  The frame of the last plate check. Only kept if there is a plate on it that wasn't read yet.
    ImageRGB32 m_unread_frame;
    //  The plates can be out of date before this.
    WallClock m_plates_ready;
    //  The last HP and status in the log, for each Pokemon.
    std::map<std::pair<BattleSide, std::string>, std::string> m_logged;

    //  Something happened since the last turn started.
    bool m_turn_over = true;
    std::optional<WallClock> m_menu_since;
    //  What the menus showed since the last turn is over.
    std::vector<std::pair<WallClock, FieldEffectTurns>> m_next_turn_effects;

    //  Unknown until there is a message with the opponent's name.
    std::optional<bool> m_opponent_name_readable;

    //  The last time that something from a battle was on the screen.
    std::optional<WallClock> m_last_seen;
    bool m_in_battle = false;
    WallClock m_last_preview_check;
    //  The battle is over, but the game didn't say who won yet.
    std::optional<WallClock> m_waiting_for_result_since;
};


void add_tests_MatchWatcher(UnitTestDatabase& database);


}
}
}
#endif
