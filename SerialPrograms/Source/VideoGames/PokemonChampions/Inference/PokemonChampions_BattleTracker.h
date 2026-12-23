/*  Battle Tracker
 *
 *  From: https://github.com/PokemonAutomation/
 *
 *  Keep track of the state of a battle: put together the messages from `BattleTextReader`, the popups
 *  from `BattlePopupReader` and the plates from `BattleHudReader`.
 *
 *  It only knows what was on the screen. So it doesn't have, for example, an item that didn't do
 *  anything yet.
 */

#ifndef PokemonAutomation_PokemonChampions_BattleTracker_H
#define PokemonAutomation_PokemonChampions_BattleTracker_H

#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include "PokemonChampions_BattleFormatReader.h"
#include "PokemonChampions_BattleHudReader.h"
#include "PokemonChampions_BattleTextParser.h"
#include "PokemonChampions_FieldEffectReader.h"

namespace PokemonAutomation{

class UnitTestDatabase;

namespace NintendoSwitch{
namespace PokemonChampions{


struct TrackedPokemon{
    //  Unique in the battle. It stays the same when more is found out about the Pokemon.
    size_t id = 0;

    //  Slugs. `species` is empty as long as only the nickname is known.
    std::string species;
    std::string form;
    std::string nickname;
    //  What the nickname could be if it isn't one, but a name that was misread.
    std::string species_guess;

    //  It was sent out at least once.
    bool seen = false;
    bool fainted = false;
    //  It is on the field. `slot` is where, if its plate was on the screen since it was sent out.
    bool active = false;
    std::optional<BattleSlot> slot;

    //  Negative if unknown.
    double hp_ratio = -1;
    int hp = -1;
    int max_hp = -1;
    StatusCondition status = StatusCondition::NONE;

    //  The game can only tell a few forms apart by their sprite. So `form` can miss the Mega.
    bool mega = false;

    //  These end when it leaves the field.
    std::map<std::string, int> stat_stages;     //  Without the ones at 0.
    std::set<std::string> conditions;
    //  For the ones that end when another Pokemon leaves the field: the `id` of that Pokemon, if it is known.
    std::map<std::string, size_t> condition_sources;

    //  What it revealed so far.
    std::vector<std::string> moves;
    std::string item;
    bool item_lost = false;
    std::string ability;
    std::string last_move;

    //  In English, e.g. "Mega Garchomp" or "Garchomp (Rex)".
    std::string display_name() const;
    //  e.g. "120/183 (66%)" for yours and "66%" for the opponent's.
    std::string hp_to_str() const;
    //  One line with everything that is known.
    std::string to_str() const;

    //  It left the field.
    void leave();
};


//  Weather, terrain, Trick Room, Tailwind, Spikes...
struct TrackedEffect{
    int layers = 1;
    //  The last turn that it is there. 0 if this isn't known.
    size_t last_turn = 0;
    int total_turns = 0;
};
//  By slug.
using TrackedEffects = std::map<std::string, TrackedEffect>;


struct TrackedSide{
    std::vector<TrackedPokemon> pokemon;
    TrackedEffects effects;
};


class BattleTracker{
public:
    //  `opponent_team`: form slugs from the team preview. Leave out the ones that aren't known.
    BattleTracker(BattleFormat format, const std::vector<std::string>& opponent_team);

    //  It is your turn to choose what to do. Returns the number of the turn, from 1.
    size_t start_turn();
    size_t turn() const{ return m_turn; }

    void apply(const BattleEvent& event);

    //  Put a Pokemon in the slot that its plate is in.
    //  `name`: the name on the plate. It is only useful if needs_name().
    //  Returns the Pokemon, or nullptr if the plate isn't enough to tell which one it is.
    const TrackedPokemon* apply(BattleSlot slot, const BattlePokemon& pokemon, const std::string& name = "");

    //  An effect that a menu shows. Its turns are the ones that are left in turn(). So if the next turn
    //  is about to start, call start_turn() first.
    //  Returns a line for the log, or nothing if this isn't new.
    std::string apply(const FieldEffectTurns& shown);

    //  Every plate is on the screen: the Pokemon that aren't there are not on the field.
    void set_active_slots(const BattleHud& hud);

    //  There is a Pokemon on this side with a nickname that isn't linked to a species yet.
    //  The name on its plate helps to find out.
    bool needs_name(BattleSide side) const;

    const TrackedSide& side(BattleSide side) const{ return m_sides[side == BattleSide::OPPONENT]; }

    //  At most one.
    const TrackedEffects& weather() const{ return m_weather; }
    const TrackedEffects& terrain() const{ return m_terrain; }
    //  The other effects on the whole field.
    const TrackedEffects& field_effects() const{ return m_field_effects; }

    //  Same as `BattleEvent::value` for `BATTLE_ENDED`. Empty until the game says it.
    const std::string& result() const{ return m_result; }
    //  "win" or "loss" if one side has no Pokemon left. Empty otherwise, or if the format is unknown.
    std::string result_from_faints() const;

    //  The whole state, on several lines.
    std::string to_str() const;

private:
    TrackedSide& side(BattleSide side){ return m_sides[side == BattleSide::OPPONENT]; }

    TrackedPokemon& add_pokemon(BattleSide side, TrackedPokemon pokemon);

    TrackedPokemon* find_species(BattleSide side, const std::string& species);
    TrackedPokemon* find_nickname(BattleSide side, const std::string& nickname);
    //  Find the Pokemon that a message is about. Adds it if it is new.
    //  Returns nullptr if there is no name, or if the message doesn't tell its side.
    //  `sent_out`: the message is about a Pokemon that comes in. So it isn't the one on the field.
    TrackedPokemon* find(const BattleEventName* name, bool sent_out = false);
    //  The only one on the field in Singles. nullptr in Doubles.
    TrackedPokemon* singles_active(BattleSide side);

    //  Find the Pokemon that is on the plate.
    TrackedPokemon* find_plate(BattleSlot slot, const BattlePokemon& pokemon, const std::string& name);

    //  The Pokemon with this nickname is of this species.
    static void set_nickname(TrackedPokemon& pokemon, const TrackedPokemon& unknown);
    //  Add what is known about a Pokemon that only had a nickname.
    static void merge(TrackedPokemon& pokemon, const TrackedPokemon& unknown);

    void send_out(BattleSide side, TrackedPokemon& pokemon);
    //  It left the field. This also ends what it did to the others, like trapping them: there is no
    //  message for that.
    void leave(TrackedPokemon& pokemon);
    //  The `id` of the Pokemon that this condition comes from.
    std::optional<size_t> find_condition_source(const BattleEvent& event);

    //  e.g. "Aurora Veil 7/8" or "Spikes x2"
    std::string effect_to_str(const std::string& name, const TrackedEffect& effect) const;

    void apply_pokemon(const BattleEvent& event, TrackedPokemon& pokemon);
    void apply_item(const BattleEvent& event);
    void apply_stats(const BattleEvent& event);

private:
    const BattleFormat m_format;

    size_t m_turn = 0;
    size_t m_next_id = 0;
    //  The `id` of the Pokemon that used the last move of this turn.
    std::optional<size_t> m_last_user;
    std::array<TrackedSide, 2> m_sides;
    TrackedEffects m_weather;
    TrackedEffects m_terrain;
    TrackedEffects m_field_effects;
    std::string m_result;
};


void add_tests_BattleTracker(UnitTestDatabase& database);


}
}
}
#endif
