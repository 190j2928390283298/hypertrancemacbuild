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
    const int limit = mono ? 1 : juce::jlimit (1, kMaxVoices, (int) p.polyphony);
    auto rank = [] (const Voice& v) { return ! v.active ? 0.0 : (v.gate ? 1.0e15 : 1.0) + (double) v.age; };
    std::sort (voices.begin(), voices.end(), [&rank] (const Voice& a, const Voice& b) { return rank (a) > rank (b); });
    for (size_t i = (size_t) limit; i < voices.size(); ++i) voices[i] = Voice();
}

void Engine::release (Voice& v)
{
    v.gate = v.sustained = false;
    for (auto& e : v.env) e.noteOff();
}

void Engine::handleMidi (const juce::MidiMessage& m, const Patch& p)
{
    if (m.isNoteOn())                   noteOn (m.getNoteNumber(), m.getFloatVelocity(), p);
    else if (m.isNoteOff())             noteOff (m.getNoteNumber(), p);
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
}

void Engine::noteOn (int note, float vel, const Patch& p)
{
    for (int i = 0; i < numHeld; ++i)              // retriggered note moves to the top of the stack
        if (held[(size_t) i] == note)
        {
            for (int j = i; j < numHeld - 1; ++j) held[(size_t) j] = held[(size_t) j + 1];
            --numHeld;
            break;
        }
    if (numHeld < (int) held.size()) held[(size_t) numHeld++] = note;

    const float from = (p.glide > 0.001f && lastNote >= 0) ? (float) lastNote : (float) note;
    const int mode = (int) p.voiceMode;
    lastNote = note;

    if (mode != 0)
    {
        auto& v = voices[0];
        for (size_t i = 1; i < voices.size(); ++i)
            if (voices[i].active && voices[i].gate) release (voices[i]);

        if (mode == 2 && v.active && v.gate)      // legato: glide without retriggering
        {
            if (p.glide <= 0.001f) v.pitch = (float) note;
            v.note = note;
            return;
        }
        const float start = v.active && p.glide > 0.001f ? v.pitch : from;
        startVoice (v, note, vel, start, p);
        return;
    }

    const int limit = juce::jlimit (1, kMaxVoices, (int) p.polyphony);
    Voice* target = nullptr;
    int active = 0;
    for (auto& v : voices)
    {
        if (v.active) ++active;
        if (v.active && v.gate && v.note == note) target = &v;       // same key again: reuse its voice
    }
    if (target == nullptr && active < limit)
        for (auto& v : voices)
            if (! v.active) { target = &v; break; }
    if (target == nullptr)                                           // steal: released and quiet first, then oldest
    {
        double best = 1.0e30;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            const double score = v.gate ? 1.0e6 + (double) v.age : (double) v.env[0].level;
            if (score < best) { best = score; target = &v; }
        }
    }
    if (target != nullptr) startVoice (*target, note, vel, from, p);
}

void Engine::noteOff (int note, const Patch& p)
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
            if (voices[i].active && voices[i].gate && voices[i].note == note) { if (pedal) voices[i].sustained = true; else release (voices[i]); }
        if (v.active && v.gate && numHeld > 0)
        {
            const int next = held[(size_t) numHeld - 1];
            if (next != v.note)
            {
                v.note = lastNote = next;
                if (p.glide <= 0.001f) v.pitch = (float) next;
                if ((int) p.voiceMode == 1) for (auto& e : v.env) e.noteOn();
            }
            return;
        }
    }
    for (auto& v : voices)
        if (v.active && v.gate && v.note == note)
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
        const bool own = v != nullptr && l.retrig > 0.5f;
        float value = lfoValue ((int) l.shape, own ? v->lfoCycles[i] : freeCycles[i]);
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
    for (int i = 0; i < 4; ++i) src[12 + i] = p.macro[i];
    src[16] = seqMod;
    src[18] = 1.0f;
    if (sources != nullptr) std::copy (src, src + kNumSources, sources);

    std::fill (dest, dest + kNumDests, 0.0f);
    for (const auto& s : p.mat)
    {
        const int from = (int) s.src, to = (int) s.dst, via = (int) s.via;
        if (from == 0 || to == 0) continue;
        float value = applyPolarity (src[from], from, (int) s.pol) * (via != 0 ? src[via] : 1.0f);
        const bool isPitch = to >= dPitch && to <= dPitch2;
        value *= isPitch ? s.amt * std::abs (s.amt) * 48.0f : s.amt;   // squared taper gives fine vibrato control
        dest[to] += value;
    }
}

void Engine::render (float* left, float* right, int numSamples, const Patch& p,
                     const Wavetable& t1, const Wavetable& t2, double bpm, double ppq, bool playing)
{
    const float s = sr;
    for (auto& v : voices)
    {
        if (! v.active) continue;
        v.env[0].set (0, p.env1.a, 0, p.env1.d, p.env1.s, p.env1.r, false, s);
        v.env[1].set (0, p.env2.a, 0, p.env2.d, p.env2.s, p.env2.r, false, s);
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

        const Voice* newest = nullptr;
        int count = 0;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            renderVoice (v, left + pos, right + pos, n, p, t1, t2, bpm);
            if (! v.active) continue;
            ++count;
            if (newest == nullptr || v.age > newest->age) newest = &v;
        }
        voiceCount.store (count, std::memory_order_relaxed);

        float dest[kNumDests], sources[kNumSources];
        computeMods (newest, p, dest, sources);
        for (int i = 0; i < kNumSources; ++i) liveSrc[(size_t) i].store (sources[i], std::memory_order_relaxed);
        dest[dOff] = newest != nullptr ? newest->env[1].level : 0.0f;           // spare slot: filter envelope, for the display
        for (int d = 0; d < kNumDests; ++d) live[(size_t) d].store (dest[d], std::memory_order_relaxed);
    }
}

void Engine::renderVoice (Voice& v, float* left, float* right, int n, const Patch& p,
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
        v.lfoCycles[i] += hz * dt;
    }

    float ampEnv[kControl];
    for (int i = 0; i < n; ++i)
    {
        ampEnv[i] = v.env[0].next();
        v.env[1].next();
        v.env[2].next();
    }
    if (v.env[0].stage == Envelope::Idle) { v = Voice(); return; }

    if (p.glide > 0.001f)
        v.pitch += ((float) v.note - v.pitch) * (1.0f - std::exp (-dt * 5.0f / p.glide));
    else
        v.pitch = (float) v.note;

    for (auto& d : v.drift) d += (rng.nextFloat() * 2.0f - 1.0f - d * 0.02f) * std::sqrt (dt) * 2.0f;

    const float basePitch = v.pitch + bend * p.bend + mod[dPitch];
    const Wavetable* tables[2] = { &t1, &t2 };
    const float fmAmt = clamp01 (p.fm + mod[dFm]), ringAmt = clamp01 (p.ring + mod[dRing]);
    const bool sync = p.sync > 0.5f && p.osc[0].on > 0.5f;
    const bool needOsc2 = p.osc[1].on > 0.5f || fmAmt > 0.0005f || ringAmt > 0.0005f;

    float inc0[2], position[2];
    for (int o = 0; o < 2; ++o)
    {
        const auto& q = p.osc[o];
        const float note = basePitch + mod[dPitch1 + o] + q.oct * 12.0f + q.semi + q.fine * 0.01f + v.drift[o] * p.analog * 0.12f;
        inc0[o] = juce::jlimit (1.0e-6f, 0.45f, 440.0f * semis (note - 69.0f) / sr);
        position[o] = clamp01 (q.pos + mod[dPos1 + o]) * (float) (tables[o]->numFrames() - 1);
    }

    float bufL[2][kControl] = {}, bufR[2][kControl] = {}, fmBuf[kControl] = {};

    // Oscillator 2 first: it is the FM and ring source for oscillator 1.
    for (int o = 1; o >= 0; --o)
    {
        if (o == 1 ? ! needOsc2 : p.osc[0].on < 0.5f) continue;
        const auto& q = p.osc[o];
        const auto& table = *tables[o];
        const int uni = juce::jlimit (1, kMaxUnison, (int) q.uni);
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
            const float bent = x * (0.6f + 0.4f * std::abs (x));                 // uneven spacing avoids audible beating patterns
            inc[u] = inc0[o] * semis (bent * cents * 0.01f);
            const float side = (u & 1) ? -x : x;                                 // alternate sides so pitch is balanced across the stereo field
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
                        const float s0 = table.read (level, position[1], wrap (v.phase[1][u] + inc[u] * (1.0f - t)));
                        oldL += s0 * gl[u]; oldR += s0 * gr[u];
                        v.phase[1][u] = q.phase;
                    }
                }
                float l = 0, r = 0, newL = 0, newR = 0;
                for (int u = 0; u < uni; ++u)
                {
                    if (t >= 0)
                    {
                        const float s1 = table.read (level, position[1], wrap (v.phase[1][u]));
                        newL += s1 * gl[u]; newR += s1 * gr[u];
                        v.phase[1][u] = wrap (v.phase[1][u] + inc[u] * t);
                    }
                    else v.phase[1][u] = wrap (v.phase[1][u] + inc[u]);
                    const float s2 = table.read (level, position[1], v.phase[1][u]);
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
                        const float s0 = table.read (level, position[o], wrap (ph + fmBuf[i] * fmDepth));
                        bufL[o][i] += s0 * a; bufR[o][i] += s0 * b;
                        ph += step; if (ph >= 1.0f) ph -= 1.0f;
                    }
                else
                    for (int i = 0; i < n; ++i)
                    {
                        const float s0 = table.read (level, position[o], ph);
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

    float mixL[kControl], mixR[kControl], ampRamp[kControl];
    float ramp[5], stepG[5];
    for (int k = 0; k < 5; ++k) { ramp[k] = v.gain[k]; stepG[k] = (targets[k] - v.gain[k]) / (float) n; v.gain[k] = targets[k]; }

    for (int i = 0; i < n; ++i)
    {
        for (int k = 0; k < 5; ++k) ramp[k] += stepG[k];
        float centre = 0;
        if (ramp[2] > 0 )
        {
            v.subPhase += subInc; if (v.subPhase >= 1.0f) v.subPhase -= 1.0f;
            const float sine = std::sin (v.subPhase * 2.0f * kPi);
            centre += ramp[2] * (subSquare ? 0.7f * fastTanh (sine * 6.0f) : sine);
        }
        if (ramp[3] > 0)
        {
            v.noiseState += noiseCoef * (rng.nextFloat() * 2.0f - 1.0f - v.noiseState);
            centre += ramp[3] * v.noiseState * 0.8f;
        }
        mixL[i] = bufL[0][i] * ramp[0] * panL[0] + bufL[1][i] * ramp[1] * panL[1] + centre * 0.7071f;
        mixR[i] = bufR[0][i] * ramp[0] * panR[0] + bufR[1][i] * ramp[1] * panR[1] + centre * 0.7071f;
        ampRamp[i] = ramp[4] * ampEnv[i];
    }

    // --- filters -------------------------------------------------------------
    const bool parallel = p.routing > 0.5f && p.filt[0].on > 0.5f && p.filt[1].on > 0.5f;
    float outL[kControl] = {}, outR[kControl] = {};
    for (int f = 0; f < 2; ++f)
    {
        const auto& q = p.filt[f];
        if (q.on < 0.5f) continue;
        const float oct = q.env * 7.0f * v.env[1].level + (mod[dCut1 + f] + mod[dCut12]) * 8.0f
                        + q.key * (v.pitch - 60.0f) / 12.0f;
        auto& flt = v.filter[f];
        flt.set (q.cutoff * std::exp2 (juce::jlimit (-12.0f, 12.0f, oct)), clamp01 (q.res + mod[dRes1 + f]), sr);
        const float drive = clamp01 (q.drive + (f == 0 ? mod[dDrive1] : 0.0f));
        const float pre = 1.0f + drive * drive * 11.0f, post = 1.0f / (1.0f + drive * 1.6f);
        const int type = (int) q.type;
        const float* inL = mixL; const float* inR = mixR;
        float* dstL = parallel ? outL : mixL; float* dstR = parallel ? outR : mixR;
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
    if (! std::isfinite (check))                                                 // never let a bad sample reach the host
    {
        for (int i = 0; i < n; ++i) { left[i] = 0; right[i] = 0; }
        v = Voice();
    }
}
} // namespace ht
