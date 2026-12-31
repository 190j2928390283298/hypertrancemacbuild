// Single source of truth for every automatable parameter.
// `Patch` is a plain struct of floats that the DSP reads; it knows nothing about
// the plugin or the UI. forEachParam() pairs each field with its ID and range.
#pragma once
#include <juce_core/juce_core.h>
#include "FxSpec.h"

namespace ht
{
constexpr int kNumMatrix = 16;          // modulation routes; the first kFirstRoutes existed in version 1
constexpr int kFirstRoutes = 10;

struct Patch
{
    struct Osc { float on, table, pos, level, pan, oct, semi, fine, phase, rand, uni, detune, spread, blend, track; } osc[2];
    float sync, fm, ring, subLevel, subOct, subWave, noiseLevel, noiseColour, analog;
    struct Filt { float on, type, cutoff, res, drive, env, key; } filt[2];
    float routing;
    struct Adsr { float a, d, s, r; } env1, env2;
    struct { float delay, a, hold, d, s, r, loop; } env3;
    float velAmp;
    struct { float osc[2], sub, noise, smp; } out;                      // where each source goes. 0: Engine Core and the effects, 1: straight to the output
    struct Lfo { float shape, rate, sync, div, retrig, delay, phase, mode; } lfo[3];
    float macro[4];
    struct Slot { float src, via, dst, amt, pol; } mat[kNumMatrix];
    float volume, voiceMode, polyphony, glide, bend, bendDown, quality;       // bendDown: below 0 it is the same as up

    float homeOn[kNumFx], home[kNumFx][kFxControls];                    // the effects each unit started with, in real units
    struct Unit { float type, on, c[kFxControls]; } unit[kNumFx];        // type: 0 empty, 1 + FxId. on and c (0..1) belong to any other effect in the unit

    struct { float on, x, y, amount, mix, tune, track, feedback, drive, body, tone, spread, motion, rate, sync, div, orbit, out, place; } core;
    struct { float steal, alloc, priority, uniCurve, uniStereo, glideMode, glideType, noiseWidth, fresh; } voicing;      // fresh: a note that takes over a sounding voice starts from silence

    struct Smp                                                          // the sampler; see dsp/Sampler.h
    {
        float on, mode, level, pan, oct, semi, fine, track, pos, start, end, loopFrom, loopTo, xfade, pingpong, reverse, tail, route, layer;
        float uni, detune, spread, blend, uPos, uPitch;
        float size, dens, sync, div, spray, grainPitch, grainPan, jitter, window, speed, dir;
        float env, letGo; Adsr amp;                                      // env: 0 follows envelope 1, 1 has an envelope of its own. letGo: a one-shot stops with the key
    } smp;

    struct { float mode, rate, steps, swing, dir, octaves, transpose, key, scale, latch, gate, retrig; } seq;
};

namespace choices
{
    inline juce::StringArray tables()   { return { "Saw", "Square", "Triangle", "Sine", "PWM", "Sine to Saw", "Vowel", "Sync Sweep", "Hyper", "FM Bell", "Acid", "User" }; }
    constexpr int kUserTable = 11;
    inline juce::StringArray filters()  { return { "LP 12", "LP 24", "HP 12", "HP 24", "Band", "Notch", "Ladder 24" }; }
    inline juce::StringArray lfoShapes(){ return { "Sine", "Triangle", "Saw up", "Saw down", "Square", "S&H", "Drift",
                                                         "Pulse", "Curve up", "Curve down", "Stairs up", "Stairs down", "Trapezoid", "Swell", "Bounce", "Pump", "Drawn" }; }
    inline double divisionBeats (int i)
    {
        static const double b[] = { 16, 8, 4, 2, 1, 0.5, 1.0 / 3, 0.75, 0.25, 1.0 / 6, 0.125 };
        return b[juce::jlimit (0, 10, i)];
    }
    inline juce::StringArray sources()
    {
        return { "Off", "LFO 1", "LFO 2", "LFO 3", "Env 1", "Env 2", "Env 3", "Velocity", "Key", "Mod wheel",
                 "Aftertouch", "Pitch bend", "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Step mod", "Random", "Max" };
    }
    inline juce::StringArray dests()
    {
        juce::StringArray d { "Off", "Pitch all", "Pitch 1", "Pitch 2", "Wave 1", "Wave 2", "Level 1", "Level 2", "Pan 1", "Pan 2",
                 "Detune all", "Detune 1", "Detune 2", "FM", "Ring", "Sub level", "Noise", "Cutoff 1", "Cutoff 2",
                 "Cutoff 1+2", "Res 1", "Res 2", "Drive 1", "Amp", "Pan", "LFO 1 rate", "LFO 2 rate",
                 "Dist drive", "FX cutoff", "Delay mix", "Reverb mix", "Width" };
        for (const char* what : { " main", " mix" }) for (int i = 0; i < kNumFx; ++i) d.add ("FX " + juce::String::charToString ((juce::juce_wchar) ('A' + i)) + what);
        d.addArray ({ "Core X", "Core Y", "Core amount", "Core tune" });
        d.addArray ({ "LFO 3 rate", "Smp level", "Smp pan", "Smp pitch", "Smp pos", "Smp size", "Smp density", "Smp spray", "Smp random", "Smp detune", "Smp spread", "Smp scan" });
        // Every control of every effects unit (version 12). What control 5 of unit C is depends on the effect in it: see fxDest and destName
        for (int u = 0; u < kNumFx; ++u) for (int c = 0; c < kOldFxControls; ++c) d.add ("FX " + juce::String::charToString ((juce::juce_wchar) ('A' + u)) + " control " + juce::String (c + 1));
        d.add ("Drive 2");
        // The controls that units gained in version 16, for the parametric EQ
        for (int u = 0; u < kNumFx; ++u) for (int c = kOldFxControls; c < kFxControls; ++c) d.add ("FX " + juce::String::charToString ((juce::juce_wchar) ('A' + u)) + " control " + juce::String (c + 1));
        return d;
    }
}

// How a source swings by nature. A route can override it with its polarity setting.
inline bool sourceIsBipolar (int source) { return (source >= 1 && source <= 3) || source == 8 || source == 11 || source == 16 || source == 17; }
enum Polarity { asSource, unipolar, bipolar };
inline float applyPolarity (float value, int source, int polarity)
{
    if (polarity == unipolar && sourceIsBipolar (source))  return 0.5f + 0.5f * value;
    if (polarity == bipolar && ! sourceIsBipolar (source)) return 2.0f * value - 1.0f;
    return value;
}

enum Dest { dOff, dPitch, dPitch1, dPitch2, dPos1, dPos2, dLvl1, dLvl2, dPan1, dPan2, dDetune, dDetune1, dDetune2,
            dFm, dRing, dSub, dNoise, dCut1, dCut2, dCut12, dRes1, dRes2, dDrive1, dAmp, dPan, dLfo1, dLfo2,
            dDist, dFxCut, dDelayMix, dRevMix, dWidth,        // these five move every effect of their kind
            dFxMain, dFxMix = dFxMain + 10, dCoreX = dFxMix + 10, dCoreY, dCoreAmt, dCoreTune,
            dLfo3, dSmpLevel, dSmpPan, dSmpPitch, dSmpPlace, dSmpSize, dSmpDens, dSmpSpray, dSmpGrainPitch, dSmpDetune, dSmpSpread, dSmpSpeed,
            dFxControl, dDrive2 = dFxControl + kNumFx * kOldFxControls,
            dFxMore, kNumDests = dFxMore + kNumFx * (kFxControls - kOldFxControls) };      // dFxMain + 0 is unit A. For dFxControl and dFxMore see below

// The targets of a unit's controls are in two blocks: the first twenty of every unit, and the ones that came later
constexpr int fxControlDest (int letter, int control) { return control < kOldFxControls ? dFxControl + letter * kOldFxControls + control : dFxMore + letter * (kFxControls - kOldFxControls) + control - kOldFxControls; }
struct FxPlace { int letter = -1, control = -1; };
constexpr FxPlace fxPlaceOf (int dest)
{
    if (dest >= dFxControl && dest < dDrive2) return { (dest - dFxControl) / kOldFxControls, (dest - dFxControl) % kOldFxControls };
    constexpr int more = kFxControls - kOldFxControls; if (dest >= dFxMore && dest < kNumDests) return { (dest - dFxMore) / more, kOldFxControls + (dest - dFxMore) % more };
    return {};
}

// The target that moves one control of a unit that holds the effect `id`, or dOff for switches and lists. The two that existed before version 12 keep their old target
inline int fxDest (int letter, int id, int control)
{
    const auto& t = fxType (id); if (control < 0 || control >= (int) t.controls.size() || t.controls[(size_t) control].type != FxControl::Float || t.controls[(size_t) control].steady) return dOff;
    return control == t.main ? dFxMain + letter : control == t.mix ? dFxMix + letter : fxControlDest (letter, control);
}

struct ParamDef
{
    enum Type { Float, Choice, Bool, Int };
    juce::String id, name;
    Type type;
    float min, max, def, centre;      // centre == 0: linear
    juce::StringArray items;
    int version;                      // AU hosts order parameters by the version that introduced them
};

template <typename F>
void forEachParam (Patch& p, F&& f)
{
    using S = juce::String;
    int version = 1;
    auto fl = [&] (S id, S name, float& v, float lo, float hi, float def, float centre = 0.0f)
    { f (ParamDef { id, name, ParamDef::Float, lo, hi, def, centre, {}, version }, v); };
    auto in = [&] (S id, S name, float& v, int lo, int hi, int def)
    { f (ParamDef { id, name, ParamDef::Int, (float) lo, (float) hi, (float) def, 0, {}, version }, v); };
    auto bo = [&] (S id, S name, float& v, bool def)
    { f (ParamDef { id, name, ParamDef::Bool, 0, 1, def ? 1.0f : 0.0f, 0, {}, version }, v); };
    auto ch = [&] (S id, S name, float& v, juce::StringArray items, int def)
    { const auto last = (float) (items.size() - 1); f (ParamDef { id, name, ParamDef::Choice, 0, last, (float) def, 0, items, version }, v); };

    for (int i = 0; i < 2; ++i)
    {
        auto& o = p.osc[i];
        const S k = "o" + S (i + 1) + "_", n = "Osc " + S (i + 1) + " ";
        bo (k + "on", n + "On", o.on, i == 0);
        ch (k + "table", n + "Wave", o.table, choices::tables(), 0);
        fl (k + "pos", n + "Position", o.pos, 0, 1, 0);
        fl (k + "level", n + "Level", o.level, 0, 1, 0.8f);
        fl (k + "pan", n + "Pan", o.pan, -1, 1, 0);
        in (k + "oct", n + "Octave", o.oct, -3, 3, 0);
        in (k + "semi", n + "Semitone", o.semi, -12, 12, 0);
        fl (k + "fine", n + "Fine", o.fine, -100, 100, 0);
        fl (k + "phase", n + "Phase", o.phase, 0, 1, 0);
        fl (k + "rand", n + "Random phase", o.rand, 0, 1, 1);
        in (k + "uni", n + "Unison", o.uni, 1, 16, 1);
        fl (k + "detune", n + "Detune", o.detune, 0, 1, 0.25f);
        fl (k + "spread", n + "Spread", o.spread, 0, 1, 0.7f);
        fl (k + "blend", n + "Blend", o.blend, 0, 1, 0.75f);
    }
    bo ("sync", "Hard sync 2 to 1", p.sync, false);
    fl ("fm", "FM 2 to 1", p.fm, 0, 1, 0);
    fl ("ring", "Ring mod", p.ring, 0, 1, 0);
    fl ("sub_level", "Sub level", p.subLevel, 0, 1, 0);
    ch ("sub_oct", "Sub octave", p.subOct, { "-1 oct", "-2 oct" }, 0);
    ch ("sub_wave", "Sub wave", p.subWave, { "Sine", "Square" }, 0);
    fl ("noise_level", "Noise level", p.noiseLevel, 0, 1, 0);
    fl ("noise_colour", "Noise color", p.noiseColour, 0, 1, 0.8f);
    fl ("analog", "Analog drift", p.analog, 0, 1, 0.1f);

    for (int i = 0; i < 2; ++i)
    {
        auto& q = p.filt[i];
        const S k = "f" + S (i + 1) + "_", n = "Filter " + S (i + 1) + " ";
        bo (k + "on", n + "On", q.on, i == 0);
        ch (k + "type", n + "Type", q.type, choices::filters(), i == 0 ? 1 : 2);
        fl (k + "cutoff", n + "Cutoff", q.cutoff, 20, 20000, i == 0 ? 18000.0f : 20.0f, 700);
        fl (k + "res", n + "Resonance", q.res, 0, 1, 0.1f);
        fl (k + "drive", n + "Drive", q.drive, 0, 1, 0);
        fl (k + "env", n + "Env 2 amount", q.env, -1, 1, 0);
        fl (k + "key", n + "Key tracking", q.key, 0, 1, 0);
    }
    ch ("routing", "Filter routing", p.routing, { "Serial", "Parallel" }, 0);

    auto adsr = [&] (S k, S n, Patch::Adsr& e, float a, float d, float s, float r)
    {
        fl (k + "a", n + "Attack", e.a, 0.001f, 10, a, 0.4f);
        fl (k + "d", n + "Decay", e.d, 0.005f, 10, d, 0.6f);
        fl (k + "s", n + "Sustain", e.s, 0, 1, s);
        fl (k + "r", n + "Release", e.r, 0.005f, 15, r, 0.8f);
    };
    adsr ("e1_", "Amp env ", p.env1, 0.002f, 0.4f, 0.8f, 0.2f);
    adsr ("e2_", "Filter env ", p.env2, 0.002f, 0.3f, 0.0f, 0.2f);
    fl ("e3_delay", "Mod env Delay", p.env3.delay, 0, 5, 0, 0.5f);
    fl ("e3_a", "Mod env Attack", p.env3.a, 0.001f, 10, 0.01f, 0.4f);
    fl ("e3_hold", "Mod env Hold", p.env3.hold, 0, 5, 0, 0.5f);
    fl ("e3_d", "Mod env Decay", p.env3.d, 0.005f, 10, 0.5f, 0.6f);
    fl ("e3_s", "Mod env Sustain", p.env3.s, 0, 1, 0);
    fl ("e3_r", "Mod env Release", p.env3.r, 0.005f, 15, 0.3f, 0.8f);
    bo ("e3_loop", "Mod env Loop", p.env3.loop, false);
    fl ("vel_amp", "Velocity to amp", p.velAmp, 0, 1, 0.5f);

    for (int i = 0; i < 3; ++i)
    {
        auto& l = p.lfo[i];
        const S k = "l" + S (i + 1) + "_", n = "LFO " + S (i + 1) + " ";
        ch (k + "shape", n + "Shape", l.shape, choices::lfoShapes(), 0);
        fl (k + "rate", n + "Rate", l.rate, 0.02f, 40, i == 0 ? 5.0f : 1.0f, 3);
        bo (k + "sync", n + "Tempo sync", l.sync, false);
        ch (k + "div", n + "Division", l.div, choices::divisions(), 4);
        bo (k + "retrig", n + "Retrigger", l.retrig, true);
        fl (k + "delay", n + "Fade in", l.delay, 0, 5, 0, 0.7f);
    }
    for (int i = 0; i < 4; ++i)
        fl ("macro" + S (i + 1), "Macro " + S (i + 1), p.macro[i], 0, 1, 0);

    auto route = [&] (int i)
    {
        auto& s = p.mat[i];
        const S k = "mx" + S (i + 1) + "_", n = "Router " + S (i + 1) + " ";
        ch (k + "src", n + "Source", s.src, choices::sources(), 0);
        ch (k + "via", n + "Via", s.via, choices::sources(), 0);
        ch (k + "dst", n + "Target", s.dst, choices::dests(), 0);
        fl (k + "amt", n + "Amount", s.amt, -1, 1, 0);
    };
    for (int i = 0; i < kFirstRoutes; ++i) route (i);

    fl ("volume", "Volume", p.volume, -48, 6, -6);
    ch ("voice_mode", "Voice mode", p.voiceMode, { "Poly", "Mono", "Legato" }, 0);
    in ("polyphony", "Polyphony", p.polyphony, 1, 32, 12);
    fl ("glide", "Glide", p.glide, 0, 2, 0, 0.2f);
    in ("bend", "Bend range", p.bend, 0, 24, 2);
    ch ("quality", "Oversampling", p.quality, { "1x", "2x", "4x" }, 1);

    // The ten effects. Their controls come from the table in FxSpec.h, the newer ones at the end of the list.
    auto effect = [&] (int unit, int since)
    {
        const auto& t = fxType (unit);
        if (since == 1) bo (S (t.prefix) + "on", S (t.hostName) + " On", p.homeOn[unit], false);
        for (size_t i = 0; i < t.controls.size(); ++i)
        {
            const auto& c = t.controls[i];
            if (c.version != since) continue;
            const auto kind = c.type == FxControl::Float ? ParamDef::Float : c.type == FxControl::Choice ? ParamDef::Choice : ParamDef::Bool;
            f (ParamDef { S (t.prefix) + c.id, S (t.hostName) + " " + c.name, kind, c.min, c.max, c.def, c.centre, c.items, version }, p.home[unit][i]);
        }
    };
    for (int i = 0; i < kNumFx; ++i) effect (i, 1);

    ch ("seq_mode", "Sequencer Mode", p.seq.mode, { "Off", "Sequencer", "Arpeggiator" }, 0);
    ch ("seq_rate", "Sequencer Rate", p.seq.rate, { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" }, 3);
    in ("seq_steps", "Sequencer Steps", p.seq.steps, 1, 64, 16);
    fl ("seq_swing", "Swing", p.seq.swing, 0, 1, 0);
    ch ("seq_dir", "Direction", p.seq.dir, { "Up", "Down", "Up/Down", "Random", "As played" }, 0);
    in ("seq_oct", "Octave range", p.seq.octaves, 1, 4, 1);
    in ("seq_trans", "Transpose", p.seq.transpose, -24, 24, 0);
    ch ("seq_key", "Key", p.seq.key, { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0);
    ch ("seq_scale", "Scale", p.seq.scale, { "Chromatic", "Major", "Minor", "Harmonic min", "Phrygian", "Phrygian dom", "Dorian", "Minor pent" }, 0);
    bo ("seq_latch", "Latch", p.seq.latch, false);
    fl ("seq_gate", "Gate scale", p.seq.gate, 0.1f, 2, 1);

    // Added in version 2. They stay last so that existing parameters keep their position.
    version = 2;
    for (int i = kFirstRoutes; i < kNumMatrix; ++i) route (i);
    for (int i = 0; i < kNumMatrix; ++i)
        ch ("mx" + S (i + 1) + "_pol", "Router " + S (i + 1) + " Polarity", p.mat[i].pol, { "As source", "Unipolar", "Bipolar" }, 0);

    // Version 8: Engine Core, more distortion, effects in any unit, and how voices behave
    version = 3;
    bo ("core_on", "Core On", p.core.on, false);
    fl ("core_x", "Core X", p.core.x, 0, 1, 0.33f);
    fl ("core_y", "Core Y", p.core.y, 0, 1, 0.4f);
    fl ("core_amount", "Core Amount", p.core.amount, 0, 1, 0.7f);
    fl ("core_mix", "Core Mix", p.core.mix, 0, 1, 1);
    fl ("core_tune", "Core Tune", p.core.tune, -24, 24, 0);
    fl ("core_track", "Core Key tracking", p.core.track, 0, 1, 1);
    fl ("core_feedback", "Core Feedback", p.core.feedback, 0, 1, 0.3f);
    fl ("core_drive", "Core Drive", p.core.drive, 0, 1, 0.25f);
    fl ("core_body", "Core Body", p.core.body, 0, 1, 0.5f);
    fl ("core_tone", "Core Tone", p.core.tone, -1, 1, 0);
    fl ("core_spread", "Core Spread", p.core.spread, 0, 1, 0.35f);
    fl ("core_motion", "Core Motion", p.core.motion, 0, 1, 0);
    fl ("core_rate", "Core Motion rate", p.core.rate, 0.02f, 8, 0.25f, 0.8f);
    bo ("core_sync", "Core Motion sync", p.core.sync, false);
    ch ("core_div", "Core Motion division", p.core.div, choices::divisions(), 2);
    ch ("core_orbit", "Core Orbit", p.core.orbit, { "Circle", "Figure 8", "Sweep", "Drift" }, 0);
    fl ("core_out", "Core Output", p.core.out, -24, 12, 0);
    ch ("core_place", "Core Position", p.core.place, { "Before effects", "After effects" }, 0);

    for (int i = 0; i < kNumFx; ++i) effect (i, 3);
    for (int i = 0; i < kNumFx; ++i)
    {
        const int u = kDefaultFxOrder[(size_t) i]; auto& q = p.unit[u];
        const S k = "fx_" + S::charToString ((juce::juce_wchar) ('a' + i)) + "_", n = "FX " + unitName (u) + " ";
        ch (k + "type", n + "Effect", q.type, [] { auto names = fxNames(); names.move (fxEmpty, 0); return names; }(), 1 + u);
        bo (k + "on", n + "On", q.on, false);
        for (int c = 0; c < kFirstFxControls; ++c) fl (k + "c" + S (c + 1), n + "Control " + S (c + 1), q.c[c], 0, 1, 0.5f);
    }

    ch ("voice_steal", "Voice stealing", p.voicing.steal, { "Oldest", "Quietest", "Keep lowest", "Keep all" }, 0);
    ch ("voice_alloc", "Repeated notes", p.voicing.alloc, { "Reuse voice", "New voice" }, 0);
    ch ("mono_priority", "Mono priority", p.voicing.priority, { "Last note", "Highest", "Lowest" }, 0);
    ch ("uni_curve", "Unison spacing", p.voicing.uniCurve, { "Natural", "Even", "Tight center" }, 0);
    ch ("uni_stereo", "Unison stereo", p.voicing.uniStereo, { "Alternate", "Fan" }, 0);
    ch ("glide_mode", "Glide mode", p.voicing.glideMode, { "Always", "Overlapping notes" }, 0);
    ch ("glide_type", "Glide type", p.voicing.glideType, { "Same time", "Same speed" }, 0);
    for (int i = 0; i < 2; ++i) fl ("o" + S (i + 1) + "_track", "Osc " + S (i + 1) + " Key tracking", p.osc[i].track, 0, 1, 1);
    fl ("noise_width", "Noise width", p.voicing.noiseWidth, 0, 1, 0);

    // Version 9: drawn LFO shapes and the sampler
    version = 4;
    for (int i = 0; i < 3; ++i)
    {
        const S k = "l" + S (i + 1) + "_", n = "LFO " + S (i + 1) + " ";
        fl (k + "phase", n + "Phase", p.lfo[i].phase, 0, 1, 0);
        ch (k + "mode", n + "Mode", p.lfo[i].mode, { "Loop", "Once", "Back and forth" }, 0);
    }
    auto& q = p.smp;
    bo ("smp_on", "Sampler On", q.on, false);
    ch ("smp_mode", "Sampler Mode", q.mode, { "One-shot", "Hold loop", "Granular" }, 0);
    fl ("smp_level", "Sampler Level", q.level, 0, 1, 0.8f);
    fl ("smp_pan", "Sampler Pan", q.pan, -1, 1, 0);
    in ("smp_oct", "Sampler Octave", q.oct, -4, 4, 0);
    in ("smp_semi", "Sampler Semitone", q.semi, -12, 12, 0);
    fl ("smp_fine", "Sampler Fine", q.fine, -100, 100, 0);
    fl ("smp_track", "Sampler Key tracking", q.track, 0, 1, 1);
    fl ("smp_pos", "Sampler Position", q.pos, 0, 1, 0);
    fl ("smp_start", "Sampler Start", q.start, 0, 1, 0);
    fl ("smp_end", "Sampler End", q.end, 0, 1, 1);
    fl ("smp_loop_from", "Sampler Loop start", q.loopFrom, 0, 1, 0);
    fl ("smp_loop_to", "Sampler Loop end", q.loopTo, 0, 1, 1);
    fl ("smp_xfade", "Sampler Loop crossfade", q.xfade, 0, 1, 0.3f);
    bo ("smp_pingpong", "Sampler Loop back and forth", q.pingpong, false);
    bo ("smp_reverse", "Sampler Reverse", q.reverse, false);
    ch ("smp_tail", "Sampler Loop on release", q.tail, { "Keep looping", "Play to the end" }, 0);
    ch ("smp_route", "Sampler Output", q.route, { "Through the filters", "Past the filters" }, 0);
    ch ("smp_layer", "Sampler Overlapping zones", q.layer, { "Play all", "Take turns", "Random" }, 0);
    in ("smp_uni", "Sampler Unison", q.uni, 1, 8, 1);
    fl ("smp_detune", "Sampler Unison detune", q.detune, 0, 1, 0.3f);
    fl ("smp_spread", "Sampler Unison spread", q.spread, 0, 1, 0.7f);
    fl ("smp_blend", "Sampler Unison blend", q.blend, 0, 1, 0.75f);
    fl ("smp_uni_pos", "Sampler Unison position", q.uPos, 0, 1, 0);
    fl ("smp_uni_pitch", "Sampler Unison pitch variation", q.uPitch, 0, 1, 0);
    fl ("smp_size", "Sampler Grain size", q.size, 5, 500, 90, 80);
    fl ("smp_dens", "Sampler Grain density", q.dens, 0.5f, 200, 25, 20);
    bo ("smp_sync", "Sampler Grain sync", q.sync, false);
    ch ("smp_div", "Sampler Grain division", q.div, choices::divisions(), 8);
    fl ("smp_spray", "Sampler Spray", q.spray, 0, 1, 0.15f);
    fl ("smp_grain_pitch", "Sampler Grain pitch variation", q.grainPitch, 0, 1, 0);
    fl ("smp_grain_pan", "Sampler Grain pan variation", q.grainPan, 0, 1, 0.3f);
    fl ("smp_jitter", "Sampler Grain timing variation", q.jitter, 0, 1, 0.2f);
    ch ("smp_window", "Sampler Grain shape", q.window, { "Hann", "Triangle", "Flat top", "Strike", "Swell" }, 0);
    fl ("smp_speed", "Sampler Scan speed", q.speed, -2, 2, 1);
    ch ("smp_dir", "Sampler Grain direction", q.dir, { "Forward", "Backward", "Either" }, 0);

    // Version 10: how the sequencer answers to new notes, the pitch wheel's way down, and the sampler's own envelope
    version = 5;
    ch ("seq_retrig", "Sequencer New note", p.seq.retrig, { "Continue", "Retrigger" }, 1);
    in ("bend_down", "Bend range down", p.bendDown, -1, 24, -1);
    ch ("smp_env", "Sampler Envelope", q.env, { "Follows envelope 1", "Its own" }, 0);
    adsr ("smp_", "Sampler Envelope ", q.amp, 0.001f, 0.4f, 1.0f, 0.15f);
    bo ("smp_let_go", "Sampler One-shot stops with the key", q.letGo, false);
    ch ("voice_fresh", "Notes taking over a voice", p.voicing.fresh, { "Carry on", "Start fresh" }, 0);

    // Version 12: the reverb's EQ, the compressor's bands, and room in every unit for effects with more controls
    version = 6;
    for (int i = 0; i < kNumFx; ++i) effect (i, 6);
    for (int i = 0; i < kNumFx; ++i)
    {
        const int u = kDefaultFxOrder[(size_t) i];
        for (int c = kFirstFxControls; c < kOldFxControls; ++c) fl ("fx_" + S::charToString ((juce::juce_wchar) ('a' + i)) + "_c" + S (c + 1), "FX " + unitName (u) + " Control " + S (c + 1), p.unit[u].c[c], 0, 1, 0.5f);
    }

    // Version 14: a way straight to the output for every source, and more filters and reverbs
    version = 7;
    const juce::StringArray ways { "Core and effects", "Direct out" };
    for (int i = 0; i < 2; ++i) ch ("o" + S (i + 1) + "_out", "Osc " + S (i + 1) + " Route", p.out.osc[i], ways, 0);
    ch ("sub_out", "Sub Route", p.out.sub, ways, 0);
    ch ("noise_out", "Noise Route", p.out.noise, ways, 0);
    ch ("smp_out", "Sampler Route", p.out.smp, ways, 0);
    for (int i = 0; i < kNumFx; ++i) effect (i, 7);

    // Version 16: more room in every unit, for the bands of the parametric EQ
    version = 8;
    for (int i = 0; i < kNumFx; ++i)
    {
        const int u = kDefaultFxOrder[(size_t) i];
        for (int c = kOldFxControls; c < kFxControls; ++c) fl ("fx_" + S::charToString ((juce::juce_wchar) ('a' + i)) + "_c" + S (c + 1), "FX " + unitName (u) + " Control " + S (c + 1), p.unit[u].c[c], 0, 1, 0.5f);
    }
}
} // namespace ht
