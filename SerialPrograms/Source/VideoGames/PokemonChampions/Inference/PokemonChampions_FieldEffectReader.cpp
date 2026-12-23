/*  Field Effect Reader
 *
 *  From: https://github.com/PokemonAutomation/
 *
 */

#include <algorithm>
#include <map>
#include <utility>
#include "Common/Cpp/TestRunners/UnitTestDatabase.h"
#include "CommonFramework/ImageTypes/ImageRGB32.h"
#include "CommonFramework/ImageTypes/ImageViewRGB32.h"
#include "CommonFramework/Logging/Logger.h"
#include "CommonFramework/VideoPipeline/VideoOverlayScopes.h"
#include "CommonTools/Images/BinaryImage_FilterRgb32.h"
#include "CommonTools/OCR/OCR_Routines.h"
#include "Tests/ImageUnitTest.h"
#include "PokemonChampions_BattleTextReader.h"
#include "PokemonChampions_FieldEffectReader.h"

namespace PokemonAutomation{
namespace NintendoSwitch{
namespace PokemonChampions{

namespace{

//  Everything below is in pixels from the top left of the box, on a 1920x1080 screen.
constexpr size_t BOX_WIDTH = 496;
constexpr size_t BOX_HEIGHT = 36;

//  The lamps of the stadium can be right behind the text. They are around 200, and the letters 245.
constexpr int MIN_TEXT_LEVEL = 165;
constexpr int MAX_TEXT_LEVEL = 235;

//  The name starts at the left edge of its part. The number of turns is always at the same place.
constexpr size_t NAME_WIDTH = 430;
constexpr size_t MAX_NAME_START = 14;
constexpr size_t TURNS_LEFT = 442;

//  There can be bright things behind the text, like snowflakes. They are not a part of the name if they
//  are this far from it. The widest space is the Japanese one, which is as wide as a letter.
constexpr size_t MAX_GAP = 30;

constexpr size_t MIN_NAME_PIXELS = 60;
constexpr size_t MIN_TURNS_PIXELS = 60;
constexpr double MAX_TEXT_DENSITY = 0.45;

//  If a text can't be read, try again after this. Something may have been behind it.
constexpr std::chrono::milliseconds RETRY_DELAY(300);
constexpr size_t MAX_ATTEMPTS = 3;


struct EffectText{
    ImageRGB32 image;                   //  The box.
    PackedBinaryMatrix matrix;          //  The white pixels of it.
    //  The name, and then the number of turns if there is one. Empty if there is no text.
    std::vector<ImagePixelBox> parts;
};

size_t count_pixels(const PackedBinaryMatrix& matrix, size_t min_x, size_t max_x){
    size_t pixels = 0;
    for (size_t y = 0; y < matrix.height(); y++){
        for (size_t x = min_x; x < max_x; x++){
            pixels += matrix.get(x, y);
        }
    }
    return pixels;
}
bool is_text(size_t pixels, size_t min_pixels, size_t width){
    return pixels >= min_pixels && pixels <= MAX_TEXT_DENSITY * width * BOX_HEIGHT;
}

EffectText find_effect_text(const ImageViewRGB32& screen){
    EffectText text;
    text.image = extract_box_reference(screen, field_effect_box()).scale_to(BOX_WIDTH, BOX_HEIGHT);
    text.matrix = compress_rgb32_to_binary_range(text.image, 0xffc0c0c0, 0xffffffff);

    size_t name_end = 0;
    for (size_t x = 0; x < NAME_WIDTH && x <= (name_end == 0 ? MAX_NAME_START : name_end + MAX_GAP); x++){
        if (count_pixels(text.matrix, x, x + 1) > 0){
            name_end = x + 1;
        }
    }
    if (!is_text(count_pixels(text.matrix, 0, name_end), MIN_NAME_PIXELS, name_end)){
        return text;
    }
    text.parts.emplace_back(0, 0, name_end, BOX_HEIGHT);

    if (is_text(count_pixels(text.matrix, TURNS_LEFT, BOX_WIDTH), MIN_TURNS_PIXELS, BOX_WIDTH - TURNS_LEFT)){
        text.parts.emplace_back(TURNS_LEFT, 0, BOX_WIDTH, BOX_HEIGHT);
    }
    return text;
}

//  Read e.g. "4/5".
bool read_turns(const std::string& text, FieldEffectTurns& effect){
    std::vector<int> digits;
    for (char ch : text){
        if (ch >= '0' && ch <= '9'){
            digits.emplace_back(ch - '0');
        }
    }
    if (digits.size() != 2 || digits[0] == 0 || digits[0] > digits[1]){
        return false;
    }
    effect.turns = digits[0];
    effect.total_turns = digits[1];
    return true;
}

//  `all_read` is false if there is a number of turns, but it can't be read.
std::optional<FieldEffectTurns> read_effect_text(
    Logger& logger, Language language, const EffectText& text, bool& all_read
){
    all_read = false;
    if (text.parts.empty()){
        return std::nullopt;
    }

    auto read = [&](Language part_language, const ImagePixelBox& part){
        const size_t PADDING = 8;
        ImagePixelBox box(part.min_x, part.min_y, part.max_x + PADDING, part.max_y);
        box.clip(BOX_WIDTH, BOX_HEIGHT);
        return OCR::ocr_read(part_language, white_text_to_black(
            extract_box_reference(text.image, box), false, MIN_TEXT_LEVEL, MAX_TEXT_LEVEL
        ));
    };

    std::string str = read(language, text.parts[0]);
    const std::optional<FieldEffect> effect = BattleTextParser::instance().parse_field_effect(language, str);
    if (!effect){
        logger.log("Field effect: \"" + str + "\" -> Not an effect.", LogLevel::Warning);
        return std::nullopt;
    }

    FieldEffectTurns ret{*effect};
    all_read = true;
    if (text.parts.size() > 1){
        const std::string turns = read(Language::English, text.parts[1]);
        all_read = read_turns(turns, ret);
        str += " " + turns;
    }
    logger.log("Field effect: \"" + str + "\" -> " + ret.to_str(), all_read ? LogLevel::Info : LogLevel::Warning);
    return ret;
}

}



std::string FieldEffectTurns::to_str() const{
    static const std::map<FieldEffect::Type, std::string> TYPES{
        {FieldEffect::Type::WEATHER,    "weather"},
        {FieldEffect::Type::TERRAIN,    "terrain"},
        {FieldEffect::Type::FIELD,      "field"},
        {FieldEffect::Type::SIDE,       "side"},
    };
    std::string ret = TYPES.at(effect.type) + " " + effect.value;
    if (turns > 0){
        ret += ": " + std::to_string(turns) + "/" + std::to_string(total_turns);
    }
    return ret;
}

ImageFloatBox field_effect_box(){
    return ImageFloatBox(330. / 1920, 46. / 1080, BOX_WIDTH / 1920., BOX_HEIGHT / 1080.);
}

std::optional<FieldEffectTurns> read_field_effect(
    Logger& logger, Language language, const ImageViewRGB32& screen
){
    if (!screen){
        return std::nullopt;
    }
    bool all_read;
    return read_effect_text(logger, language, find_effect_text(screen), all_read);
}



FieldEffectWatcher::FieldEffectWatcher(Logger& logger, Language language, EffectCallback on_effect)
    : VisualInferenceCallback("FieldEffectWatcher")
    , m_logger(logger)
    , m_language(language)
    , m_on_effect(std::move(on_effect))
{}

void FieldEffectWatcher::make_overlays(VideoOverlaySet& items) const{
    items.add(COLOR_GREEN, field_effect_box());
}

bool FieldEffectWatcher::process_frame(const ImageViewRGB32& frame, WallClock timestamp){
    if (!frame){
        return false;
    }

    EffectText text = find_effect_text(frame);
    if (text.parts.empty()){
        m_last_text.clear();
        m_attempts = 0;
        return false;
    }

    //  The text slides in and fades in. So wait until it stops changing before reading it.
    const bool same = is_same_battle_text(text.matrix, text.parts, m_last_matrix, m_last_text);
    m_last_matrix = text.matrix.copy();
    m_last_text = text.parts;
    if (!same){
        m_attempts = 0;
        return false;
    }
    if (m_attempts >= MAX_ATTEMPTS || (m_attempts > 0 && timestamp - m_last_attempt < RETRY_DELAY)){
        return false;
    }
    m_attempts++;
    m_last_attempt = timestamp;

    bool all_read;
    const std::optional<FieldEffectTurns> effect = read_effect_text(m_logger, m_language, text, all_read);
    if (effect && (all_read || m_attempts >= MAX_ATTEMPTS)){
        m_attempts = MAX_ATTEMPTS;
        m_on_effect(*effect, timestamp);
    }
    return false;
}



class Test_FieldEffectReader : public ImageUnitTest{
public:
    //  `expected`: `FieldEffectTurns::to_str()`. Empty if there is no effect.
    Test_FieldEffectReader(const std::string& image, Language language, std::string expected)
        : ImageUnitTest("PokemonChampions::FieldEffectReader - " + image, {image})
        , m_language(language)
        , m_expected(std::move(expected))
    {
        m_memory += PADDLE_OCR_SINGLE_LINE_MEMORY_ESTIMATE;
    }

private:
    UnitTestResult run_on_images(
        Logger& logger, CancellableScope&,
        const std::vector<ImageRGB32>& images
    ) const override{
        const std::optional<FieldEffectTurns> effect = read_field_effect(logger, m_language, images[0]);
        const std::string received = effect ? effect->to_str() : "";
        if (received != m_expected){
            return "Expected \"" + m_expected + "\", received \"" + received + "\"";
        }
        return true;
    }

    const Language m_language;
    const std::string m_expected;
};

void add_tests_FieldEffectReader(UnitTestDatabase& database){
    auto add = [&](const std::string& image, std::string expected){
        database.add<Test_FieldEffectReader>(
            "PokemonChampions/Battle/" + image, Language::English, std::move(expected)
        );
    };
    add("Doubles_1.png", "weather snow: 4/5");
    add("Doubles_5.png", "weather snow: 5/5");
    add("Doubles_8.png", "field trick-room: 4/5");
    add("Doubles_9.png", "terrain psychic: 4/5");
    //  The menu to choose a target.
    add("Doubles_10.png", "side aurora-veil: 7/8");
    add("Doubles_11.png", "field trick-room: 2/5");
    //  It is fading out.
    add("Doubles_2.png", "");
    add("Doubles_4.png", "");
    add("Doubles_7.png", "");
    add("Singles_4.png", "");
    add("Text_English_1.png", "");
}


}
}
}
