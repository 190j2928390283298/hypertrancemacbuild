// Single source of truth for every automatable parameter.
// `Patch` is a plain struct of floats that the DSP reads; it knows nothing about
// the plugin or the UI. forEachParam() pairs each field with its ID and range.
#pragma once
#include <juce_core/juce_core.h>

namespace ht
{
constexpr int kNumMatrix = 16;          // modulation routes; the first kFirstRoutes existed in version 1
constexpr int kFirstRoutes = 10;
constexpr int kNumFx = 10;

struct Patch
{
    struct Osc { float on, table, pos, level, pan, oct, semi, fine, phase, rand, uni, detune, spread, blend; } osc[2];
    float sync, fm, ring, subLevel, subOct, subWave, noiseLevel, noiseColour, analog;
    struct Filt { float on, type, cutoff, res, drive, env, key; } filt[2];
    float routing;
    struct Adsr { float a, d, s, r; } env1, env2;
    struct { float delay, a, hold, d, s, r, loop; } env3;
    float velAmp;
    struct Lfo { float shape, rate, sync, div, retrig, delay; } lfo[3];
    float macro[4];
    struct Slot { float src, via, dst, amt, pol; } mat[kNumMatrix];
    float volume, voiceMode, polyphony, glide, bend, quality;

    struct { float on, type, drive, tone, mix; } dist;
    struct { float on, lowGain, lowFreq, midGain, midFreq, midQ, highGain, highFreq, mix; } eq;
    struct { float on, type, freq, res, mix; } filterFx;
    struct ModFx { float on, rate, depth, fb, mix; } chorus, flanger, phaser;
    struct { float on, sync, time, div, fb, tone, pingpong, mix; } delay;
    struct { float on, size, decay, damp, mix; } reverb;
    struct { float on, thresh, ratio, attack, release, makeup, mix; } comp;
    struct { float on, width, haas, mix; } widen;

    struct { float mode, rate, steps, swing, dir, octaves, transpose, key, scale, latch, gate; } seq;
};

namespace choices
{
    inline juce::StringArray tables()   { return { "Saw", "Square", "Triangle", "Sine", "PWM", "Sine to Saw", "Vowel", "Sync Sweep", "Hyper", "FM Bell", "Acid", "User" }; }
    constexpr int kUserTable = 11;
    inline juce::StringArray filters()  { return { "LP 12", "LP 24", "HP 12", "HP 24", "Band", "Notch", "Ladder 24" }; }
    inline juce::StringArray lfoShapes(){ return { "Sine", "Triangle", "Saw up", "Saw down", "Square", "S&H", "Drift" }; }
    inline juce::StringArray divisions(){ return { "4/1", "2/1", "1/1", "1/2", "1/4", "1/8", "1/8T", "1/8D", "1/16", "1/16T", "1/32" }; }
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
        return { "Off", "Pitch all", "Pitch 1", "Pitch 2", "Wave 1", "Wave 2", "Level 1", "Level 2", "Pan 1", "Pan 2",
                 "Detune all", "Detune 1", "Detune 2", "FM", "Ring", "Sub level", "Noise", "Cutoff 1", "Cutoff 2",
                 "Cutoff 1+2", "Res 1", "Res 2", "Drive 1", "Amp", "Pan", "LFO 1 rate", "LFO 2 rate",
                 "Dist drive", "FX cutoff", "Delay mix", "Reverb mix", "Width" };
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
            dDist, dFxCut, dDelayMix, dRevMix, dWidth, kNumDests };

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
    fl ("noise_colour", "Noise colour", p.noiseColour, 0, 1, 0.8f);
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

    bo ("fx_dist_on", "Distortion On", p.dist.on, false);
    ch ("fx_dist_type", "Distortion Type", p.dist.type, { "Soft", "Hard", "Fold", "Crush" }, 0);
    fl ("fx_dist_drive", "Distortion Drive", p.dist.drive, 0, 1, 0.3f);
    fl ("fx_dist_tone", "Distortion Tone", p.dist.tone, 0, 1, 0.8f);
    fl ("fx_dist_mix", "Distortion Mix", p.dist.mix, 0, 1, 1);

    bo ("fx_eq_on", "EQ On", p.eq.on, false);
    fl ("fx_eq_lg", "EQ Low gain", p.eq.lowGain, -18, 18, 0);
    fl ("fx_eq_lf", "EQ Low freq", p.eq.lowFreq, 30, 600, 120, 150);
    fl ("fx_eq_mg", "EQ Mid gain", p.eq.midGain, -18, 18, 0);
    fl ("fx_eq_mf", "EQ Mid freq", p.eq.midFreq, 100, 8000, 1000, 1000);
    fl ("fx_eq_mq", "EQ Mid Q", p.eq.midQ, 0.2f, 8, 0.8f, 1.2f);
    fl ("fx_eq_hg", "EQ High gain", p.eq.highGain, -18, 18, 0);
    fl ("fx_eq_hf", "EQ High freq", p.eq.highFreq, 1500, 16000, 7000, 6000);
    fl ("fx_eq_mix", "EQ Mix", p.eq.mix, 0, 1, 1);

    bo ("fx_flt_on", "FX Filter On", p.filterFx.on, false);
    ch ("fx_flt_type", "FX Filter Type", p.filterFx.type, { "Low pass", "High pass" }, 0);
    fl ("fx_flt_freq", "FX Filter Freq", p.filterFx.freq, 20, 20000, 8000, 700);
    fl ("fx_flt_res", "FX Filter Res", p.filterFx.res, 0, 1, 0.1f);
    fl ("fx_flt_mix", "FX Filter Mix", p.filterFx.mix, 0, 1, 1);

    auto modFx = [&] (S k, S n, Patch::ModFx& m, float rate, float depth, float fb)
    {
        bo (k + "on", n + "On", m.on, false);
        fl (k + "rate", n + "Rate", m.rate, 0.02f, 8, rate, 1);
        fl (k + "depth", n + "Depth", m.depth, 0, 1, depth);
        fl (k + "fb", n + "Feedback", m.fb, 0, 0.95f, fb);
        fl (k + "mix", n + "Mix", m.mix, 0, 1, 0.5f);
    };
    modFx ("fx_cho_", "Chorus ", p.chorus, 0.6f, 0.5f, 0);
    modFx ("fx_fla_", "Flanger ", p.flanger, 0.2f, 0.7f, 0.5f);
    modFx ("fx_pha_", "Phaser ", p.phaser, 0.3f, 0.8f, 0.4f);

    bo ("fx_dly_on", "Delay On", p.delay.on, false);
    bo ("fx_dly_sync", "Delay Sync", p.delay.sync, true);
    fl ("fx_dly_time", "Delay Time ms", p.delay.time, 1, 2000, 350, 350);
    ch ("fx_dly_div", "Delay Division", p.delay.div, choices::divisions(), 7);
    fl ("fx_dly_fb", "Delay Feedback", p.delay.fb, 0, 0.95f, 0.4f);
    fl ("fx_dly_tone", "Delay Tone", p.delay.tone, 0, 1, 0.6f);
    bo ("fx_dly_pp", "Delay Ping-pong", p.delay.pingpong, true);
    fl ("fx_dly_mix", "Delay Mix", p.delay.mix, 0, 1, 0.3f);

    bo ("fx_rev_on", "Reverb On", p.reverb.on, false);
    fl ("fx_rev_size", "Reverb Size", p.reverb.size, 0, 1, 0.6f);
    fl ("fx_rev_decay", "Reverb Decay", p.reverb.decay, 0.2f, 15, 2.5f, 2.5f);
    fl ("fx_rev_damp", "Reverb Damping", p.reverb.damp, 0, 1, 0.4f);
    fl ("fx_rev_mix", "Reverb Mix", p.reverb.mix, 0, 1, 0.25f);

    bo ("fx_cmp_on", "Compressor On", p.comp.on, false);
    fl ("fx_cmp_thr", "Compressor Threshold", p.comp.thresh, -48, 0, -18);
    fl ("fx_cmp_ratio", "Compressor Ratio", p.comp.ratio, 1, 20, 4, 4);
    fl ("fx_cmp_att", "Compressor Attack ms", p.comp.attack, 0.1f, 100, 8, 10);
    fl ("fx_cmp_rel", "Compressor Release ms", p.comp.release, 10, 1000, 120, 150);
    fl ("fx_cmp_gain", "Compressor Makeup", p.comp.makeup, 0, 24, 3);
    fl ("fx_cmp_mix", "Compressor Mix", p.comp.mix, 0, 1, 1);

    bo ("fx_wid_on", "Widener On", p.widen.on, false);
    fl ("fx_wid_width", "Widener Width", p.widen.width, 0, 2, 1.4f);
    fl ("fx_wid_haas", "Widener Haas ms", p.widen.haas, 0, 20, 0);
    fl ("fx_wid_mix", "Widener Mix", p.widen.mix, 0, 1, 1);

    ch ("seq_mode", "Sequencer Mode", p.seq.mode, { "Off", "Sequencer", "Arpeggiator" }, 0);
    ch ("seq_rate", "Sequencer Rate", p.seq.rate, { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" }, 3);
    in ("seq_steps", "Sequencer Steps", p.seq.steps, 1, 32, 16);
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
}
} // namespace ht
