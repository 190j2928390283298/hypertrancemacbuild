// Every effect and every control it has, in one table. Parameters, sound and screen all read this.
//
// The rack has ten units, A to J. Each can hold any effect. A unit starts out with the effect it always held in
// versions 1 to 7 (its "home" effect) and then uses that effect's own parameters (fx_dist_drive and so on), so older
// projects, presets and automation keep working. With any other effect it uses its general controls (fx_a_c1 to
// fx_a_c51), which run 0..1 and take their meaning from this table. The parametric EQ is at home nowhere.
#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <vector>

namespace ht
{
constexpr int kEqBands = 12;                             // of the parametric EQ
constexpr int kNumFx = 10, kFxControls = 3 + 4 * kEqBands, kFirstFxControls = 12, kOldFxControls = 20;       // the first twelve general controls existed in version 8, twenty from version 12
enum FxId { fxDist, fxEq, fxFilter, fxChorus, fxFlanger, fxPhaser, fxDelay, fxReverb, fxComp, fxWiden, fxParam, fxEmpty };        // the first ten are also the units they started in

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
    int before = 0;                                                // a list that has grown: how long it was at first
    bool steady = false;                                           // prepared off the audio thread, so nothing can modulate it
    bool ratio = false;                                            // equal steps multiply: a frequency or a Q

    float skew() const { return centre > 0 ? std::log (0.5f) / std::log ((centre - min) / (max - min)) : 1.0f; }       // as juce::NormalisableRange
    float toReal (float v01) const
    {
        if (type != Float) { const int at = juce::roundToInt (juce::jlimit (0.0f, 1.0f, v01) * max); return (float) (before > 0 ? grown (before, items.size(), at, true) : at); }
        const float t = juce::jlimit (0.0f, 1.0f, v01);
        if (ratio) return min * std::pow (max / min, t);
        return min + (max - min) * (centre > 0 && t > 0 ? std::exp (std::log (t) / skew()) : t);
    }
    // A general control keeps its place from 0 to 1, so when a list grows, the places of the first items must go on meaning those items:
    // they stay where they were, and the new ones fill the room between. Gives the item at a place, or the place of an item.
    static int grown (int first, int size, int index, bool itemAtPlace)
    {
        int next = first;
        for (int place = 0; place < size; ++place)
        {
            int item = -1; for (int k = 0; k < first && item < 0; ++k) if (juce::roundToInt ((double) k / (first - 1) * (size - 1)) == place) item = k;
            if (item < 0) item = next++;
            if (itemAtPlace ? place == index : item == index) return itemAtPlace ? item : place;
        }
        return 0;
    }
    float to01 (float real) const
    {
        if (ratio) return juce::jlimit (0.0f, 1.0f, std::log (juce::jmax (min, real) / min) / std::log (max / min));
        if (type != Float && before > 0) return (float) grown (before, items.size(), juce::roundToInt (real), false) / max;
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

// The filter effect. The first two are as old as the effect itself.
enum FilterFxType { ffLow24, ffHigh24, ffLow12, ffHigh12, ffLow48, ffHigh48, ffBand12, ffBand24, ffNotch, ffPeak, ffAllPass, ffLadder, ffCombPlus, ffCombMinus, ffVowel, ffMorph, ffBands, ffShape, kNumFilterFx };
struct FilterFxInfo { const char* name; const char* group; const char* help; float freq; };        // freq: a good place to start, or 0
inline const FilterFxInfo& filterFxInfo (int type)
{
    static const FilterFxInfo info[kNumFilterFx] =
    {
        { "Low pass",     "Classic",    "Takes away what is above, 24 dB per octave.", 0 },
        { "High pass",    "Classic",    "Takes away what is below, 24 dB per octave.", 0 },
        { "Low pass 12",  "Classic",    "The gentler low pass, 12 dB per octave.", 0 },
        { "High pass 12", "Classic",    "The gentler high pass, 12 dB per octave.", 0 },
        { "Low pass 48",  "Classic",    "A very steep low pass, 48 dB per octave.", 0 },
        { "High pass 48", "Classic",    "A very steep high pass, 48 dB per octave.", 0 },
        { "Band pass",    "Selective",  "Keeps what is around the frequency. Reso makes the band narrower.", 1000 },
        { "Band pass 24", "Selective",  "Keeps what is around the frequency, with steeper sides.", 1000 },
        { "Notch",        "Selective",  "Cuts a gap at the frequency and keeps the rest. Reso makes it narrower.", 1000 },
        { "Peak",         "Selective",  "Keeps everything and lets the frequency ring out with Reso.", 1000 },
        { "All-pass",     "Phase",      "Turns the phase and leaves every level alone. Smears attacks with Reso up, and cuts moving notches when Mix is halfway.", 800 },
        { "Ladder",       "Classic",    "Four stages with feedback around them that saturates. Warm, and sings at high Reso.", 0 },
        { "Comb +",       "Comb",       "A tuned echo: rings at the frequency and all its multiples. Reso is how long.", 220 },
        { "Comb -",       "Comb",       "The hollow comb: rings at the frequency and its odd multiples only.", 220 },
        { "Vowel",        "Spectral",   "Four resonances that speak. Morph goes through A, E, I, O and U; Freq moves the size of the mouth.", 1000 },
        { "Morph",        "Morphing",   "Glides through four filters of your choice without a step between them.", 1000 },
        { "Bands",        "Spectral",   "Eight bands to lift or cut, drawn as one curve. Freq moves them all, Reso sharpens them, Depth scales them.", 1000 },
        { "Shape",        "Spectral",   "Any curve: one of the built-in ones, one you draw, or the spectrum of a recording. Morph goes from shape A to shape B.", 1000 },
    };
    return info[juce::jlimit (0, kNumFilterFx - 1, type)];
}
inline juce::StringArray filterFxNames() { juce::StringArray n; for (int i = 0; i < kNumFilterFx; ++i) n.add (filterFxInfo (i).name); return n; }
enum MorphStop { msLow, msBand, msHigh, msNotch, msPeak, msAllPass, msOpen };
inline juce::StringArray morphStops() { return { "Low pass", "Band pass", "High pass", "Notch", "Peak", "All-pass", "Open" }; }

// The reverb. The first is the one that was always there.
enum ReverbType { rvClassic, rvRoom, rvHall, rvPlate, rvChamber, rvSpring, rvShimmer, rvGated, rvBloom, rvCloud, rvConvolution, kNumReverbs };
struct ReverbInfo { const char* name; const char* group; const char* character; float def; const char* help; bool balance; float decay; };        // character: what that control is called here. decay: a good place to start, or 0
inline const ReverbInfo& reverbInfo (int type)
{
    static const ReverbInfo info[kNumReverbs] =
    {
        { "Classic",     "Spaces",       nullptr,     .5f,  "The synth's own reverb: smooth, neutral and light.", false, 0 },
        { "Room",        "Spaces",       "Distance",  .4f,  "A small real space. Separate reflections off the walls, then a short tail. Distance moves you away from the source.", true, 0.8f },
        { "Hall",        "Spaces",       "Motion",    .35f, "Large and slow to build, with a long warm low end. Motion keeps the tail moving.", true, 3.2f },
        { "Plate",       "Hardware",     "Motion",    .4f,  "A sheet of steel: dense from the first moment, bright and smooth.", false, 2.2f },
        { "Chamber",     "Spaces",       "Density",   .6f,  "A tiled room with a speaker in it. Focused in the middle, with a strong early echo.", true, 1.5f },
        { "Spring",      "Hardware",     "Tension",   .5f,  "Three springs in a tank. Every attack sets off a metallic chirp.", false, 2.4f },
        { "Shimmer",     "Experimental", "Shimmer",   .55f, "The tail is shifted in pitch each time around and climbs into a choir. The pitch is chosen beside the type.", false, 5 },
        { "Gated",       "Experimental", "Diffusion", .6f,  "A dense burst that stops dead. Decay is how long it lasts.", false, 2 },
        { "Bloom",       "Experimental", "Rise",      .5f,  "Swells up after the note, like a reversed tail. Decay is how long it takes.", false, 2.5f },
        { "Cloud",       "Experimental", "Scatter",   .5f,  "Breaks the sound into grains and lets them drift, some of them backward.", false, 3 },
        { "Convolution", "Recorded",     nullptr,     .5f,  "The sound of a recorded space or object: import an impulse response, or pick a built-in one.", true, 0 },
    };
    return info[juce::jlimit (0, kNumReverbs - 1, type)];
}
inline juce::StringArray reverbNames() { juce::StringArray n; for (int i = 0; i < kNumReverbs; ++i) n.add (reverbInfo (i).name); return n; }

inline const FxType& fxType (int id)
{
    using C = FxControl; constexpr auto F = C::Float; constexpr auto M = C::Choice; constexpr auto B = C::Bool;
    static const auto mod = [] (float rate, float depth, float fb) -> std::vector<C>
    { return { { "rate", "Rate", "Rate", F, 0.02f, 8, rate, 1, {}, 1 }, { "depth", "Depth", "Depth", F, 0, 1, depth, 0, {}, 1 }, { "fb", "Feedback", "Feedback", F, 0, 0.95f, fb, 0, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 0.5f, 0, {}, 1 } }; };
    // Of the parametric EQ: output, gain scale and mix, then frequency, gain, Q and dynamics of each band
    static const auto bands = []
    {
        static const float start[kEqBands] = { 100, 250, 600, 1500, 3500, 8000, 60, 160, 400, 1000, 2400, 12000 };
        static const std::array<std::array<juce::String, 8>, kEqBands> text = [] { std::array<std::array<juce::String, 8>, kEqBands> t; int n = 0; for (auto& b : t) { const juce::String k (++n); b = { "f" + k, "Band " + k + " frequency", "g" + k, "Band " + k + " gain", "q" + k, "Band " + k + " Q", "d" + k, "Band " + k + " dynamics" }; } return t; }();
        std::vector<C> c { { "out", "Output", "Output", F, -24, 24, 0, 0, {}, 8 }, { "scale", "Gain scale", "Scale", F, 0, 2, 1, 0, {}, 8 }, { "mix", "Mix", "Mix", F, 0, 1, 1, 0, {}, 8 } };
        for (int b = 0; b < kEqBands; ++b)
        {
            const auto& t = text[(size_t) b]; auto s = [&t] (int k) { return t[(size_t) k].toRawUTF8(); };
            c.push_back ({ s (0), s (1), "Freq", F, 20, 20000, start[b], 0, {}, 8, 0, false, true }); c.push_back ({ s (2), s (3), "Gain", F, -30, 30, 0, 0, {}, 8 });
            c.push_back ({ s (4), s (5), "Q", F, 0.1f, 40, 1, 0, {}, 8, 0, false, true });            c.push_back ({ s (6), s (7), "Dynamics", F, -24, 24, 0, 0, {}, 8 });
        }
        return c;
    }();
    static const std::array<FxType, fxEmpty + 1> types
    { {
        { "fx_dist_", "Distortion", "Distortion", 1, 3, {
            { "type", "Type", "", M, 0, kNumDist - 1, 0, 0, distNames(), 1 }, { "drive", "Drive", "Drive", F, 0, 1, 0.3f, 0, {}, 1 }, { "tone", "Tone", "Tone", F, 0, 1, 0.8f, 0, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 1, 0, {}, 1 },
            { "bias", "Bias", "Bias", F, -1, 1, 0, 0, {}, 3 }, { "thr", "Threshold", "Threshold", F, -30, 0, 0, 0, {}, 3 }, { "out", "Output", "Output", F, -24, 24, 0, 0, {}, 3 }, { "os", "Oversampling", "", M, 0, 3, 2, 0, { "1x", "2x", "4x", "8x" }, 3 },
            { "x1", "Character 1", "", F, 0, 1, 0.5f, 0, {}, 3 }, { "x2", "Character 2", "", F, 0, 1, 0.5f, 0, {}, 3 }, { "x3", "Character 3", "", F, 0, 1, 0.5f, 0, {}, 3 } } },
        { "fx_eq_", "EQ", "EQ", 2, 7, {
            { "lg", "Low gain", "Low", F, -18, 18, 0, 0, {}, 1 }, { "lf", "Low freq", "Low Hz", F, 30, 600, 120, 150, {}, 1 }, { "mg", "Mid gain", "Mid", F, -18, 18, 0, 0, {}, 1 }, { "mf", "Mid freq", "Mid Hz", F, 100, 8000, 1000, 1000, {}, 1 },
            { "mq", "Mid Q", "Mid Q", F, 0.2f, 8, 0.8f, 1.2f, {}, 1 }, { "hg", "High gain", "High", F, -18, 18, 0, 0, {}, 1 }, { "hf", "High freq", "High Hz", F, 1500, 16000, 7000, 6000, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 1, 0, {}, 1 } } },
        { "fx_flt_", "Filter", "FX Filter", 1, 3, {
            { "type", "Type", "", M, 0, kNumFilterFx - 1, 0, 0, filterFxNames(), 1, 2 }, { "freq", "Freq", "Freq", F, 20, 20000, 8000, 700, {}, 1 }, { "res", "Res", "Reso", F, 0, 1, 0.1f, 0, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 1, 0, {}, 1 },
            { "morph", "Morph", "Morph", F, 0, 1, 0, 0, {}, 7 }, { "s1", "Morph stop 1", "", M, 0, 6, 0, 0, morphStops(), 7 }, { "s2", "Morph stop 2", "", M, 0, 6, 1, 0, morphStops(), 7 }, { "s3", "Morph stop 3", "", M, 0, 6, 2, 0, morphStops(), 7 }, { "s4", "Morph stop 4", "", M, 0, 6, 3, 0, morphStops(), 7 },
            { "slope", "Slope", "", M, 0, 1, 1, 0, { "12 dB", "24 dB" }, 7 }, { "depth", "Depth", "Depth", F, 0, 2, 1, 0, {}, 7 }, { "smooth", "Smoothing", "Smooth", F, 0, 1, 0.1f, 0, {}, 7 },
            { "b1", "Band 1", "1", F, -24, 24, 0, 0, {}, 7 }, { "b2", "Band 2", "2", F, -24, 24, 0, 0, {}, 7 }, { "b3", "Band 3", "3", F, -24, 24, 0, 0, {}, 7 }, { "b4", "Band 4", "4", F, -24, 24, 0, 0, {}, 7 },
            { "b5", "Band 5", "5", F, -24, 24, 0, 0, {}, 7 }, { "b6", "Band 6", "6", F, -24, 24, 0, 0, {}, 7 }, { "b7", "Band 7", "7", F, -24, 24, 0, 0, {}, 7 }, { "b8", "Band 8", "8", F, -24, 24, 0, 0, {}, 7 } } },
        { "fx_cho_", "Chorus", "Chorus", 1, 3, mod (0.6f, 0.5f, 0) },
        { "fx_fla_", "Flanger", "Flanger", 1, 3, mod (0.2f, 0.7f, 0.5f) },
        { "fx_pha_", "Phaser", "Phaser", 1, 3, mod (0.3f, 0.8f, 0.4f) },
        { "fx_dly_", "Delay", "Delay", 3, 6, {
            { "sync", "Sync", "Sync", B, 0, 1, 1, 0, {}, 1 }, { "time", "Time ms", "Time", F, 1, 2000, 350, 350, {}, 1 }, { "div", "Division", "", M, 0, 10, 7, 0, choices::divisions(), 1 }, { "fb", "Feedback", "Feedback", F, 0, 0.95f, 0.4f, 0, {}, 1 },
            { "tone", "Tone", "Tone", F, 0, 1, 0.6f, 0, {}, 1 }, { "pp", "Ping-pong", "Ping-pong", B, 0, 1, 1, 0, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 0.3f, 0, {}, 1 } } },
        { "fx_rev_", "Reverb", "Reverb", 0, 3, {
            { "size", "Size", "Size", F, 0, 1, 0.6f, 0, {}, 1 }, { "decay", "Decay", "Decay", F, 0.2f, 15, 2.5f, 2.5f, {}, 1 }, { "damp", "Damping", "Damping", F, 0, 1, 0.4f, 0, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 0.25f, 0, {}, 1 },
            { "lg", "EQ low", "EQ low", F, -18, 18, 0, 0, {}, 6 }, { "mg", "EQ mid", "EQ mid", F, -18, 18, 0, 0, {}, 6 }, { "hg", "EQ high", "EQ high", F, -18, 18, 0, 0, {}, 6 },
            { "type", "Type", "", M, 0, kNumReverbs - 1, 0, 0, reverbNames(), 7 }, { "pre", "Pre-delay", "Pre-delay", F, 0, 250, 0, 60, {}, 7 }, { "width", "Width", "Width", F, 0, 2, 1, 0, {}, 7 }, { "out", "Output", "Output", F, -24, 24, 0, 0, {}, 7 },
            { "bal", "Early and tail", "Early/tail", F, -1, 1, 0, 0, {}, 7 }, { "char", "Character", "Character", F, 0, 1, 0.5f, 0, {}, 7 }, { "pitch", "Pitch", "", M, 0, 5, 0, 0, { "Octave up", "Fifth up", "Octave and fifth", "Two octaves up", "Octave down", "Fourth down" }, 7 },
            { "start", "Trim start", "Start", F, 0, 1, 0, 0, {}, 7, 0, true }, { "end", "Trim end", "End", F, 0, 1, 1, 0, {}, 7, 0, true }, { "norm", "Normalize", "Normalize", B, 0, 1, 1, 0, {}, 7 }, { "rev", "Reverse", "Reverse", B, 0, 1, 0, 0, {}, 7 } } },
        { "fx_cmp_", "Compressor", "Compressor", 0, 5, {
            { "thr", "Threshold", "Threshold", F, -48, 0, -18, 0, {}, 1 }, { "ratio", "Ratio", "Ratio", F, 1, 20, 4, 4, {}, 1 }, { "att", "Attack ms", "Attack", F, 0.1f, 100, 8, 10, {}, 1 }, { "rel", "Release ms", "Release", F, 10, 1000, 120, 150, {}, 1 },
            { "gain", "Makeup", "Makeup", F, 0, 24, 3, 0, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 1, 0, {}, 1 },
            { "mode", "Mode", "", M, 0, 2, 0, 0, { "Classic", "Multiband", "OTT" }, 6 }, { "depth", "Depth", "Depth", F, 0, 1, 0.5f, 0, {}, 6 }, { "up", "Upward", "Upward", F, 0, 1, 1, 0, {}, 6 }, { "down", "Downward", "Downward", F, 0, 1, 1, 0, {}, 6 },
            { "lx", "Low crossover", "Low split", F, 40, 800, 120, 160, {}, 6 }, { "hx", "High crossover", "High split", F, 1000, 10000, 2500, 3000, {}, 6 },
            { "la", "Low amount", "Low comp", F, 0, 1, 1, 0, {}, 6 }, { "ma", "Mid amount", "Mid comp", F, 0, 1, 1, 0, {}, 6 }, { "ha", "High amount", "High comp", F, 0, 1, 1, 0, {}, 6 },
            { "lg", "Low gain", "Low", F, -18, 18, 0, 0, {}, 6 }, { "mg", "Mid gain", "Mid", F, -18, 18, 0, 0, {}, 6 }, { "hg", "High gain", "High", F, -18, 18, 0, 0, {}, 6 }, { "out", "Output", "Output", F, -24, 24, 0, 0, {}, 6 } } },
        { "fx_wid_", "Widener", "Widener", 0, 2, {
            { "width", "Width", "Width", F, 0, 2, 1.4f, 0, {}, 1 }, { "haas", "Haas ms", "Haas", F, 0, 20, 0, 0, {}, 1 }, { "mix", "Mix", "Mix", F, 0, 1, 1, 0, {}, 1 } } },
        { "fx_peq_", "Parametric EQ", "Parametric EQ", 1, 2, bands },
        { "fx_none_", "Empty", "Empty", -1, -1, {} },
    } };
    return types[(size_t) juce::jlimit (0, (int) fxEmpty, id)];
}
inline juce::StringArray fxNames() { juce::StringArray n; for (int i = 0; i <= fxEmpty; ++i) n.add (fxType (i).name); return n; }
inline int fxTypeForPrefix (const juce::String& prefix) { for (int i = 0; i < kNumFx; ++i) if (prefix == fxType (i).prefix) return i; return -1; }

enum CompMode { cmClassic, cmMultiband, cmOtt };

// The controls of the filter and the reverb, by number
namespace flt { enum { type, freq, res, mix, morph, stop1, stop2, stop3, stop4, slope, depth, smooth, band1 }; }
namespace peq { enum { out, scale, mix, first, freq = 0, gain, q, dyn }; inline int control (int band, int what) { return first + 4 * band + what; } }
namespace rev { enum { size, decay, damp, mix, low, mid, high, type, pre, width, out, balance, character, pitch, start, end, normalize, reverse }; }

// What a control is called while the effect is set to this type; null when it does nothing there
inline const char* controlLabel (int id, int type, int control)
{
    const auto& c = fxType (id).controls[(size_t) control];
    if (id == fxFilter)
    {
        const bool comb = type == ffCombPlus || type == ffCombMinus, bands = type == ffBands, shape = type == ffShape;
        if (control == flt::smooth) return comb ? "Damping" : shape ? c.label : nullptr;
        if (control == flt::morph)  return type == ffMorph || type == ffVowel || shape ? c.label : nullptr;
        if (control == flt::depth)  return bands || shape ? c.label : nullptr;
        if (control >= flt::band1)  return bands ? c.label : nullptr;
        if (control >= flt::stop1)  return type == ffMorph ? c.label : nullptr;
    }
    if (id == fxReverb)
    {
        const bool conv = type == rvConvolution;
        if (control == rev::character) return reverbInfo (type).character;
        if (control == rev::balance)   return reverbInfo (type).balance ? c.label : nullptr;
        if (control == rev::pitch)     return type == rvShimmer ? c.label : nullptr;
        if (control == rev::size || control == rev::decay) return conv ? nullptr : c.label;
        if (control >= rev::start)     return conv ? c.label : nullptr;
    }
    return c.label;
}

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
