#include "Engine.h"

namespace ht
{
namespace
{
    constexpr float kPi = juce::MathConstants<float>::pi;
    inline float clamp01 (float v) noexcept { return juce::jlimit (0.0f, 1.0f, v); }
    inline float semis (float s) noexcept   { return std::exp2 (s * (1.0f / 12.0f)); }
    inline float wrap (float x) noexcept    { return x - std::floor (x); }
}

void Engine::reset()
{
    for (auto& v : voices) v = Voice();
    numHeld = 0;
    lastNote = -1;
    modWheel = bend = pressure = seqMod = 0;
    bendForUi = 0;
    pedal = false;
    chanBend.fill (0); chanPress.fill (0); chanSlide.fill (0);
}

// Between two keys, as during a glide, the tuning is between theirs.
float Engine::tuned (float pitch) const
{
    const float p = juce::jlimit (0.0f, 126.99f, pitch); const int i = (int) p; const float a = tuning[(size_t) i].load (std::memory_order_relaxed), b = tuning[(size_t) i + 1].load (std::memory_order_relaxed);
    return pitch + a + (p - (float) i) * (b - a);
}
int Engine::limitFor (const Patch& p) const { return juce::jlimit (1, kMaxVoices, juce::jmin ((int) p.polyphony, prefs.voiceLimit.load (std::memory_order_relaxed))); }
int Engine::preferred (const Patch& p) const
{
    int best = held[(size_t) numHeld - 1];
    if (const int rule = (int) p.voicing.priority; rule != 0) for (int i = 0; i < numHeld; ++i) best = rule == 1 ? juce::jmax (best, held[(size_t) i]) : juce::jmin (best, held[(size_t) i]);
    return best;
}

void Engine::allOff (bool kill)
{
    numHeld = 0;
    pedal = false;
    for (auto& v : voices)
    {
        if (! v.active) continue;
        if (kill) v = Voice();
        else release (v);
    }
}

void Engine::fitVoices (const Patch& p)
{
    const bool mono = (int) p.voiceMode != 0;
    const int limit = mono ? 1 : limitFor (p);
    auto rank = [] (const Voice& v) { return ! v.active ? 0.0 : (v.gate ? 1.0e15 : 1.0) + (double) v.age; };
    std::sort (voices.begin(), voices.end(), [&rank] (const Voice& a, const Voice& b) { return rank (a) > rank (b); });
    for (size_t i = (size_t) limit; i < voices.size(); ++i) voices[i] = Voice();
}

void Engine::release (Voice& v)
{
    v.gate = v.sustained = false;
    for (auto& e : v.env) e.noteOff();
    v.smp.letGo();
}

void Engine::handleMidi (const juce::MidiMessage& m, const Patch& p)
{
    const bool mpe = prefs.mpe.load (std::memory_order_relaxed) != 0; const int from = mpe ? juce::jlimit (1, 16, m.getChannel()) : 1;
    if (from > 1)                       // MPE, lower zone: channel 1 speaks for all notes, each other channel for its own
    {
        if (m.isPitchWheel())            { chanBend[(size_t) from] = (float) (m.getPitchWheelValue() - 8192) / 8192.0f; return; }
        if (m.isChannelPressure())       { chanPress[(size_t) from] = (float) m.getChannelPressureValue() / 127.0f; return; }
        if (m.isControllerOfType (74))   { chanSlide[(size_t) from] = (float) m.getControllerValue() / 127.0f; return; }
    }
    if (m.isNoteOn())                   noteOn (m.getNoteNumber(), m.getFloatVelocity(), p, from);
    else if (m.isNoteOff())             noteOff (m.getNoteNumber(), p, from);
    else if (m.isPitchWheel())          { bend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f; bendForUi.store (bend, std::memory_order_relaxed); }
    else if (m.isChannelPressure())     pressure = (float) m.getChannelPressureValue() / 127.0f;
    else if (m.isAftertouch())          pressure = (float) m.getAfterTouchValue() / 127.0f;
    else if (m.isAllSoundOff())         allOff (true);
    else if (m.isAllNotesOff())         allOff (false);
    else if (m.isController())
    {
        const int cc = m.getControllerNumber(), value = m.getControllerValue();
        if (cc == 1)        modWheel = (float) value / 127.0f;
        else if (cc == kStepModCC) seqMod = (float) (value - 64) / 63.0f;
        else if (cc == 64)
        {
            pedal = value >= 64;
            if (! pedal)
                for (auto& v : voices)
                    if (v.active && v.sustained) release (v);
        }
    }
}

void Engine::startVoice (Voice& v, int note, float vel, float fromPitch, const Patch& p)
{
    if (v.active && p.voicing.fresh > 0.5f)          // the old sound ends in a very short fade elsewhere, and this voice starts from nothing
    {
        for (size_t i = 1; i < voices.size(); ++i) if (auto& q = voices[i]; ! q.active && &q != &v) { q = v; q.gate = q.sustained = false; q.cut = kCutSeconds * sr; break; }
        v = Voice();
    }
    const bool fresh = ! v.active;
    if (fresh)
    {
        v = Voice();
        v.active = true;
    }
    v.gate = true;
    v.sustained = false;
    v.note = note;
    v.vel = vel;
    v.age = ++clock;
    v.pitch = fromPitch;
    v.random = rng.nextFloat() * 2.0f - 1.0f;
    v.lfoTime = 0;
    for (auto& c : v.lfoCycles) c = 0;
    if (fresh)
    {
        for (int o = 0; o < 2; ++o)
            for (auto& ph : v.phase[o])
                ph = wrap (p.osc[o].phase + p.osc[o].rand * rng.nextFloat());
        v.master = 0;
    }
    for (auto& e : v.env) e.noteOn();
    startSamples (v, p);
}

SampleVoice::Moves Engine::smpMoves (const float* m)
{
    return { m[dSmpPitch], m[dSmpPlace], m[dSmpSize], m[dSmpDens], m[dSmpSpray], m[dSmpGrainPitch], m[dSmpDetune], m[dSmpSpread], m[dSmpSpeed] };
}
void Engine::startSamples (Voice& v, const Patch& p)
{
    if (p.smp.on < 0.5f || samples == nullptr) return;
    float mod[kNumDests]; computeMods (&v, p, mod);
    v.smp.start (samples, v.note, v.vel, p.smp, smpMoves (mod), smpRng, smpTurn++);
    if (! v.smp.busy()) return;
    for (auto& f : v.smpFilter) f.reset();
    v.smpGain[3] = -1; v.smpEnv.reset(); v.smpEnv.noteOn();
}

void Engine::audition (int note, float vel, const Patch& p)
{
    // One voice for all previews: a note that follows another takes the voice over from where it is, at the new pitch, so a
    // note that is dragged through the rows is heard at once in each of them and nothing piles up
    Voice* target = nullptr; for (auto& v : voices) if (v.active && v.channel == 0 && v.cut <= 0) target = &v;
    for (size_t i = 1; i < voices.size() && target == nullptr; ++i) if (! voices[i].active) target = &voices[i];
    if (target == nullptr) for (size_t i = 1; i < voices.size(); ++i) if (! voices[i].gate && (target == nullptr || voices[i].age < target->age)) target = &voices[i];
    if (target == nullptr) return;
    startVoice (*target, note, vel, (float) note, p); target->channel = 0;                     // channel 0 belongs to auditioned notes alone
}
void Engine::endAudition() { for (auto& v : voices) if (v.active && v.gate && v.channel == 0) release (v); }

void Engine::noteOn (int note, float vel, const Patch& p, int channel)
{
    const bool overlaps = numHeld > 0;
    for (int i = 0; i < numHeld; ++i)              // retriggered note moves to the top of the stack
        if (held[(size_t) i] == note)
        {
            for (int j = i; j < numHeld - 1; ++j) held[(size_t) j] = held[(size_t) j + 1];
            --numHeld;
            break;
        }
    if (numHeld < (int) held.size()) held[(size_t) numHeld++] = note;

    const bool slides = p.glide > 0.001f && (p.voicing.glideMode < 0.5f || overlaps);
    const float from = (slides && lastNote >= 0) ? (float) lastNote : (float) note;
    const int mode = (int) p.voiceMode;
    auto stretch = [&p] (float a, float b) { return p.voicing.glideType < 0.5f ? 1.0f : juce::jmax (0.02f, std::abs (a - b) / 12.0f); };
    if (mode != 0 && preferred (p) != note && voices[0].active && voices[0].gate) return;        // a key with priority is still down
    lastNote = note;

    if (mode != 0)
    {
        auto& v = voices[0];
        for (size_t i = 1; i < voices.size(); ++i)
            if (voices[i].active && voices[i].gate && voices[i].channel != 0) release (voices[i]);

        if (mode == 2 && v.active && v.gate)      // legato: glide without retriggering
        {
            if (p.glide <= 0.001f) v.pitch = (float) note;
            v.slide = stretch (v.pitch, (float) note);
            v.note = note; v.channel = channel;
            return;
        }
        const float start = v.active && slides ? v.pitch : from;
        startVoice (v, note, vel, start, p);
        v.channel = channel; v.slide = stretch (start, (float) note);
        return;
    }

    const int limit = limitFor (p), rule = (int) p.voicing.steal;
    Voice* target = nullptr;
    int active = 0;
    for (auto& v : voices)
    {
        if (v.active && v.cut <= 0) ++active;
        if (! (v.active && v.gate && v.note == note && v.channel == channel)) continue;
        if (p.voicing.alloc < 0.5f) target = &v;                     // same key again: reuse its voice
        else release (v);                                            // or let it ring out under a new one
    }
    if (target == nullptr && active < limit)
        for (auto& v : voices)
            if (! v.active) { target = &v; break; }
    if (target == nullptr)                                           // steal: released and quiet first, then oldest
    {
        double best = 1.0e30; const Voice* bottom = nullptr;
        if (rule == 2) for (auto& v : voices) if (v.active && v.gate && (bottom == nullptr || v.note < bottom->note)) bottom = &v;
        for (auto& v : voices)
        {
            if (! v.active || v.cut > 0 || (rule == 3 && v.gate) || (&v == bottom && active > 1)) continue;
            const double loud = juce::jmax ((double) v.env[0].level, v.smp.busy() ? 0.3 : 0.0);         // a one-shot can sound on after its envelope
            const double score = rule == 1 ? loud : v.gate ? 1.0e6 + (double) v.age : loud;
            if (score < best) { best = score; target = &v; }
        }
    }
    if (target != nullptr) { startVoice (*target, note, vel, from, p); target->channel = channel; target->slide = stretch (from, (float) note); }
}

void Engine::noteOff (int note, const Patch& p, int channel)
{
    for (int i = 0; i < numHeld; ++i)
        if (held[(size_t) i] == note)
        {
            for (int j = i; j < numHeld - 1; ++j) held[(size_t) j] = held[(size_t) j + 1];
            --numHeld;
            break;
        }

    if ((int) p.voiceMode != 0)
    {
        auto& v = voices[0];
        for (size_t i = 1; i < voices.size(); ++i)          // left over if the sound was poly when the note began
            if (voices[i].active && voices[i].gate && voices[i].note == note && voices[i].channel != 0) { if (pedal) voices[i].sustained = true; else release (voices[i]); }
        if (v.active && v.gate && numHeld > 0)
        {
            const int next = preferred (p);
            if (next != v.note)
            {
                if (p.voicing.glideType > 0.5f) v.slide = juce::jmax (0.02f, std::abs (v.pitch - (float) next) / 12.0f);
                v.note = lastNote = next;
                if (p.glide <= 0.001f) v.pitch = (float) next;
                if ((int) p.voiceMode == 1) { for (auto& e : v.env) e.noteOn(); startSamples (v, p); }
            }
            return;
        }
    }
    for (auto& v : voices)
        if (v.active && v.gate && v.note == note && v.channel == channel)
        {
            if (pedal) v.sustained = true;
            else release (v);
        }
}

// Sums every router slot into dest[]. With no voice, only global sources contribute.
void Engine::computeMods (const Voice* v, const Patch& p, float* dest, float* sources) const
{
    float src[kNumSources] = {};
    for (int i = 0; i < 3; ++i)
    {
        const auto& l = p.lfo[i];
        const int mode = (int) l.mode; const bool own = v != nullptr && (l.retrig > 0.5f || mode == 1);
        float value = lfoValue ((int) l.shape, lfoPosition (mode, l.phase, own ? v->lfoCycles[i] : freeCycles[i], own), drawn[(size_t) i]);
        if (v != nullptr && l.delay > 0.001f) value *= juce::jmin (1.0f, v->lfoTime / l.delay);
        src[1 + i] = value;
    }
    if (v != nullptr)
    {
        for (int i = 0; i < 3; ++i) src[4 + i] = v->env[i].level;
        src[7] = v->vel;
        src[8] = (v->pitch - 60.0f) / 60.0f;
        src[17] = v->random;
    }
    src[9] = modWheel;
    src[10] = pressure;
    src[11] = bend;
    if (v != nullptr && v->channel > 1) { src[9] = juce::jmin (1.0f, src[9] + chanSlide[(size_t) v->channel]); src[10] = juce::jmax (src[10], chanPress[(size_t) v->channel]); }
    for (int i = 0; i < 4; ++i) src[12 + i] = p.macro[i];
    src[16] = seqMod;
    src[18] = 1.0f;
    if (sources != nullptr) std::copy (src, src + kNumSources, sources);

    std::fill (dest, dest + kNumDests, 0.0f);
    bool wheelUsed = false;
    for (const auto& s : p.mat)
    {
        const int from = (int) s.src, to = (int) s.dst, via = (int) s.via;
        wheelUsed = wheelUsed || (to != 0 && from != 0 && (from == 9 || via == 9));
        if (from == 0 || to == 0) continue;
        float value = applyPolarity (src[from], from, (int) s.pol) * (via != 0 ? src[via] : 1.0f);
        const bool isPitch = (to >= dPitch && to <= dPitch2) || to == dSmpPitch;
        value *= isPitch ? s.amt * std::abs (s.amt) * 48.0f : s.amt;   // squared taper gives fine vibrato control
        dest[to] += value;
    }
    if (! wheelUsed && modWheel > 0 && prefs.wheelVibrato.load (std::memory_order_relaxed) != 0) dest[dPitch] += 0.4f * modWheel * (float) std::sin (vibrato * juce::MathConstants<double>::twoPi);
}

bool Engine::render (float* left, float* right, float* const* straight, int numSamples, const Patch& p,
                     const Wavetable& t1, const Wavetable& t2, double bpm, double ppq, bool playing)
{
    const float s = sr; straightUsed = false;
    for (auto& v : voices)
    {
        if (! v.active) continue;
        v.env[0].set (0, p.env1.a, 0, p.env1.d, p.env1.s, p.env1.r, false, s);
        v.env[1].set (0, p.env2.a, 0, p.env2.d, p.env2.s, p.env2.r, false, s);
        v.smpEnv.set (0, p.smp.amp.a, 0, p.smp.amp.d, p.smp.amp.s, p.smp.amp.r, false, s);
        v.env[2].set (p.env3.delay, p.env3.a, p.env3.hold, p.env3.d, p.env3.s, p.env3.r, p.env3.loop > 0.5f, s);
    }

    for (int pos = 0; pos < numSamples; pos += kControl)
    {
        const int n = juce::jmin (kControl, numSamples - pos);
        for (int i = 0; i < 3; ++i)
        {
            const auto& l = p.lfo[i];
            const double beats = choices::divisionBeats ((int) l.div);
            const double now = ppq + pos * bpm / (60.0 * s);
            if (l.sync > 0.5f && playing) freeCycles[i] = now / beats;      // locked to the song position
            else freeCycles[i] += n * (l.sync > 0.5f ? bpm / (60.0 * beats) : (double) l.rate) / s;
        }

        vibrato += 5.6 * n / s; vibrato -= std::floor (vibrato);

        const Voice* newest = nullptr;
        int count = 0;
        grainsLast = grainsNow; grainsNow = 0;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            renderVoice (v, left + pos, right + pos, straight[0] + pos, straight[1] + pos, n, p, t1, t2, bpm);
            if (! v.active) continue;
            ++count;
            if (newest == nullptr || v.age > newest->age) newest = &v;
        }
        voiceCount.store (count, std::memory_order_relaxed);

        float dest[kNumDests], sources[kNumSources];
        computeMods (newest, p, dest, sources);
        for (int i = 0; i < kNumSources; ++i) liveSrc[(size_t) i].store (sources[i], std::memory_order_relaxed);
        if (newest != nullptr) sounding = tuned (newest->pitch) + bendIn (p) + dest[dPitch] + (newest->channel > 1 ? chanBend[(size_t) newest->channel] * (float) prefs.mpeBend.load (std::memory_order_relaxed) : 0.0f);
        dest[dOff] = newest != nullptr ? newest->env[1].level : 0.0f;           // spare slot: filter envelope, for the display
        for (int d = 0; d < kNumDests; ++d) live[(size_t) d].store (dest[d], std::memory_order_relaxed);

        for (int i = 0; i < 3; ++i)
        {
            const auto& l = p.lfo[i]; const bool own = newest != nullptr && (l.retrig > 0.5f || (int) l.mode == 1);
            const double at = lfoPosition ((int) l.mode, l.phase, own ? newest->lfoCycles[i] : freeCycles[i], own); lfoAt[(size_t) i].store ((float) (at - std::floor (at)), std::memory_order_relaxed);
            envLevel[(size_t) i].store (newest != nullptr ? newest->env[i].level : 0.0f, std::memory_order_relaxed); envStage[(size_t) i].store (newest != nullptr ? (int) newest->env[i].stage : 0, std::memory_order_relaxed);
        }
        { const bool own = newest != nullptr && p.smp.on > 0.5f && p.smp.env > 0.5f && newest->smp.busy(); envLevel[3].store (own ? newest->smpEnv.level : 0.0f, std::memory_order_relaxed); envStage[3].store (own ? (int) newest->smpEnv.stage : 0, std::memory_order_relaxed); }
        if (pos + n >= numSamples)
        {
            if (newest != nullptr && p.smp.on > 0.5f) newest->smp.show (sampleView, p.smp.reverse > 0.5f && p.smp.mode < 1.5f); else sampleView.count.store (0, std::memory_order_relaxed);
            for (int i = 0; i < 3; ++i) { auto& to = sourceLevel[(size_t) i]; to.store (juce::jmax (loudest[i], to.load (std::memory_order_relaxed) * 0.985f), std::memory_order_relaxed); loudest[i] = 0; }
        }
    }
    return straightUsed;
}

void Engine::renderVoice (Voice& v, float* left, float* right, float* straightL, float* straightR, int n, const Patch& p,
                          const Wavetable& t1, const Wavetable& t2, double bpm)
{
    // --- control-rate section ------------------------------------------------
    float mod[kNumDests];
    computeMods (&v, p, mod);

    const float dt = (float) n / sr;
    v.lfoTime += dt;
    for (int i = 0; i < 3; ++i)
    {
        const auto& l = p.lfo[i];
        double hz = l.sync > 0.5f ? bpm / (60.0 * choices::divisionBeats ((int) l.div)) : (double) l.rate;
        if (i == 0) hz *= std::exp2 (4.0f * mod[dLfo1]);
        if (i == 1) hz *= std::exp2 (4.0f * mod[dLfo2]);
        if (i == 2) hz *= std::exp2 (4.0f * mod[dLfo3]);
        v.lfoCycles[i] += hz * dt;
    }

    float ampEnv[kControl];
    for (int i = 0; i < n; ++i)
    {
        ampEnv[i] = v.env[0].next();
        v.env[1].next();
        v.env[2].next();
    }
    static constexpr float floors[] = { 0, 0.001f, 0.004f };                     // release tails can be cut short to save CPU
    if (v.env[0].stage == Envelope::Release && v.env[0].level < floors[juce::jlimit (0, 2, prefs.tail.load (std::memory_order_relaxed))]) v.env[0].reset();
    const bool once = p.smp.mode < 0.5f, ownEnv = p.smp.env > 0.5f, over = v.env[0].stage == Envelope::Idle; bool sampling = p.smp.on > 0.5f && v.smp.busy();
    float smpAmp[kControl] = {};
    if (sampling && ownEnv)
    {
        // The key lets go of it, except in One-shot mode: there the release is timed to end with the sample, unless it is told to stop with the key
        const bool free = once && p.smp.letGo < 0.5f;
        if (v.smpEnv.stage != Envelope::Release && v.smpEnv.stage != Envelope::Idle && (free ? v.smp.secondsLeft() < p.smp.amp.r : ! v.gate && ! v.sustained)) v.smpEnv.noteOff();
        for (int i = 0; i < n; ++i) smpAmp[i] = v.smpEnv.next();
        if (v.smpEnv.stage == Envelope::Idle) { v.smp.clear(); sampling = false; }
    }
    if (over && ! (sampling && (once || ownEnv))) { v = Voice(); return; }                    // a one-shot plays to its end whatever the envelope does. By then everything else of the voice is silent and left out

    if (p.glide > 0.001f)
        v.pitch += ((float) v.note - v.pitch) * (1.0f - std::exp (-dt * 5.0f / (p.glide * v.slide)));
    else
        v.pitch = (float) v.note;

    for (auto& d : v.drift) d += (rng.nextFloat() * 2.0f - 1.0f - d * 0.02f) * std::sqrt (dt) * 2.0f;

    const float basePitch = tuned (v.pitch) + bendIn (p) + mod[dPitch] + (v.channel > 1 ? chanBend[(size_t) v.channel] * (float) prefs.mpeBend.load (std::memory_order_relaxed) : 0.0f);
    const int unisonLimit = prefs.unisonLimit.load (std::memory_order_relaxed), curve = (int) p.voicing.uniCurve; const bool fan = p.voicing.uniStereo > 0.5f;
    const Wavetable* tables[2] = { &t1, &t2 };
    const float fmAmt = clamp01 (p.fm + mod[dFm]), ringAmt = clamp01 (p.ring + mod[dRing]);
    const bool sync = p.sync > 0.5f && p.osc[0].on > 0.5f;
    const bool needOsc2 = ! over && (p.osc[1].on > 0.5f || fmAmt > 0.0005f || ringAmt > 0.0005f);

    float inc0[2], position[2];
    for (int o = 0; o < 2; ++o)
    {
        const auto& q = p.osc[o];
        const float keyed = q.track >= 1 ? basePitch : basePitch - (1 - q.track) * (tuned (v.pitch) - 60);        // at 0 every key plays middle C
        const float note = keyed + mod[dPitch1 + o] + q.oct * 12.0f + q.semi + q.fine * 0.01f + v.drift[o] * p.analog * 0.12f;
        inc0[o] = juce::jlimit (1.0e-6f, 0.45f, 440.0f * semis (note - 69.0f) / sr);
        position[o] = clamp01 (q.pos + mod[dPos1 + o]) * (float) (tables[o]->numFrames() - 1);
    }

    float bufL[2][kControl] = {}, bufR[2][kControl] = {}, fmBuf[kControl] = {};

    // Oscillator 2 first: it is the FM and ring source for oscillator 1.
    for (int o = 1; o >= 0; --o)
    {
        if (o == 1 ? ! needOsc2 : (over || p.osc[0].on < 0.5f)) continue;
        const auto& q = p.osc[o];
        const auto& table = *tables[o];
        const int uni = juce::jlimit (1, kMaxUnison, juce::jmin (unisonLimit, (int) q.uni));
        const bool draft = (o == 0 ? prefs.draft1 : prefs.draft2).load (std::memory_order_relaxed) != 0;
        auto look = [&table, draft] (int lv, float at, float ph) { return draft ? table.readDraft (lv, at, ph) : table.read (lv, at, ph); };
        const float det = clamp01 (q.detune + mod[dDetune] + mod[dDetune1 + o]);
        const float cents = det * det * 100.0f;
        const bool useFm = o == 0 && fmAmt > 0.0005f;
        const float fmDepth = useFm ? fmAmt * fmAmt * 1.5f : 0.0f;
        const int level = Wavetable::levelFor (inc0[o] * (1.0f + fmDepth * 4.0f));

        // Unison weights: the centre stays at full level, the sides follow Blend.
        float weight[kMaxUnison], energy = 0;
        for (int u = 0; u < uni; ++u)
        {
            const float x = uni == 1 ? 0.0f : 2.0f * (float) u / (float) (uni - 1) - 1.0f;
            const bool centre = std::abs (x) < 1.01f / (float) uni;
            weight[u] = centre ? 1.0f : 0.05f + 0.95f * q.blend;
            energy += weight[u] * weight[u];
        }
        const float norm = 1.0f / std::sqrt (energy);

        float gl[kMaxUnison], gr[kMaxUnison], inc[kMaxUnison];
        for (int u = 0; u < uni; ++u)
        {
            const float x = uni == 1 ? 0.0f : 2.0f * (float) u / (float) (uni - 1) - 1.0f;
            const float bent = curve == 0 ? x * (0.6f + 0.4f * std::abs (x)) : curve == 1 ? x : x * std::abs (x);      // uneven spacing avoids audible beating patterns
            inc[u] = inc0[o] * semis (bent * cents * 0.01f);
            const float side = fan ? x : unisonSide (u, uni, x);                                // alternate sides so pitch is balanced across the stereo field
            const float a = (side * q.spread + 1.0f) * 0.25f * kPi;
            gl[u] = std::cos (a) * weight[u] * norm;
            gr[u] = std::sin (a) * weight[u] * norm;
        }

        if (o == 1 && sync)
        {
            // Hard sync: every slave voice restarts when the master wraps. The step is
            // smoothed with a two-point polyBLEP, which costs one sample of delay.
            const float mInc = inc0[0];
            for (int i = 0; i < n; ++i)
            {
                v.master += mInc;
                float t = -1, oldL = 0, oldR = 0;
                if (v.master >= 1.0f)
                {
                    v.master -= 1.0f;
                    t = v.master / mInc;                                         // time since the reset, in samples
                    for (int u = 0; u < uni; ++u)
                    {
                        const float s0 = look (level, position[1], wrap (v.phase[1][u] + inc[u] * (1.0f - t)));
                        oldL += s0 * gl[u]; oldR += s0 * gr[u];
                        v.phase[1][u] = q.phase;
                    }
                }
                float l = 0, r = 0, newL = 0, newR = 0;
                for (int u = 0; u < uni; ++u)
                {
                    if (t >= 0)
                    {
                        const float s1 = look (level, position[1], wrap (v.phase[1][u]));
                        newL += s1 * gl[u]; newR += s1 * gr[u];
                        v.phase[1][u] = wrap (v.phase[1][u] + inc[u] * t);
                    }
                    else v.phase[1][u] = wrap (v.phase[1][u] + inc[u]);
                    const float s2 = look (level, position[1], v.phase[1][u]);
                    l += s2 * gl[u]; r += s2 * gr[u];
                }
                if (t >= 0)
                {
                    const float pre = 0.5f * t * t, post = 0.5f * (1.0f - t) * (1.0f - t);
                    v.syncDelay[0] += (newL - oldL) * pre;   v.syncDelay[1] += (newR - oldR) * pre;
                    l -= (newL - oldL) * post;               r -= (newR - oldR) * post;
                }
                bufL[1][i] = v.syncDelay[0]; bufR[1][i] = v.syncDelay[1];
                v.syncDelay[0] = l; v.syncDelay[1] = r;
            }
        }
        else
        {
            for (int u = 0; u < uni; ++u)
            {
                float ph = v.phase[o][u];
                const float step = inc[u], a = gl[u], b = gr[u];
                if (useFm)
                    for (int i = 0; i < n; ++i)
                    {
                        const float s0 = look (level, position[o], wrap (ph + fmBuf[i] * fmDepth));
                        bufL[o][i] += s0 * a; bufR[o][i] += s0 * b;
                        ph += step; if (ph >= 1.0f) ph -= 1.0f;
                    }
                else
                    for (int i = 0; i < n; ++i)
                    {
                        const float s0 = look (level, position[o], ph);
                        bufL[o][i] += s0 * a; bufR[o][i] += s0 * b;
                        ph += step; if (ph >= 1.0f) ph -= 1.0f;
                    }
                v.phase[o][u] = ph;
            }
        }
        if (o == 1) for (int i = 0; i < n; ++i) fmBuf[i] = 0.7071f * (bufL[1][i] + bufR[1][i]);
    }

    if (ringAmt > 0.0005f)
        for (int i = 0; i < n; ++i)
        {
            const float g = 1.0f - ringAmt + ringAmt * 1.4f * fmBuf[i];
            bufL[0][i] *= g; bufR[0][i] *= g;
        }

    // --- mix -----------------------------------------------------------------
    const float velGain = 1.0f - p.velAmp + p.velAmp * v.vel * v.vel;
    const float panAll = juce::jlimit (-1.0f, 1.0f, mod[dPan]);
    float targets[5] =
    {
        p.osc[0].on > 0.5f ? clamp01 (p.osc[0].level + mod[dLvl1]) : 0.0f,
        p.osc[1].on > 0.5f ? clamp01 (p.osc[1].level + mod[dLvl2]) : 0.0f,
        clamp01 (p.subLevel + mod[dSub]), clamp01 (p.noiseLevel + mod[dNoise]),
        velGain * juce::jlimit (0.0f, 2.0f, 1.0f + mod[dAmp])
    };
    if (v.gain[4] < 0) for (int i = 0; i < 5; ++i) v.gain[i] = targets[i];      // first block of a new voice: no ramp

    float panL[2], panR[2];
    for (int o = 0; o < 2; ++o)
    {
        const float a = (juce::jlimit (-1.0f, 1.0f, p.osc[o].pan + mod[dPan1 + o]) + 1.0f) * 0.25f * kPi;
        panL[o] = std::cos (a) * 1.4142f; panR[o] = std::sin (a) * 1.4142f;
    }

    const float subInc = 440.0f * semis (basePitch - 69.0f - 12.0f * (1.0f + p.subOct)) / sr;
    const float noiseCoef = clamp01 (0.01f + p.noiseColour * p.noiseColour);
    const bool subSquare = p.subWave > 0.5f;

    float mixL[kControl], mixR[kControl], ampRamp[kControl], ampOnly[kControl];
    float ramp[5], stepG[5];
    for (int k = 0; k < 5; ++k) { ramp[k] = v.gain[k]; stepG[k] = (targets[k] - v.gain[k]) / (float) n; v.gain[k] = targets[k]; }

    // Which way each source goes. A change is a cross-fade of about 8 ms between the two ways, and the two always add up to the whole.
    const float ways[5] = { p.out.osc[0], p.out.osc[1], p.out.sub, p.out.noise, p.out.smp }; float way[5], wayStep[5]; bool split = false, fresh = true;
    if (v.direct[0] < 0) std::copy (ways, ways + 5, v.direct);
    for (int k = 0; k < 5; ++k)
    {
        const float goal = ways[k] > 0.5f ? 1.0f : 0.0f, most = (float) n / (0.008f * sr), next = v.direct[k] + juce::jlimit (-most, most, goal - v.direct[k]);
        way[k] = v.direct[k]; wayStep[k] = (next - way[k]) / (float) n; v.direct[k] = next;
        if (k < 4) { split = split || way[k] > 0 || next > 0; fresh = fresh && way[k] <= 0; }
    }
    if (split) { if (fresh && v.directRest <= 0) for (auto& f : v.directFilter) f.reset(); v.directRest = (int) (0.05f * sr); }
    else if (v.directRest > 0) { v.directRest -= n; split = true; }
    float outerL[kControl], outerR[kControl];                                 // what goes straight out

    const float nw = p.voicing.noiseWidth, noiseEven = 1 / std::sqrt ((1 - nw) * (1 - nw) + nw * nw);          // a blend of two noises is quieter than either: this keeps the right side as loud as the left
    for (int i = 0; i < n; ++i)
    {
        for (int k = 0; k < 5; ++k) ramp[k] += stepG[k];
        float centre = 0, aside = 0, below = 0;
        if (ramp[2] > 0 )
        {
            v.subPhase += subInc; if (v.subPhase >= 1.0f) v.subPhase -= 1.0f;
            const float sine = std::sin (v.subPhase * 2.0f * kPi);
            centre += ramp[2] * (subSquare ? 0.7f * fastTanh (sine * 6.0f) : sine); below = centre;
        }
        if (ramp[3] > 0)
        {
            v.noiseState += noiseCoef * (rng.nextFloat() * 2.0f - 1.0f - v.noiseState);
            if (p.voicing.noiseWidth > 0.001f)
            {
                v.noiseRight += noiseCoef * (rng.nextFloat() * 2.0f - 1.0f - v.noiseRight);
                aside = ramp[3] * (noiseEven * (v.noiseState + p.voicing.noiseWidth * (v.noiseRight - v.noiseState)) - v.noiseState) * 0.8f;     // 0: the same noise on both sides, 1: two separate ones
            }
            centre += ramp[3] * v.noiseState * 0.8f;
        }
        mixL[i] = bufL[0][i] * ramp[0] * panL[0] + bufL[1][i] * ramp[1] * panL[1] + centre * 0.7071f;
        mixR[i] = bufR[0][i] * ramp[0] * panR[0] + bufR[1][i] * ramp[1] * panR[1] + centre * 0.7071f + aside * 0.7071f;
        if (split)
        {
            for (int k = 0; k < 4; ++k) way[k] += wayStep[k];
            auto share = [&] (const float* w, float& toL, float& toR)          // each way gets its own sum, so a source leaves no trace on the other one
            {
                const float a = ramp[0] * w[0], b = ramp[1] * w[1], mid = (below * w[2] + (centre - below) * w[3]) * 0.7071f;
                toL = bufL[0][i] * a * panL[0] + bufL[1][i] * b * panL[1] + mid; toR = bufR[0][i] * a * panR[0] + bufR[1][i] * b * panR[1] + mid + aside * 0.7071f * w[3];
            };
            const float rest[4] = { 1 - way[0], 1 - way[1], 1 - way[2], 1 - way[3] }; share (way, outerL[i], outerR[i]); share (rest, mixL[i], mixR[i]);
        }
        ampRamp[i] = ramp[4] * ampEnv[i]; ampOnly[i] = ramp[4];
    }
    const bool ending = v.cut > 0;
    if (ending)
    {
        for (int i = 0; i < n; ++i) { const float g = juce::jmax (0.0f, v.cut - (float) (i + 1)) / (kCutSeconds * sr); ampRamp[i] *= g; ampOnly[i] *= g; }
        v.cut -= (float) n;
    }
    for (int o = 0; o < 2; ++o)                                                  // for the lamps beside the oscillators
    {
        float top = 0; for (int i = 0; i < n; ++i) top = juce::jmax (top, std::abs (bufL[o][i]) + std::abs (bufR[o][i]));
        loudest[o] = juce::jmax (loudest[o], 0.5f * top * v.gain[o] * v.gain[4] * ampEnv[n - 1]);
    }

    // --- filters -------------------------------------------------------------
    const bool parallel = p.routing > 0.5f && p.filt[0].on > 0.5f && p.filt[1].on > 0.5f;
    float outL[kControl] = {}, outR[kControl] = {};
    auto filters = [&] (Filter* bank, float* serialL, float* serialR, float* sumL, float* sumR)
    {
        for (int f = 0; f < 2; ++f)
        {
            const auto& q = p.filt[f];
            if (q.on < 0.5f) continue;
            const float oct = q.env * 7.0f * v.env[1].level + (mod[dCut1 + f] + mod[dCut12]) * 8.0f
                            + q.key * (v.pitch - 60.0f) / 12.0f;
            auto& flt = bank[f];
            flt.set (q.cutoff * std::exp2 (juce::jlimit (-12.0f, 12.0f, oct)), clamp01 (q.res + mod[dRes1 + f]), sr);
            const float drive = clamp01 (q.drive + mod[f == 0 ? dDrive1 : dDrive2]);
            const float pre = 1.0f + drive * drive * 11.0f, post = 1.0f / (1.0f + drive * 1.6f);
            const int type = (int) q.type;
            const float* inL = serialL; const float* inR = serialR;
            float* dstL = parallel ? sumL : serialL; float* dstR = parallel ? sumR : serialR;
            const float sum = parallel ? 1.0f : 0.0f;
            for (int i = 0; i < n; ++i)
            {
                float l = inL[i], r = inR[i];
                if (drive > 0.0005f) { l = fastTanh (l * pre) * post; r = fastTanh (r * pre) * post; }
                l = flt.process (0, type, l);
                r = flt.process (1, type, r);
                dstL[i] = sum * dstL[i] + l;
                dstR[i] = sum * dstR[i] + r;
            }
        }
    };
    float outerSumL[kControl] = {}, outerSumR[kControl] = {};
    if (! over) filters (v.filter, mixL, mixR, outL, outR);
    if (split && ! over) filters (v.directFilter, outerL, outerR, outerSumL, outerSumR);          // the voice's own filters shape every source. Direct Out only leaves out what comes after the voice
    const float* srcL = parallel ? outL : mixL;
    const float* srcR = parallel ? outR : mixR;

    const float a = (panAll + 1.0f) * 0.25f * kPi, pl = std::cos (a) * 1.4142f * 0.5f, pr = std::sin (a) * 1.4142f * 0.5f;
    float check = 0;
    for (int i = 0; i < n; ++i)
    {
        const float l = srcL[i] * ampRamp[i] * pl, r = srcR[i] * ampRamp[i] * pr;
        left[i] += l; right[i] += r;
        check += l + r;
    }
    if (split && ! over)
    {
        const float* fromL = parallel ? outerSumL : outerL; const float* fromR = parallel ? outerSumR : outerR; straightUsed = true;
        for (int i = 0; i < n; ++i) { const float l = fromL[i] * ampRamp[i] * pl, r = fromR[i] * ampRamp[i] * pr; straightL[i] += l; straightR[i] += r; check += l + r; }
    }
    if (sampling)
    {
        float sl[kControl], sr_[kControl];
        v.smp.render (sl, sr_, n, p.smp, smpMoves (mod), basePitch, tuned (v.pitch), sr, bpm, smpRng, grainsLast);
        grainsNow += v.smp.activeGrains();
        const float angle = (juce::jlimit (-1.0f, 1.0f, p.smp.pan + mod[dSmpPan]) + 1.0f) * 0.25f * kPi;
        const float goal[3] = { clamp01 (p.smp.level + mod[dSmpLevel]), std::cos (angle) * 1.4142f, std::sin (angle) * 1.4142f };
        if (v.smpGain[3] < 0) { std::copy (goal, goal + 3, v.smpGain); v.smpGain[3] = 1; }
        float now[3], step[3]; for (int k = 0; k < 3; ++k) { now[k] = v.smpGain[k]; step[k] = (goal[k] - now[k]) / (float) n; v.smpGain[k] = goal[k]; }
        for (int i = 0; i < n; ++i) { for (int k = 0; k < 3; ++k) now[k] += step[k]; sl[i] *= now[0] * now[1]; sr_[i] *= now[0] * now[2]; }
        float top = 0; for (int i = 0; i < n; ++i) top = juce::jmax (top, std::abs (sl[i]) + std::abs (sr_[i]));
        loudest[2] = juce::jmax (loudest[2], 0.5f * top * v.gain[4] * (ownEnv ? smpAmp[n - 1] : once ? 1.0f : ampEnv[n - 1]));
        const float* fl = sl; const float* fr = sr_;
        if (p.smp.route < 0.5f)                                                  // the same filter settings, with filters of its own: in One-shot mode it has a volume of its own too
        {
            std::fill (outL, outL + n, 0.0f); std::fill (outR, outR + n, 0.0f);
            filters (v.smpFilter, sl, sr_, outL, outR);
            if (parallel) { fl = outL; fr = outR; }
        }
        for (int i = 0; i < n; ++i)
        {
            const float g = ownEnv ? ampOnly[i] * smpAmp[i] : once ? ampOnly[i] : ampRamp[i], x = fl[i] * g * pl, y = fr[i] * g * pr;
            if (way[4] <= 0 && wayStep[4] <= 0) { left[i] += x; right[i] += y; }
            else { way[4] += wayStep[4]; const float t = juce::jlimit (0.0f, 1.0f, way[4]); straightL[i] += x * t; straightR[i] += y * t; left[i] += x * (1 - t); right[i] += y * (1 - t); straightUsed = true; }
            check += x + y;
        }
    }
    if (ending && v.cut <= 0) { v = Voice(); return; }
    if (! std::isfinite (check))                                                 // never let a bad sample reach the host
    {
        for (int i = 0; i < n; ++i) { left[i] = 0; right[i] = 0; straightL[i] = straightR[i] = 0; }
        v = Voice();
    }
}
} // namespace ht
