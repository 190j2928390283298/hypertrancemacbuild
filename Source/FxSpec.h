// Every effect and every control it has, in one table. Parameters, sound and screen all read this.
//
// The rack has ten units, A to J. Each can hold any effect. A unit starts out with the effect it always held in
// versions 1 to 7 (its "home" effect) and then uses that effect's own parameters (fx_dist_drive and so on), so older
// projects, presets and automation keep working. With any other effect it uses its twenty general controls
// (fx_a_c1 to fx_a_c20), which run 0..1 and take their meaning from this table.
#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <vector>

namespace ht
{
constexpr int kNumFx = 10, kFxControls = 20, kFirstFxControls = 12;       // the first twelve general controls existed in version 8
enum FxId { fxDist, fxEq, fxFilter, fxChorus, fxFlanger, fxPhaser, fxDelay, fxReverb, fxComp, fxWiden, fxEmpty };

using FxOrder = std::array<int, kNumFx>;                 // which unit comes first, second and so on. A unit is named by its home effect
constexpr FxOrder kDefaultFxOrder { fxDist, fxComp, fxEq, fxFilter, fxPhaser, fxFlanger, fxChorus, fxWiden, fxDelay, fxReverb };
inline int unitLetter (int unit) { for (int i = 0; i < kNumFx; ++i) if (kDefaultFxOrder[(size_t) i] == unit) return i; return 0; }      // 0 for A
inline juce::String unitName (int unit) { return juce::String::charToString ((juce::juce_wchar) ('A' + unitLetter (unit))); }

struct FxControl
{
    enum Type { Float, Choice, Bool };
    const char* id; const char* name; const char* label;           // name: for the host. label: under the knob
    Type type;
    float min, max, def, centre;                                   // centre == 0: linear
    juce::StringArray items;
    int version;                                                   // the version that introduced it

    float skew() const { return centre > 0 ? std::log (0.5f) / std::log ((centre - min) / (max - min)) : 1.0f; }       // as juce::NormalisableRange
    float toReal (float v01) const
    {
        if (type != Float) return std::round (juce::jlimit (0.0f, 1.0f, v01) * max);
        const float t = juce::jlimit (0.0f, 1.0f, v01);
        return min + (max - min) * (centre > 0 && t > 0 ? std::exp (std::log (t) / skew()) : t);
    }
    float to01 (float real) const
    {
        const float t = juce::jlimit (0.0f, 1.0f, (real - min) / (max - min));
        return centre > 0 && t > 0 ? std::pow (t, skew()) : t;
    }
};
struct FxType
{
    const char* prefix; const char* name; const char* hostName;
    int main, mix;                                                 // the controls that "FX A main" and "FX A mix" move
    std::vector<FxControl> controls;
    int find (const juce::String& id) const { for (size_t i = 0; i < controls.size(); ++i) if (id == controls[i].id) return (int) i; return -1; }
};

namespace choices
{
    inline juce::StringArray divisions() { return { "4/1", "2/1", "1/1", "1/2", "1/4", "1/8", "1/8T", "1/8D", "1/16", "1/16T", "1/32" }; }
}

// The order of the first four never changes: it is stored in presets.
enum DistType { dtSoft, dtHard, dtFold, dtCrush, dtTube, dtTransistor, dtDiode, dtAsym, dtHalf, dtFull, dtHarmonics, dtBits, dtRate, dtMultiband, dtDigital, dtGrind, dtFuzz, kNumDist };
struct DistInfo { const char* name; const char* group; const char* extra[3]; float def[3]; const char* help; bool bias, threshold; };       // extra: the controls only this type has
inline const DistInfo& distInfo (int type)
{
    static const DistInfo info[kNumDist] =
    {
        { "Soft clip",   "Clipping", {}, { .5f, .5f, .5f }, "Rounds peaks off smoothly. Warm, safe and dense.", true, true },
        { "Hard clip",   "Clipping", {}, { .5f, .5f, .5f }, "Cuts peaks off flat. Bright and punchy.", true, true },
        { "Wavefold",    "Shaping",  {}, { .5f, .5f, .5f }, "Folds peaks back down again and again. Metallic and vocal.", true, false },
        { "Crush",       "Digital",  {}, { .5f, .5f, .5f }, "Fewer bits and a lower sample rate together, both from Drive.", false, false },
        { "Tube",        "Analog",   { "Sag", nullptr, nullptr }, { .35f, .5f, .5f }, "A triode stage that leans over as it is pushed. Adds even harmonics; Sag lets loud notes breathe.", true, false },
        { "Transistor",  "Analog",   { "Crossover", nullptr, nullptr }, { .12f, .5f, .5f }, "A push-pull transistor stage. Gritty at the edges; Crossover adds a rasp around zero.", true, false },
        { "Diode",       "Analog",   { "Warmth", nullptr, nullptr }, { .35f, .5f, .5f }, "Two diodes and a capacitor, solved as a circuit. Creamy, and darker with Warmth.", true, false },
        { "Asymmetric",  "Clipping", { "Balance", nullptr, nullptr }, { .7f, .5f, .5f }, "Clips one side hard and the other softly. Balance chooses which. Hollow and brassy.", true, true },
        { "Half-wave",   "Rectify",  { "Blend", nullptr, nullptr }, { .8f, .5f, .5f }, "Removes the lower half of the wave. Raw and nasal.", false, true },
        { "Full-wave",   "Rectify",  { "Blend", nullptr, nullptr }, { .8f, .5f, .5f }, "Flips the lower half up, which doubles the pitch. Octave-up aggression.", false, true },
        { "Harmonics",   "Shaping",  { "Harmonic", "Spread", nullptr }, { .30f, .25f, .5f }, "Adds chosen harmonics with a polynomial curve. Harmonic picks which; Spread adds its neighbors.", false, false },
        { "Bitcrush",    "Digital",  { "Bits", "Dither", nullptr }, { .30f, 0, .5f }, "Lowers the resolution. Steps you can hear, down to a single bit.", false, false },
        { "Rate reduce", "Digital",  { "Rate", "Jitter", nullptr }, { .45f, 0, .5f }, "Lowers the sample rate without filtering, so harmonics fold back as metallic tones.", false, false },
        { "Multiband",   "Heavy",    { "Low", "Mid", "High" }, { .35f, .7f, .55f }, "Splits the sound at 180 Hz and 2.2 kHz and distorts each part on its own. The bass stays solid.", false, false },
        { "Overflow",    "Digital",  { "Mangle", nullptr, nullptr }, { .2f, .5f, .5f }, "Wraps round like a number that is too big, then scrambles bits with Mangle. Brutal.", false, false },
        { "Reese grind", "Heavy",    { "Sub split", "Crunch", nullptr }, { .35f, .6f, .5f }, "Keeps the sub clean and drives the rest through two stages with a scoop between them. Made for Reese basses.", false, false },
        { "Fuzz",        "Heavy",    { "Gate", "Octave", nullptr }, { .15f, .3f, .5f }, "Nearly square, with a gate that spits as notes die away and an octave above mixed in.", true, false },
    };
    return info[juce::jlimit (0, kNumDist - 1, type)];
}
inline juce::StringArray distNames() { juce::StringArray n; for (int i = 0; i < kNumDist; ++i) n.add (distInfo (i).name); return n; }

inline const FxType& fxType (int id)
{
    using C = FxControl; constexpr auto F = C::Float; constexpr auto M = C::Choice; constexpr auto B = C::Bool;
    static const auto mod = [] (float rate, float depth, float fb) -> std::vector<C>
    { return { { "rate", "Rate", "Rate", F, 0.02f, 8, rate, 1, {}, 1 }, { "depth", "Depth", "Depth", F, 0, 1, depth, 0, {}, 1 }, { "fb", "Feedback", "Feedback", F, 0, 0.95f, fb, 0, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 0.5f, 0, {}, 1 } }; };
    static const std::array<FxType, kNumFx + 1> types
    { {
        { "fx_dist_", "Distortion", "Distortion", 1, 3, {
            { "type", "Type", "", M, 0, kNumDist - 1, 0, 0, distNames(), 1 }, { "drive", "Drive", "Drive", F, 0, 1, 0.3f, 0, {}, 1 }, { "tone", "Tone", "Tone", F, 0, 1, 0.8f, 0, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 1, 0, {}, 1 },
            { "bias", "Bias", "Bias", F, -1, 1, 0, 0, {}, 3 }, { "thr", "Threshold", "Threshold", F, -30, 0, 0, 0, {}, 3 }, { "out", "Output", "Output", F, -24, 24, 0, 0, {}, 3 }, { "os", "Oversampling", "", M, 0, 3, 2, 0, { "1x", "2x", "4x", "8x" }, 3 },
            { "x1", "Character 1", "", F, 0, 1, 0.5f, 0, {}, 3 }, { "x2", "Character 2", "", F, 0, 1, 0.5f, 0, {}, 3 }, { "x3", "Character 3", "", F, 0, 1, 0.5f, 0, {}, 3 } } },
        { "fx_eq_", "EQ", "EQ", 2, 7, {
            { "lg", "Low gain", "Low", F, -18, 18, 0, 0, {}, 1 }, { "lf", "Low freq", "Low Hz", F, 30, 600, 120, 150, {}, 1 }, { "mg", "Mid gain", "Mid", F, -18, 18, 0, 0, {}, 1 }, { "mf", "Mid freq", "Mid Hz", F, 100, 8000, 1000, 1000, {}, 1 },
            { "mq", "Mid Q", "Mid Q", F, 0.2f, 8, 0.8f, 1.2f, {}, 1 }, { "hg", "High gain", "High", F, -18, 18, 0, 0, {}, 1 }, { "hf", "High freq", "High Hz", F, 1500, 16000, 7000, 6000, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 1, 0, {}, 1 } } },
        { "fx_flt_", "Filter", "FX Filter", 1, 3, {
            { "type", "Type", "", M, 0, 1, 0, 0, { "Low pass", "High pass" }, 1 }, { "freq", "Freq", "Freq", F, 20, 20000, 8000, 700, {}, 1 }, { "res", "Res", "Reso", F, 0, 1, 0.1f, 0, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 1, 0, {}, 1 } } },
        { "fx_cho_", "Chorus", "Chorus", 1, 3, mod (0.6f, 0.5f, 0) },
        { "fx_fla_", "Flanger", "Flanger", 1, 3, mod (0.2f, 0.7f, 0.5f) },
        { "fx_pha_", "Phaser", "Phaser", 1, 3, mod (0.3f, 0.8f, 0.4f) },
        { "fx_dly_", "Delay", "Delay", 3, 6, {
            { "sync", "Sync", "Sync", B, 0, 1, 1, 0, {}, 1 }, { "time", "Time ms", "Time", F, 1, 2000, 350, 350, {}, 1 }, { "div", "Division", "", M, 0, 10, 7, 0, choices::divisions(), 1 }, { "fb", "Feedback", "Feedback", F, 0, 0.95f, 0.4f, 0, {}, 1 },
            { "tone", "Tone", "Tone", F, 0, 1, 0.6f, 0, {}, 1 }, { "pp", "Ping-pong", "Ping-pong", B, 0, 1, 1, 0, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 0.3f, 0, {}, 1 } } },
        { "fx_rev_", "Reverb", "Reverb", 0, 3, {
            { "size", "Size", "Size", F, 0, 1, 0.6f, 0, {}, 1 }, { "decay", "Decay", "Decay", F, 0.2f, 15, 2.5f, 2.5f, {}, 1 }, { "damp", "Damping", "Damping", F, 0, 1, 0.4f, 0, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 0.25f, 0, {}, 1 },
            { "lg", "EQ low", "EQ low", F, -18, 18, 0, 0, {}, 6 }, { "mg", "EQ mid", "EQ mid", F, -18, 18, 0, 0, {}, 6 }, { "hg", "EQ high", "EQ high", F, -18, 18, 0, 0, {}, 6 } } },
        { "fx_cmp_", "Compressor", "Compressor", 0, 5, {
            { "thr", "Threshold", "Threshold", F, -48, 0, -18, 0, {}, 1 }, { "ratio", "Ratio", "Ratio", F, 1, 20, 4, 4, {}, 1 }, { "att", "Attack ms", "Attack", F, 0.1f, 100, 8, 10, {}, 1 }, { "rel", "Release ms", "Release", F, 10, 1000, 120, 150, {}, 1 },
            { "gain", "Makeup", "Makeup", F, 0, 24, 3, 0, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 1, 0, {}, 1 },
            { "mode", "Mode", "", M, 0, 2, 0, 0, { "Classic", "Multiband", "OTT" }, 6 }, { "depth", "Depth", "Depth", F, 0, 1, 0.5f, 0, {}, 6 }, { "up", "Upward", "Upward", F, 0, 1, 1, 0, {}, 6 }, { "down", "Downward", "Downward", F, 0, 1, 1, 0, {}, 6 },
            { "lx", "Low crossover", "Low split", F, 40, 800, 120, 160, {}, 6 }, { "hx", "High crossover", "High split", F, 1000, 10000, 2500, 3000, {}, 6 },
            { "la", "Low amount", "Low comp", F, 0, 1, 1, 0, {}, 6 }, { "ma", "Mid amount", "Mid comp", F, 0, 1, 1, 0, {}, 6 }, { "ha", "High amount", "High comp", F, 0, 1, 1, 0, {}, 6 },
            { "lg", "Low gain", "Low", F, -18, 18, 0, 0, {}, 6 }, { "mg", "Mid gain", "Mid", F, -18, 18, 0, 0, {}, 6 }, { "hg", "High gain", "High", F, -18, 18, 0, 0, {}, 6 }, { "out", "Output", "Output", F, -24, 24, 0, 0, {}, 6 } } },
        { "fx_wid_", "Widener", "Widener", 0, 2, {
            { "width", "Width", "Width", F, 0, 2, 1.4f, 0, {}, 1 }, { "haas", "Haas ms", "Haas", F, 0, 20, 0, 0, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 1, 0, {}, 1 } } },
        { "fx_none_", "Empty", "Empty", -1, -1, {} },
    } };
    return types[(size_t) juce::jlimit (0, (int) fxEmpty, id)];
}
inline juce::StringArray fxNames() { juce::StringArray n; for (int i = 0; i <= fxEmpty; ++i) n.add (fxType (i).name); return n; }
inline int fxTypeForPrefix (const juce::String& prefix) { for (int i = 0; i < kNumFx; ++i) if (prefix == fxType (i).prefix) return i; return -1; }

enum CompMode { cmClassic, cmMultiband, cmOtt };

// How a value reads on a knob. The three character controls of the distortion depend on its type.
inline juce::String distExtraText (int type, int which, float v)
{
    if (which == 0) switch (type)
    {
        case dtHarmonics: return "No. " + juce::String (2 + juce::roundToInt (v * 10));
        case dtBits:      return juce::String (1 + 11 * v, 1) + " bit";
        case dtRate:      { const float hz = 400.0f * std::pow (55.0f, v); return juce::String (hz / 1000, hz < 9950 ? 2 : 1) + " kHz"; }
        case dtGrind:     return juce::String (juce::roundToInt (60.0f * std::pow (5.0f, v))) + " Hz";
        case dtAsym:      return juce::String (juce::roundToInt ((v * 2 - 1) * 100)) + "%";
        default: break;
    }
    return juce::String (juce::roundToInt (v * 100)) + "%";
}
} // namespace ht
