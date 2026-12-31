#include "PluginProcessor.h"
#include "IntroSound.h"
#include "Samples.h"
#include "dsp/FilterFx.h"
#include "dsp/Reverbs.h"
#include "ui/PluginEditor.h"

namespace ht
{
static juce::String formatValue (const ParamDef& d, float v)
{
    const auto& id = d.id;
    auto ends = [&id] (const char* s) { return id.endsWith (s); };
    if (id.startsWith ("fx_peq_") && id.length() > 8 && juce::CharacterFunctions::isDigit (id.getLastCharacter()))         // a band of the parametric EQ
        switch (id[7])
        {
            case 'f': return v >= 1000 ? juce::String (v / 1000, v >= 10000 ? 1 : 2) + " kHz" : (v < 100 ? juce::String (v, 1) : juce::String (juce::roundToInt (v))) + " Hz";
            case 'q': return juce::String (v, v < 10 ? 2 : 1);
            default:  return (v > 0.04f ? "+" : "") + juce::String (std::abs (v) < 0.04f ? 0.0f : v, 1) + " dB";
        }
    if (ends ("cutoff") || ends ("_freq") || ends ("_lf") || ends ("_mf") || ends ("_hf") || ends ("_lx") || ends ("_hx"))
        return v >= 1000 ? juce::String (v / 1000, v >= 10000 ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    if (id == "smp_size")                                     return juce::String (v, v < 10 ? 1 : 0) + " ms";
    if (id == "smp_dens")                                     return juce::String (v, v < 10 ? 1 : 0) + " /s";
    if (id == "smp_speed")                                    return std::abs (v) < 0.005f ? "Frozen" : juce::String (v, 2) + "x";
    if (id == "smp_grain_pitch")                              return juce::String (v * v * 24, 1) + " st";
    if (id == "smp_uni_pitch")                                return juce::String (juce::roundToInt (v * v * 100)) + " ct";
    if (id == "core_tune")                                    return (v > 0.005f ? "+" : "") + juce::String (v, 2) + " st";
    if (id == "core_out" || ends ("_out"))                    return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB";
    if (ends ("_rate"))                                       return juce::String (v, 2) + " Hz";
    if (ends ("_fine"))                                       return juce::String (juce::roundToInt (v)) + " ct";
    if (ends ("_mq") || ends ("_ratio"))                      return juce::String (v, 2) + (ends ("_ratio") ? ":1" : "");
    if (id == "volume" || (id.length() > 3 && id[id.length() - 3] == '_' && id[id.length() - 2] == 'b' && juce::CharacterFunctions::isDigit (id.getLastCharacter())) || ends ("_lg") || ends ("_mg") || ends ("_hg") || ends ("_thr") || ends ("_gain")) return juce::String (v, 1) + " dB";
    if (ends ("_time") || ends ("_haas") || ends ("_pre") || ends ("_att") || ends ("_rel"))  return juce::String (v, v < 10 ? 1 : 0) + " ms";
    if (id == "glide" || ends ("_a") || ends ("_d") || ends ("_r") || ends ("_hold") || ends ("_delay") || id == "fx_rev_decay")
        return v < 1 ? juce::String (v * 1000, v < 0.01f ? 1 : 0) + " ms" : juce::String (v, 2) + " s";
    if (ends ("_bal")) return std::abs (v) < 0.005f ? juce::String ("Even") : juce::String (juce::roundToInt (std::abs (v) * 100)) + (v < 0 ? "% early" : "% tail");
    if (ends ("_pan"))
        return std::abs (v) < 0.005f ? "C" : juce::String (juce::roundToInt (std::abs (v) * 100)) + (v < 0 ? " L" : " R");
    return juce::String (juce::roundToInt (v * 100)) + "%";
}

// A general control of an effects unit. Its name and text follow the effect that is loaded.
struct Processor::UnitNames
{
    std::array<std::atomic<float>*, kNumFx> type {}, home {};              // home: distortion type of unit A, when it is at home
    std::array<std::array<std::atomic<float>*, kFxControls>, kNumFx> value {};
    int loaded (int u) const { return type[(size_t) u] != nullptr ? (int) type[(size_t) u]->load() - 1 : (int) fxEmpty; }
    const FxControl* control (int u, int c) const
    {
        const int id = loaded (u); if (id < 0 || id == u) return nullptr;
        const auto& all = fxType (id).controls; return c < (int) all.size() ? &all[(size_t) c] : nullptr;
    }
    juce::String text (int u, int c, float v) const
    {
        const auto* q = control (u, c); if (q == nullptr) return juce::String (juce::roundToInt (v * 100)) + "%";
        const float real = q->toReal (v);
        if (q->type == FxControl::Choice) return q->items[(int) real];
        if (q->type == FxControl::Bool) return real > 0.5f ? "On" : "Off";
        if (loaded (u) == fxDist && c >= Distortion::x1) return distExtraText ((int) fxType (fxDist).controls[0].toReal (value[(size_t) u][0]->load()), c - Distortion::x1, real);
        return formatValue (ParamDef { juce::String (fxType (loaded (u)).prefix) + q->id, {}, ParamDef::Float, q->min, q->max, q->def, q->centre, {}, 3 }, real);
    }
    float parse (int u, int c, const juce::String& s) const
    {
        const auto* q = control (u, c); if (q == nullptr) return s.getFloatValue() / 100;
        if (q->type == FxControl::Choice) return q->to01 ((float) juce::jmax (0, q->items.indexOf (s)));
        if (q->type == FxControl::Bool) return s.startsWithIgnoreCase ("on") ? 1.0f : 0.0f;
        float x = s.getFloatValue();
        const auto sample = text (u, c, 1);
        if (s.containsIgnoreCase ("khz")) x *= 1000; else if (sample.endsWith (" s") && s.containsIgnoreCase ("ms")) x /= 1000; else if (sample.endsWithChar ('%')) x /= 100;
        return q->to01 (x);
    }
};
// A list that has grown since it first appeared. VST3 hosts store automation as a position from 0 to 1, so with more
// items the same position would now mean another item. Here every position that an earlier version could have written
// still finds its item. `sizes` are the lengths of the list in earlier versions, oldest first. Audio Unit hosts store
// the item's number, which stays the same by itself.
struct GrownChoice : juce::AudioParameterChoice
{
    using Places = std::vector<int>;                                                     // item at each step
    static Places grow (const Places& before, int size)
    {
        Places now ((size_t) size, -1); const auto last = (double) size - 1;
        for (size_t k = 0; k < before.size(); ++k) now[(size_t) juce::roundToInt ((double) k / (double) (before.size() - 1) * last)] = before[k];
        int next = (int) before.size(); for (auto& i : now) if (i < 0) i = next++;
        return now;
    }
    GrownChoice (const juce::ParameterID& pid, const juce::String& n, const juce::StringArray& items, const std::vector<int>& sizes)
        : AudioParameterChoice (pid, n, items, 0), last ((float) items.size() - 1), placeOf ((size_t) items.size(), 0)
    {
        Places first ((size_t) sizes[0]); for (int i = 0; i < sizes[0]; ++i) first[(size_t) i] = i;
        history.push_back (first); for (size_t k = 1; k < sizes.size(); ++k) history.push_back (grow (history.back(), sizes[k]));
        itemAt = grow (history.back(), items.size());
        for (size_t k = 0; k < itemAt.size(); ++k) placeOf[(size_t) itemAt[k]] = (int) k;
        range = { 0, last, [this] (float, float, float v) { return (float) itemFor (v); },
                  [this] (float, float, float v) { return (float) placeOf[(size_t) juce::jlimit (0, (int) last, juce::roundToInt (v))] / last; },
                  [] (float a, float b, float v) { return juce::jlimit (a, b, std::round (v)); } };
    }
    int itemFor (float v) const
    {
        const int now = juce::jlimit (0, (int) last, juce::roundToInt (v * last));
        if (std::abs (v - (float) now / last) > 1.0e-5f)                                 // not one of today's positions: was it one of an earlier version's?
            for (const auto& old : history) { const auto top = (float) old.size() - 1; const int k = juce::jlimit (0, (int) old.size() - 1, juce::roundToInt (v * top)); if (std::abs (v - (float) k / top) < 1.0e-5f) return old[(size_t) k]; }
        return itemAt[(size_t) now];
    }
    const juce::NormalisableRange<float>& getNormalisableRange() const override { return range; }
    float last; std::vector<Places> history; Places itemAt, placeOf; juce::NormalisableRange<float> range;
};
struct UnitParam : juce::AudioParameterFloat
{
    UnitParam (const juce::ParameterID& pid, const juce::String& n, float def, std::function<juce::String()> live, const juce::AudioParameterFloatAttributes& a)
        : AudioParameterFloat (pid, n, juce::NormalisableRange<float> (0, 1), def, a), current (std::move (live)) {}
    juce::String getName (int limit) const override { const auto n = current(); return (n.isEmpty() ? AudioParameterFloat::getName (limit) : n).substring (0, limit); }
    std::function<juce::String()> current;
};

juce::AudioProcessorValueTreeState::ParameterLayout Processor::createLayout (std::shared_ptr<UnitNames>& shared)
{
    shared = std::make_shared<UnitNames>();
    auto names = shared;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    Patch dummy;
    forEachParam (dummy, [&layout, names] (const ParamDef& d, float&)
    {
        const juce::ParameterID pid { d.id, d.version };
        if (d.id.length() >= 7 && d.id.startsWith ("fx_") && d.id[4] == '_')          // fx_a_type, fx_a_c1 and so on
        {
            const int u = kDefaultFxOrder[(size_t) (d.id[3] - 'a')], c = d.id.substring (6).getIntValue() - 1;
            if (d.id.endsWith ("_type"))                                             // what a unit holds changes by hand or with a preset, never by automation
            { layout.add (std::make_unique<juce::AudioParameterChoice> (pid, d.name, d.items, (int) d.def, juce::AudioParameterChoiceAttributes().withAutomatable (false))); return; }
            if (d.type == ParamDef::Float)
            {
                layout.add (std::make_unique<UnitParam> (pid, d.name, d.def, [names, u, c] { const auto* q = names->control (u, c); return q != nullptr ? "FX " + unitName (u) + " " + fxType (names->loaded (u)).name + " " + q->name : juce::String(); },
                    juce::AudioParameterFloatAttributes().withStringFromValueFunction ([names, u, c] (float v, int) { return names->text (u, c, v); }).withValueFromStringFunction ([names, u, c] (const juce::String& t) { return names->parse (u, c, t); })));
                return;
            }
        }
        switch (d.type)
        {
            case ParamDef::Bool:   layout.add (std::make_unique<juce::AudioParameterBool> (pid, d.name, d.def > 0.5f)); break;
            case ParamDef::Choice:
                if (const std::vector<int> before = d.id == "fx_dist_type" ? std::vector<int> { 4 } : d.id == "fx_flt_type" ? std::vector<int> { 2 } : d.id.startsWith ("mx") && d.id.endsWith ("_dst") ? std::vector<int> { 32, 56, 72, 269 } : d.id.startsWith ("l") && d.id.endsWith ("_shape") ? std::vector<int> { 7 } : std::vector<int>(); ! before.empty() && juce::PluginHostType::getPluginLoadedAs() == wrapperType_VST3)
                { layout.add (std::make_unique<GrownChoice> (pid, d.name, d.items, before)); break; }
                layout.add (std::make_unique<juce::AudioParameterChoice> (pid, d.name, d.items, (int) d.def)); break;
            case ParamDef::Int:    layout.add (std::make_unique<juce::AudioParameterInt> (pid, d.name, (int) d.min, (int) d.max, (int) d.def,
                                       d.id == "bend_down" ? juce::AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return v < 0 ? juce::String ("Same as up") : juce::String (v); }).withValueFromStringFunction ([] (const juce::String& t) { return t.startsWithIgnoreCase ("s") ? -1 : juce::jlimit (0, 24, t.retainCharacters ("0123456789").getIntValue()); }) : juce::AudioParameterIntAttributes())); break;
            case ParamDef::Float:
            {
                juce::NormalisableRange<float> range (d.min, d.max);
                if (d.centre > 0) range.setSkewForCentre (d.centre);
                layout.add (std::make_unique<juce::AudioParameterFloat> (pid, d.name, range, d.def,
                    juce::AudioParameterFloatAttributes()
                        .withStringFromValueFunction ([d] (float v, int) { return formatValue (d, v); })
                        .withValueFromStringFunction ([d] (const juce::String& s)
                        {
                            // Accepts what formatValue() writes, plus plain numbers in the displayed unit.
                            const float x = s.getFloatValue();
                            if (s.containsIgnoreCase ("khz")) return x * 1000.0f;
                            if (d.id.endsWith ("_bal")) return s.containsIgnoreCase ("early") ? -x / 100.0f : x / 100.0f;
                            if (d.id.endsWith ("_pan"))
                                return s.containsIgnoreCase ("c") ? 0.0f : s.containsIgnoreCase ("l") ? -x / 100.0f : x / 100.0f;
                            const auto sample = formatValue (d, d.max);
                            if (sample.endsWith (" s") && s.containsIgnoreCase ("ms")) return x / 1000.0f;
                            return sample.endsWithChar ('%') ? x / 100.0f : x;
                        })));
            }
        }
    });
    return layout;
}

Processor::Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout (names))
{
    for (int u = 0; u < kNumFx; ++u)
    {
        const auto k = "fx_" + unitName (u).toLowerCase() + "_";
        unitType[(size_t) u] = names->type[(size_t) u] = apvts.getRawParameterValue (k + "type");
        for (int c = 0; c < kFxControls; ++c) names->value[(size_t) u][(size_t) c] = apvts.getRawParameterValue (k + "c" + juce::String (c + 1));
    }
    forEachParam (smoothed, [this] (const ParamDef& d, float& field)
    {
        field = d.def;
        const bool general = d.id.startsWith ("fx_") && d.id[4] == '_';                       // these glide in the rack, which knows which of them are switches
        binds.push_back ({ apvts.getRawParameterValue (d.id), &field, d.type == ParamDef::Float && ! general, d.id.startsWith ("smp_") });
    });
    for (int i = 0; i < kNumMatrix; ++i)
    {
        int f = 0;
        for (auto* name : { "src", "via", "dst", "pol", "amt" }) routeParams[i][f++] = apvts.getRawParameterValue ("mx" + juce::String (i + 1) + "_" + name);
    }
    for (auto& c : ccMap) c = -1;
    for (auto& s : scope) s = 0;
    for (int i = 0; i < 3; ++i) setShape (i, {});
    for (auto& f : files) { f.shape[0] = f.shape[1] = FilterShape::builtin ("Flat"); f.eq = std::make_shared<const EqSetup>(); }
    for (size_t i = 0; i < order.size(); ++i) order[i] = kDefaultFxOrder[i];
    sequenced.ensureSize (8192);

    received.ensureSize (8192);
    {
        auto& f = settings(); Tuning t; t.a4 = f.getDoubleValue ("tuneA4", 440); t.name = f.getValue ("tuneName");
        for (const auto& c : juce::StringArray::fromTokens (f.getValue ("tuneCents"), " ", {})) t.cents.push_back (c.getDoubleValue());
        setTuning (t);
    }
    if (const auto start = defaultPatchFile(); start.existsAsFile())
        if (auto xml = juce::parseXML (start)) loadTree (juce::ValueTree::fromXml (*xml), Kind::Patch);
    markClean(); markSequenceClean ({}, SequenceFrom::nowhere);

    refreshUnits();
    refreshTables();
    addListener (this);
    startTimerHz (10);
}

Processor::~Processor()
{
    stopTimer();
    removeListener (this);
}

// ------------------------------------------------------------------- Audio
void Processor::prepareToPlay (double sampleRate, int maxBlock)
{
    engine.reset();
    refreshUnits();
    fx.prepare (sampleRate);
    for (auto& h : handed) h = {}; refreshFiles();
    core.prepare (sampleRate);
    transportWasRunning = false;
    sequencer.prepare (sampleRate);
    half2.reset(); half4.reset(); straight2.reset(); straight4.reset(); straightRest = 0;
    snap = true;
    soundChanged = false; dip = 1; dipHold = 0;
    lastOversampling = 0;
    freePpq = 0;
    loadMeter.reset (sampleRate, maxBlock);
}

void Processor::reset()
{
    engine.reset();
    fx.reset();
    core.reset();
    sequencer.reset();
    half2.reset(); half4.reset(); straight2.reset(); straight4.reset(); straightRest = 0;
}

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

// Copies parameters into the patch; continuous ones glide over about 5 ms.
void Processor::updatePatch (int n)
{
    const float k = snap ? 1.0f : 1.0f - std::exp ((float) -n / (0.005f * (float) getSampleRate()));
    for (auto& b : binds)
    {
        const float target = b.source->load (std::memory_order_relaxed);
        *b.target = b.smooth ? *b.target + k * (target - *b.target) : target;
    }
    glideStep = k;
    snap = false;
}

void Processor::renderChunk (float* l, float* r, int n, double bpm, double ppq, bool isPlaying)
{
    const bool best = isNonRealtime() && prefs->exportBest.load (std::memory_order_relaxed) != 0;        // exporting: time does not matter
    const int over = best ? 4 : 1 << juce::jlimit (0, 2, (int) smoothed.quality);
    fx.maxOversampling = best ? 3 : prefs->fxOver.load (std::memory_order_relaxed);
    core.doubleRate = best || prefs->coreDouble.load (std::memory_order_relaxed) != 0;
    if (over != lastOversampling)
    {
        lastOversampling = over;
        engine.setSampleRate (getSampleRate() * over);
        half2.reset(); half4.reset(); straight2.reset(); straight4.reset(); straightRest = 0;
    }
    float a[2][kFxChunk * 4] = {}, b[2][kFxChunk * 2], own[2][kFxChunk * 4] = {}, sl[kFxChunk], sr[kFxChunk]; float* const straight[2] = { own[0], own[1] };
    if (engine.render (a[0], a[1], straight, n * over, smoothed, *playing[0], *playing[1], bpm, ppq, isPlaying)) straightRest = 128;
    auto down = [&] (float (&from)[2][kFxChunk * 4], HalfBand& first, HalfBand& second, float* toL, float* toR)
    {
        if (over == 4)
        {
            first.process (from[0], from[1], b[0], b[1], n * 2);
            second.process (b[0], b[1], toL, toR, n);
        }
        else if (over == 2) second.process (from[0], from[1], toL, toR, n);
        else { std::copy (from[0], from[0] + n, toL); std::copy (from[1], from[1] + n, toR); }
    };
    down (a, half4, half2, l, r);
    const bool joined = straightRest > 0;
    if (joined) { down (own, straight4, straight2, sl, sr); straightRest -= n; if (straightRest <= 0) { straight2.reset(); straight4.reset(); } }

    float mods[kNumDests];
    for (int d = 0; d < kNumDests; ++d) mods[d] = engine.liveMod (d);
    core.process (l, r, n, smoothed, mods, engine.soundingPitch(), bpm, ppq, isPlaying, 0);
    fx.process (l, r, n, smoothed, mods, bpm, getFxOrder(), glideStep);
    core.process (l, r, n, smoothed, mods, engine.soundingPitch(), bpm, ppq, isPlaying, 1);
    if (joined) for (int i = 0; i < n; ++i) { l[i] += sl[i]; r[i] += sr[i]; }

    // Around a change of patch the output ducks for about 15 ms. Without it, the first moment of the new
    // sound would play at the old sound's volume. The sequencer and the effect tails carry on underneath.
    const float dipFrom = dip;
    if (dipHold > 0) { dip = 0; dipHold -= n; snap = true; }                    // the new values take over at once while it is silent
    else dip = juce::jmin (1.0f, dip + (float) n / (0.006f * (float) getSampleRate()));

    const float gain = smoothed.volume <= -47.9f ? 0.0f : juce::Decibels::decibelsToGain (smoothed.volume);
    for (int i = 0; i < n; ++i)
    {
        const float g = gain * (dipFrom + (dip - dipFrom) * (float) (i + 1) / (float) n);
        l[i] *= g; r[i] *= g;
        if (! (std::abs (l[i]) < 16.0f && std::abs (r[i]) < 16.0f)) { l[i] = r[i] = 0; }      // also catches NaN
    }
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const juce::AudioProcessLoadMeasurer::ScopedTimer timer (loadMeter, buffer.getNumSamples());
    const int total = buffer.getNumSamples();
    buffer.clear();
    if (total == 0 || buffer.getNumChannels() < 2) return;

    {
        const juce::SpinLock::ScopedTryLockType lock (tableLock);
        if (lock.isLocked())
        {
            for (int i = 0; i < 2; ++i) playing[i] = pending[i];
            for (size_t i = 0; i < 3; ++i) if (shapesPlaying[i] != shapesPending[i]) { shapesPlaying[i] = shapesPending[i]; engine.drawn[i] = shapesPlaying[i]->data(); }
            if (samplesPlaying != samplesPending) { samplesPlaying = samplesPending; engine.samples = samplesPlaying; }
        }
    }

    double bpm = 140, ppq = freePpq;
    bool transport = false; Sequencer::Loop loop;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            if (auto t = pos->getBpm()) if (*t > 1) bpm = *t;
            if (auto q = pos->getPpqPosition(); q && pos->getIsPlaying()) { ppq = *q; transport = true; }
            if (transport && pos->getIsLooping()) if (auto points = pos->getLoopPoints(); points && points->ppqEnd > points->ppqStart) loop = { points->ppqStart, points->ppqEnd };
        }
    bpmForUi.store (bpm, std::memory_order_relaxed);

    if (const int v = wheelBend.exchange (-1); v >= 0) midi.addEvent (juce::MidiMessage::pitchWheel (1, v), 0);
    if (const int v = wheelMod.exchange (-1); v >= 0)  midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, v), 0);
    if (const int action = prefs->transportStop.load (std::memory_order_relaxed); action != 0 && transportWasRunning && ! transport)
    {
        if (action == 1) engine.letGo(); else { engine.silence(); fx.reset(); core.reset(); }
    }
    transportWasRunning = transport;
    const auto& in = filterMidi (midi);
    if (&in != &midi) midi.swapWith (received);
    keyboard.processNextMidiBuffer (midi, 0, total, true);
    handleLearn (midi);
    for (auto& b : binds) if (! b.smooth || (snap && b.early)) *b.target = b.source->load (std::memory_order_relaxed);
    if (soundChanged.exchange (false)) { dipHold = (int) (0.009 * getSampleRate()); engine.fitVoices (smoothed); }
    sequenced.clear();
    sequencer.process (midi, sequenced, total, bpm, ppq, transport, smoothed, pattern, loop);
    midi.clear();
    playAudition (total);

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    const double beatsPerSample = bpm / (60.0 * getSampleRate());
    auto it = sequenced.cbegin();
    for (int pos = 0; pos < total;)
    {
        while (it != sequenced.cend() && (*it).samplePosition <= pos) { engine.handleMidi ((*it).getMessage(), smoothed); ++it; }
        int next = juce::jmin (total, pos + kFxChunk);
        if (it != sequenced.cend()) next = juce::jmin (next, (*it).samplePosition);
        updatePatch (next - pos);
        renderChunk (l + pos, r + pos, next - pos, bpm, ppq + pos * beatsPerSample, transport);
        pos = next;
    }
    freePpq = ppq + total * beatsPerSample;

    mixIntro (buffer, transport);

    float top = 0;
    int w = scopePos.load (std::memory_order_relaxed);
    for (int i = 0; i < total; ++i)
    {
        top = juce::jmax (top, std::abs (l[i]), std::abs (r[i]));
        scope[(size_t) w].store (0.5f * (l[i] + r[i]), std::memory_order_relaxed);
        w = (w + 1) & (kScope - 1);
    }
    scopePos.store (w, std::memory_order_release);
    peak.store (juce::jmax (top, peak.load() * 0.9f), std::memory_order_relaxed);
}

// Notes of the pattern that are clicked. They go straight to the voices, so the sequencer never hears of them. A click
// shorter than a block still sounds: a note lasts at least a tenth of a second, and never more than eight.
void Processor::playAudition (int numSamples)
{
    const int wanted = auditionWanted.load (std::memory_order_acquire); const double rate = getSampleRate();
    if (wanted != auditionSeen)
    {
        auditionSeen = wanted; auditionAge = 0; auditionOn = true;
        engine.audition ((wanted >> 7) & 127, (float) (wanted & 127) / 127.0f, smoothed);
    }
    else if (auditionOn)
    {
        auditionAge += numSamples;
        if ((auditionEnded.load (std::memory_order_acquire) == wanted && auditionAge > 0.1 * rate) || auditionAge > 8 * rate) { engine.endAudition(); auditionOn = false; }
    }
}
void Processor::audition (int note, float vel)
{
    auditionSerial = (auditionSerial + 1) & 0xffff;
    auditionWanted.store ((auditionSerial << 14) | (juce::jlimit (0, 127, note) << 7) | juce::jlimit (1, 127, juce::roundToInt (vel * 127)), std::memory_order_release);
}
void Processor::endAudition() { auditionEnded.store (auditionWanted.load(), std::memory_order_release); }

// ---------------------------------------------- The sequence and its preset
std::vector<float> Processor::sequenceSettings() const
{
    std::vector<float> v; for (auto* p : getParameters()) if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (p); q != nullptr && inScope (Kind::Seq, q->paramID) && q->paramID != "seq_mode") v.push_back (q->getValue());
    v.push_back (value ("seq_mode") > 1.5f ? 1.0f : 0.0f); return v;                    // switching it on or off does not change the pattern; sequencer or arpeggiator does
}
void Processor::markSequenceClean (const juce::String& name, SequenceFrom from)
{
    sequence.name = name; sequence.from = from; sequence.clean = pattern.values(); sequence.cleanSettings = sequenceSettings();
}
bool Processor::sequenceEmpty() const { for (int s = 0; s < kMaxSteps; ++s) if (pattern.get (laneOn, s) > 0.5f) return false; return true; }
bool Processor::sequenceModified() const
{
    if (pattern.values() != sequence.clean) return true;
    const auto now = sequenceSettings(); if (now.size() != sequence.cleanSettings.size()) return true;
    for (size_t i = 0; i < now.size(); ++i) if (std::abs (now[i] - sequence.cleanSettings[i]) > 1.0e-5f) return true;
    return false;
}
void Processor::clearSequence() { loadTree (juce::ValueTree ("HypertranceSynth"), Kind::Seq); markSequenceClean ({}, SequenceFrom::nowhere); }

// Channel, velocity and pedal preferences, for what comes in from outside. With the defaults nothing is touched.
const juce::MidiBuffer& Processor::filterMidi (const juce::MidiBuffer& in)
{
    const int channel = prefs->mpe.load() != 0 ? 0 : prefs->channel.load(), curve = prefs->velocity.load(); const bool pedal = prefs->pedal.load() != 0;
    if (in.isEmpty() || (channel == 0 && curve == 1 && pedal)) return in;
    received.clear();
    for (const auto meta : in)
    {
        const auto* d = meta.data; const int status = d[0] & 0xf0;
        if (status >= 0x80 && status < 0xf0 && channel != 0 && (d[0] & 0x0f) != channel - 1) continue;
        if (status == 0xb0 && ! pedal && meta.numBytes > 1 && d[1] == 64) continue;
        if (status == 0x90 && meta.numBytes > 2 && d[2] > 0)
        {
            const juce::uint8 shaped[3] = { d[0], d[1], (juce::uint8) juce::jlimit (1, 127, juce::roundToInt (127 * Prefs::shapeVelocity ((float) d[2] / 127.0f, curve))) };
            received.addEvent (shaped, 3, meta.samplePosition);
        }
        else received.addEvent (d, meta.numBytes, meta.samplePosition);
    }
    return received;
}

// The intro never plays over a running transport or into an offline render.
void Processor::mixIntro (juce::AudioBuffer<float>& buffer, bool transportRunning)
{
    const juce::SpinLock::ScopedTryLockType lock (introLock);
    if (! lock.isLocked() || introPos < 0 || introSound == nullptr) return;
    if (isNonRealtime()) { introPos = -1; return; }
    const bool stop = introStop.load() || transportRunning;
    const int n = juce::jmin (buffer.getNumSamples(), introSound->getNumSamples() - introPos);
    const float fade = 1.0f / (0.08f * (float) getSampleRate());
    for (int i = 0; i < n; ++i)
    {
        if (stop) introGain = juce::jmax (0.0f, introGain - fade);
        for (int c = 0; c < 2; ++c) buffer.addSample (c, i, introGain * introSound->getSample (c, introPos + i));
    }
    introPos += n;
    if (introPos >= introSound->getNumSamples() || introGain <= 0) introPos = -1;
}

void Processor::playIntroSound()
{
    const double rate = getSampleRate();
    if (rate <= 0) return;
    if (introSound == nullptr || ! juce::approximatelyEqual (introRate, rate))
    {
        auto fresh = std::make_shared<juce::AudioBuffer<float>> (intro::renderSound (rate));
        const juce::SpinLock::ScopedLockType lock (introLock);
        std::swap (introSound, fresh);
        introRate = rate;
        introPos = -1;
    }
    const juce::SpinLock::ScopedLockType lock (introLock);
    introStop = false;
    introGain = 1;
    introPos = 0;
}

void Processor::readScope (float* dest, int num) const
{
    int start = scopePos.load (std::memory_order_acquire) - num;
    for (int i = 0; i < num; ++i) dest[i] = scope[(size_t) ((start + i) & (kScope - 1))].load (std::memory_order_relaxed);
}

// -------------------------------------------------------------- Parameters
int Processor::paramIndex (const juce::String& id) const
{
    auto* p = apvts.getParameter (id);
    return p != nullptr ? p->getParameterIndex() : -1;
}

void Processor::setValue (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
    else jassertfalse;
}

Patch Processor::currentPatch() const
{
    Patch p;
    forEachParam (p, [this] (const ParamDef& d, float& f) { f = value (d.id); });
    return p;
}

bool Processor::inScope (Kind kind, const juce::String& id, const juce::String& unit)
{
    if (kind == Kind::Shape || kind == Kind::FilterShape) return false;       // carries no parameters
    const bool fxParam = id.startsWith ("fx_"), seqParam = id.startsWith ("seq_");
    const auto prefix = unit.upToFirstOccurrenceOf ("@", false, false);
    switch (kind)
    {
        case Kind::Session:     return true;
        case Kind::Patch:       return ! seqParam && id != "quality";     // the sequence is its own thing; quality is a CPU choice
        case Kind::FxChainKind: return fxParam;
        case Kind::Seq:         return seqParam && id != "seq_retrig";      // how it answers to the keys is a way of playing, not part of a pattern
        case Kind::FxUnit:      return id.startsWith (prefix) && ! id.endsWith ("_on");
        case Kind::Core:        return id.startsWith ("core_") && id != "core_on";
        case Kind::Sampler:     return id.startsWith ("smp_") && id != "smp_on";
        case Kind::Shape: case Kind::FilterShape: return false;
        case Kind::Osc:         return id.startsWith ("o1_") || id.startsWith ("o2_") || id.startsWith ("sub_") || id.startsWith ("noise_")
                                    || id == "sync" || id == "fm" || id == "ring" || id == "analog";
    }
    return false;
}

FxOrder Processor::getFxOrder() const
{
    FxOrder o;
    for (size_t i = 0; i < o.size(); ++i) o[i] = order[i].load (std::memory_order_relaxed);
    auto check = o;                                              // a half-written order is ignored for one chunk
    std::sort (check.begin(), check.end());
    for (int i = 0; i < kNumFx; ++i) if (check[(size_t) i] != i) return kDefaultFxOrder;
    return o;
}
void Processor::setFxOrder (const FxOrder& o) { for (size_t i = 0; i < o.size(); ++i) order[i] = o[i]; }

// ------------------------------------------------------------- Effects rack
int Processor::fxIn (int u) const { const int t = (int) unitType[(size_t) u]->load() - 1; return t < 0 ? (int) fxEmpty : t; }
juce::String Processor::fxOnId (int u) const { return fxIn (u) == u ? juce::String (fxType (u).prefix) + "on" : "fx_" + unitName (u).toLowerCase() + "_on"; }
juce::String Processor::fxId (int u, int c) const { const int id = fxIn (u); return id == u ? juce::String (fxType (u).prefix) + fxType (u).controls[(size_t) c].id : "fx_" + unitName (u).toLowerCase() + "_c" + juce::String (c + 1); }
juce::String Processor::fxPresetUnit (int u) const { const int id = fxIn (u); return juce::String (fxType (id).prefix) + (id == u ? juce::String() : "@" + juce::String (u)); }
// A window may still ask for a control of the effect that was in the unit a moment ago. That gets 0, not another effect's memory
float Processor::fxValue (int u, int c) const { const int id = fxIn (u); if (c < 0 || c >= (int) fxType (id).controls.size()) return 0; const float v = value (fxId (u, c)); return id == u ? v : fxType (id).controls[(size_t) c].toReal (v); }
void Processor::setFxValue (int u, int c, float real) { const int id = fxIn (u); if (c < 0 || c >= (int) fxType (id).controls.size()) return; setValue (fxId (u, c), id == u ? real : fxType (id).controls[(size_t) c].to01 (real)); }

void Processor::setFx (int u, int next)
{
    const int now = fxIn (u); if (now == next) return;
    beginEdit();
    const auto k = "fx_" + unitName (u).toLowerCase() + "_";
    const bool wasOn = now == fxEmpty || value (fxOnId (u)) > 0.5f;
    auto general = [&k] (int c) { return k + "c" + juce::String (c + 1); };
    std::array<float, kFxControls> old {}, fresh {};
    for (int c = 0; c < kFxControls; ++c) old[(size_t) c] = value (general (c));
    if (next != fxEmpty) { const auto& all = fxType (next).controls; for (int c = 0; c < kFxControls; ++c) fresh[(size_t) c] = c < (int) all.size() ? all[(size_t) c].to01 (all[(size_t) c].def) : 0.5f; }
    {
        const juce::ScopedLock held (unitLock);                 // not while telling the host about changes: it may be saving the project
        if (now != fxEmpty && now != u) fxMemory[{ u, now }] = old;
        if (const auto known = fxMemory.find ({ u, next }); known != fxMemory.end()) fresh = known->second;
    }
    if (next != fxEmpty && next != u) for (int c = 0; c < kFxControls; ++c) setValue (general (c), fresh[(size_t) c]);
    setValue (k + "type", (float) (next == fxEmpty ? 0 : next + 1));
    if (next != fxEmpty) setValue (fxOnId (u), wasOn);
    refreshUnits();
    updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withParameterInfoChanged (true));
}
void Processor::setDistortionType (int u, int type)
{
    beginEdit();
    setFxValue (u, Distortion::type_, (float) type);
    for (int i = 0; i < 3; ++i) setFxValue (u, Distortion::x1 + i, distInfo (type).def[i]);
}
void Processor::setCompressorMode (int u, int mode)
{
    beginEdit();
    const auto& t = fxType (fxComp); setFxValue (u, t.find ("mode"), (float) mode);
    setFxValue (u, t.find ("up"), mode == cmMultiband ? 0.0f : 1.0f);         // only OTT also lifts what is quiet, until it is asked for
}
void Processor::setFilterType (int u, int type)
{
    beginEdit(); const float now = fxValue (u, flt::freq); const auto& was = filterFxInfo ((int) fxValue (u, flt::type)); const auto& next = filterFxInfo (type);
    setFxValue (u, flt::type, (float) type);
    const float before = was.freq > 0 ? was.freq : fxType (fxFilter).controls[flt::freq].def, start = next.freq > 0 ? next.freq : fxType (fxFilter).controls[flt::freq].def;
    if (std::abs (now / before - 1) < 0.02f || (next.freq > 0 && (now > 6000 || now < 60))) setFxValue (u, flt::freq, start);
    if (type == ffShape && files[(size_t) u].shape[0]->name == "Flat" && files[(size_t) u].shape[1]->name == "Flat") { setFilterShape (u, 0, *FilterShape::builtin ("Vowel ah")); setFilterShape (u, 1, *FilterShape::builtin ("Vowel ee")); }        // something to hear
}
void Processor::setReverbType (int u, int type)
{
    beginEdit(); setFxValue (u, rev::type, (float) type); setFxValue (u, rev::character, reverbInfo (type).def);
    if (reverbInfo (type).decay > 0) setFxValue (u, rev::decay, reverbInfo (type).decay);                 // two and a half seconds is a lot for a room and little for a hall
    if (type == rvConvolution && files[(size_t) u].impulse == nullptr) setImpulse (u, samples::builtin ("Concrete stairwell"));
}
int Processor::variantOf (int u) const
{
    const int id = fxIn (u); const int c = id == fxDist ? (int) Distortion::type_ : id == fxComp ? fxType (fxComp).find ("mode") : id == fxFilter ? (int) flt::type : id == fxReverb ? (int) rev::type : -1;
    return c < 0 ? -1 : (int) fxValue (u, c);
}

// ------------------------------------------- Curves and impulse responses
void Processor::setFilterShape (int u, int which, FilterShape s) { s.tidy(); files[(size_t) u].shape[which] = std::make_shared<const FilterShape> (std::move (s)); refreshFiles(); }
void Processor::setImpulse (int u, SampleSet::Ptr s) { files[(size_t) u].impulse = std::move (s); refreshFiles(); }
void Processor::setUnitFiles (int u, const UnitFiles& f) { auto& mine = files[(size_t) u]; mine = f; for (auto& s : mine.shape) if (s == nullptr) s = FilterShape::builtin ("Flat"); if (mine.eq == nullptr) mine.eq = std::make_shared<const EqSetup>(); refreshFiles(); }
juce::Result Processor::readImpulse (const juce::File& f, SampleSet::Ptr& out, juce::String& remark)
{
    Zone z; if (const auto r = samples::read (f, z); r.failed()) return r;
    const auto& s = *z.sample; const double seconds = s.frames / s.rate; float top = 0; for (int c = 0; c < s.channels; ++c) for (int i = 0; i < s.frames; ++i) top = juce::jmax (top, std::abs (s.data (c, 0)[i]));
    if (top < 1.0e-5f) return juce::Result::fail (f.getFileName() + " is silent.");
    remark = seconds > ImpulseAsset::kLongest ? "This is " + juce::String (seconds, 0) + " seconds long. " + juce::String ((int) ImpulseAsset::kLongest) + " seconds from Start are used." : juce::String();
    if (seconds > ImpulseAsset::kMostRead)                    // a whole song: what lies further back could never be heard, and would only make the project large
    {
        const int n = (int) (ImpulseAsset::kMostRead * s.rate); juce::AudioBuffer<float> b (s.channels, n); for (int c = 0; c < s.channels; ++c) b.copyFrom (c, 0, s.data (c, 0), n);
        z.sample = SampleData::create (b, s.rate, s.name, {}, s.bits); remark = "This is very long, so only its first " + juce::String ((int) ImpulseAsset::kMostRead) + " seconds were kept.";
    }
    auto set = std::make_shared<SampleSet>(); set->name = z.name; z.own = false; set->zones.push_back (std::move (z)); out = set; return juce::Result::ok();
}
juce::Result Processor::readFilterShape (const juce::File& f, FilterShape& out)
{
    Zone z; if (const auto r = samples::read (f, z); r.failed()) return r;
    const auto& s = *z.sample; juce::AudioBuffer<float> b (s.channels, s.frames); for (int c = 0; c < s.channels; ++c) b.copyFrom (c, 0, s.data (c, 0), s.frames);
    if (const auto r = FilterShape::analyse (b, s.rate, out); r.failed()) return juce::Result::fail (f.getFileName() + ": " + r.getErrorMessage());
    out.name = z.name; out.source = f.getFullPathName(); return juce::Result::ok();
}
juce::String Processor::impulseTrouble (int u) const
{
    const auto& i = files[(size_t) u].impulse; if (i == nullptr || i->zones.empty()) return "No impulse response";
    return i->zones[0].sample == nullptr ? "Missing: " + i->zones[0].name : juce::String();
}
void Processor::previewImpulse (int u)
{
    const auto i = files[(size_t) u].impulse; const double rate = getSampleRate(); if (i == nullptr || i->zones.empty() || i->zones[0].sample == nullptr || rate <= 0) return;
    const auto& s = *i->zones[0].sample; const int frames = juce::jmin (s.frames, (int) (ImpulseAsset::kLongest * s.rate)); std::vector<float> x[2]; for (int c = 0; c < 2; ++c) x[c] = ImpulseAsset::resampled (s.data (juce::jmin (c, s.channels - 1), 0), frames, s.rate, rate);
    auto b = std::make_shared<juce::AudioBuffer<float>> (2, (int) x[0].size()); for (int c = 0; c < 2; ++c) b->copyFrom (c, 0, x[c].data(), (int) x[c].size()); if (const float top = b->getMagnitude (0, b->getNumSamples()); top > 0) b->applyGain (0.5f / top);
    const juce::SpinLock::ScopedLockType lock (introLock); std::swap (introSound, b); introRate = 0; introStop = false; introGain = 1; introPos = 0;
}

// ---------------------------------------------------------- Parametric EQ
void Processor::setEq (int u, EqSetup e) { e.tidy(); if (e == eq (u)) return; files[(size_t) u].eq = std::make_shared<const EqSetup> (std::move (e)); refreshFiles(); }
int Processor::addEqBand (int u, float hz, float db, int type)
{
    auto e = eq (u); const int b = e.unused(); if (b < 0 || fxIn (u) != fxParam) return -1;
    beginEdit (Snapshot::sound); auto& q = e.band[(size_t) b]; q = {}; q.used = true; q.type = juce::jlimit (0, kNumEqTypes - 1, type); const bool level = eqTypeInfo (q.type).gain; q.slope = q.type == eqHighPass || q.type == eqLowPass ? 24 : 12;
    setFxValue (u, peq::control (b, peq::freq), juce::jlimit (20.0f, 20000.0f, hz)); setFxValue (u, peq::control (b, peq::gain), level ? juce::jlimit (-30.0f, 30.0f, db) : 0.0f);
    setFxValue (u, peq::control (b, peq::q), q.type == eqBell || q.type == eqBandPass ? 1.0f : q.type == eqNotch ? 3.0f : 0.70710678f); setFxValue (u, peq::control (b, peq::dyn), 0); setEq (u, e); return b;
}
void Processor::removeEqBand (int u, int b)
{
    auto e = eq (u); if (b < 0 || b >= kEqBands || ! e.band[(size_t) b].used) return;
    beginEdit (Snapshot::sound); const int letter = unitLetter (u);
    for (int i = 0; i < kNumMatrix; ++i)                       // a band that comes later in its place must not be moved by what was patched to this one
        if (const auto at = fxPlaceOf (routing::get (*this, i).dst); at.letter == letter && at.control >= peq::control (b, 0) && at.control < peq::control (b + 1, 0)) for (auto* what : { "src", "via", "dst", "amt", "pol" }) setValue (routing::id (i, what), 0);
    e.band[(size_t) b] = {}; setEq (u, e);
}
bool Processor::shownControl (int u, int c) const
{
    const int id = fxIn (u); if (c < 0 || c >= (int) fxType (id).controls.size() || controlLabel (id, variantOf (u), c) == nullptr) return false;
    if (id == fxDist && c >= Distortion::x1) return distInfo ((int) fxValue (u, Distortion::type_)).extra[c - Distortion::x1] != nullptr;
    if (id != fxParam || c < peq::first) return true;
    const auto& b = eq (u).band[(size_t) ((c - peq::first) / 4)]; const int what = (c - peq::first) % 4; const auto& t = eqTypeInfo (b.type); return b.used && (what == peq::freq || (what == peq::q ? t.q : t.gain));
}

// Gives each unit what its effect needs, ready to run. Quick when nothing has changed.
void Processor::refreshFiles()
{
    const juce::ScopedLock held (unitLock); const double rate = getSampleRate();
    auto hand = [this] (int u, std::shared_ptr<FxAsset> a) { assetPool.push_back (a); fx.give (u, std::move (a)); };
    for (int u = 0; u < kNumFx; ++u)
    {
        const int id = fxIn (u); auto& was = handed[(size_t) u]; const auto& f = files[(size_t) u]; Handed now; now.fx = id;
        if (id == fxFilter)
        {
            now.a = f.shape[0].get(); now.b = f.shape[1].get(); if (was.fx == id && was.a == now.a && was.b == now.b) continue;
            auto a = std::make_shared<ShapeAsset>(); a->a = f.shape[0]; a->b = f.shape[1]; hand (u, a);
        }
        else if (id == fxParam)
        {
            now.a = f.eq.get(); if (was.fx == id && was.a == now.a) continue;
            hand (u, std::make_shared<EqAsset> (f.eq));
        }
        else if (id == fxReverb)
        {
            if (rate <= 0 || (int) fxValue (u, rev::type) != rvConvolution) continue;                     // made when it is wanted
            const auto s = f.impulse != nullptr && ! f.impulse->zones.empty() ? f.impulse->zones[0].sample : SampleData::Ptr();
            now.a = s.get(); now.rate = rate; if (s != nullptr) for (int k = 0; k < 4; ++k) now.cut[k] = fxValue (u, rev::start + k);
            if (was.fx == id && was.a == now.a && juce::exactlyEqual (was.rate, rate) && std::equal (now.cut, now.cut + 4, was.cut)) continue;
            std::shared_ptr<ImpulseAsset> a;
            if (s != nullptr)
            {
                auto& r = resampled[(size_t) u];
                if (r.of != s.get() || ! juce::exactlyEqual (r.rate, rate)) { r = { s.get(), rate, {} }; const int frames = juce::jmin (s->frames, (int) (ImpulseAsset::kMostRead * s->rate)); for (int c = 0; c < s->channels; ++c) r.data.push_back (ImpulseAsset::resampled (s->data (c, 0), frames, s->rate, rate)); }
                a = ImpulseAsset::make (r.data, { now.cut[0], juce::jmax (now.cut[0], now.cut[1]), now.cut[2] > 0.5f, now.cut[3] > 0.5f }, rate);
            }
            hand (u, a != nullptr ? a : ImpulseAsset::silent());
        }
        was = now;
    }
}
juce::ValueTree Processor::filesTree (int u) const
{
    juce::ValueTree t ("UnitFiles"); t.setProperty ("unit", u, nullptr); const auto& f = files[(size_t) u];
    for (int k = 0; k < 2; ++k) if (f.shape[k]->name != "Flat") { juce::ValueTree s ("FilterShape"); s.setProperty ("slot", k, nullptr); s.setProperty ("name", f.shape[k]->name, nullptr); s.setProperty ("points", f.shape[k]->toString(), nullptr); t.appendChild (s, nullptr); }
    if (f.eq->count() > 0) { juce::ValueTree e ("EqBands"); e.setProperty ("bands", f.eq->toString(), nullptr); t.appendChild (e, nullptr); }
    if (f.impulse != nullptr) { const int rule = prefs->embed.load(); t.appendChild (samples::toTree (*f.impulse, rule == 1 ? std::numeric_limits<juce::int64>::max() : rule == 2 ? 0 : 24LL * 1024 * 1024), nullptr); }
    return t;
}
void Processor::loadFiles (int u, const juce::ValueTree& t)
{
    UnitFiles f; for (auto& s : f.shape) s = FilterShape::builtin ("Flat");
    f.eq = std::make_shared<const EqSetup> (EqSetup::fromString (t.getChildWithName ("EqBands")["bands"].toString()));
    for (const auto& c : t)
    {
        if (c.hasType ("FilterShape")) { FilterShape s (c["name"].toString()); if (const auto b = c["points"].toString(); b.isEmpty()) { if (auto q = FilterShape::builtin (s.name)) f.shape[(int) c["slot"] == 1 ? 1 : 0] = q; } else if (FilterShape::fromString (b, s)) { s.tidy(); f.shape[(int) c["slot"] == 1 ? 1 : 0] = std::make_shared<const FilterShape> (std::move (s)); } }
        else if (c.hasType ("Samples")) f.impulse = samples::fromTree (c);
    }
    files[(size_t) u] = f;
}

// What a target of the router is called now. A control of an effects unit goes by the effect that is in the unit
juce::String Processor::destName (int d) const
{
    int u = -1, control = -1;
    if (const auto at = fxPlaceOf (d); at.letter >= 0) { u = kDefaultFxOrder[(size_t) at.letter]; control = at.control; }
    else if (d >= dFxMain && d < dCoreX) { u = kDefaultFxOrder[(size_t) ((d - dFxMain) % 10)]; const auto& t = fxType (fxIn (u)); control = d < dFxMix ? t.main : t.mix; }
    if (u < 0) return choices::dests()[d];
    const int id = fxIn (u); const auto& t = fxType (id); const int letter = unitLetter (u);
    if (d >= dFxControl && fxDest (letter, id, control) == dOff) control = -1;
    if (control < 0) return "FX " + unitName (u) + " (unused)";
    const char* called = controlLabel (id, variantOf (u), control); if (called == nullptr) return "FX " + unitName (u) + " (unused)"; juce::String label (called);
    if (id == fxFilter && control >= flt::band1) label = "Band " + label;
    if (id == fxDist && control >= Distortion::x1) { const auto* own = distInfo ((int) fxValue (u, Distortion::type_)).extra[control - Distortion::x1]; if (own == nullptr) return "FX " + unitName (u) + " (unused)"; label = own; }
    if (id == fxParam && control >= peq::first) label = "band " + juce::String ((control - peq::first) / 4 + 1) + " " + (label == "Q" ? label : label.toLowerCase());
    if (id == fxComp && control >= t.find ("lg") && control <= t.find ("hg")) label << " gain";
    static const std::map<int, const char*> brief { { fxDist, "Dist" }, { fxFilter, "FX filter" }, { fxComp, "Comp" }, { fxParam, "Param EQ" } };
    const auto b = brief.find (id); int same = 0; for (int k = 0; k < kNumFx; ++k) same += fxIn (k) == id;
    return (b != brief.end() ? juce::String (b->second) : juce::String (t.name)) + " " + (label.length() > 1 && ! juce::CharacterFunctions::isUpperCase (label[1]) ? label.substring (0, 1).toLowerCase() + label.substring (1) : label) + (same > 1 ? " (" + unitName (u) + ")" : juce::String());
}
void Processor::refreshUnits()
{
    const juce::ScopedLock held (unitLock);
    for (int u = 0; u < kNumFx; ++u) fx.install (u, fxIn (u));
    refreshFiles();
}

// ------------------------------------------------------------------- Tuning
void Processor::setTuning (const Tuning& t, bool asDefault)
{
    tuning = t; tuning.a4 = juce::jlimit (380.0, 500.0, t.a4);
    const int n = (int) tuning.cents.size(); const double octave = n > 0 ? tuning.cents.back() : 1200, shift = 12 * std::log2 (tuning.a4 / 440);
    for (int key = 0; key < 128; ++key)
    {
        double offset = shift;
        if (n > 0)                                        // middle C is the root and keeps its equal-tempered pitch
        {
            const int d = key - 60, turn = (int) std::floor ((double) d / n), step = d - turn * n;
            offset += (turn * octave + (step == 0 ? 0.0 : tuning.cents[(size_t) step - 1])) / 100 - d;
        }
        engine.tuning[(size_t) key].store (std::abs (offset) < 1.0e-9 ? 0.0f : (float) offset);
    }
    if (! asDefault) return;
    juce::StringArray c; for (double v : tuning.cents) c.add (juce::String (v, 6));
    settings().setValue ("tuneA4", tuning.a4); settings().setValue ("tuneName", tuning.name); settings().setValue ("tuneCents", c.joinIntoString (" ")); settings().saveIfNeeded();
}
// Scala .scl: a description, the number of steps, then one step per line as cents (with a point) or as a ratio.
juce::Result Processor::readScala (const juce::String& text, Tuning& t)
{
    juce::StringArray lines; for (const auto& l : juce::StringArray::fromLines (text)) if (! l.trimStart().startsWithChar ('!')) lines.add (l.trim());
    if (lines.size() < 2) return juce::Result::fail ("This is not a Scala scale file.");
    const int n = lines[1].getIntValue(); if (n < 1 || n > 127) return juce::Result::fail ("The scale must have between 1 and 127 steps.");
    std::vector<double> cents;
    for (int i = 2; i < lines.size() && (int) cents.size() < n; ++i)
    {
        const auto v = lines[i].initialSectionContainingOnly ("0123456789./-"); if (v.isEmpty()) continue;
        if (v.containsChar ('.')) cents.push_back (v.getDoubleValue());
        else { const double a = v.getDoubleValue(), b = v.containsChar ('/') ? v.fromFirstOccurrenceOf ("/", false, false).getDoubleValue() : 1; if (a <= 0 || b <= 0) return juce::Result::fail ("The scale has a step that is not a number."); cents.push_back (1200 * std::log2 (a / b)); }
    }
    if ((int) cents.size() != n) return juce::Result::fail ("The file says " + juce::String (n) + " steps but lists " + juce::String ((int) cents.size()) + ".");
    if (cents.back() < 1) return juce::Result::fail ("The last step must be above the first.");
    t.cents = std::move (cents); return juce::Result::ok();
}

// ------------------------------------------------------------ Starting point
juce::File Processor::defaultPatchFile (bool toWrite) 
{
    const auto now = juce::SharedResourcePointer<Prefs>()->file->getFile().getSiblingFile ("Default.hrt"), before = now.withFileExtension ("htpatch");       // up to version 11
    return toWrite || now.existsAsFile() || ! before.existsAsFile() ? now : before;
}
juce::Result Processor::saveDefaultPatch()
{
    const auto f = defaultPatchFile (true); if (auto r = f.getParentDirectory().createDirectory(); r.failed()) return r;
    auto xml = saveTree (Kind::Patch).createXml(); return xml != nullptr && xml->writeTo (f) ? juce::Result::ok() : juce::Result::fail ("Could not write to " + f.getParentDirectory().getFullPathName());
}
void Processor::markClean()
{
    clean.clear();
    for (auto* p : getParameters()) if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (p); inScope (Kind::Patch, q->paramID)) clean.push_back (q->getValue());
    for (int i : getFxOrder()) clean.push_back ((float) i);
    cleanShapes = shapes; cleanSamples = samples; cleanFiles = files;
}
bool Processor::modified() const
{
    size_t i = 0; auto differs = [&] (float v) { return i >= clean.size() || std::abs (clean[i++] - v) > 1.0e-5f; };
    for (auto* p : getParameters()) if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (p); inScope (Kind::Patch, q->paramID) && differs (q->getValue())) return true;
    for (int k : getFxOrder()) if (differs ((float) k)) return true;
    for (int l = 0; l < 3; ++l) if ((int) value ("l" + juce::String (l + 1) + "_shape") == kDrawnShape && ! (shapes[(size_t) l] == cleanShapes[(size_t) l])) return true;
    for (size_t u = 0; u < files.size(); ++u) { const auto &a = files[u], &b = cleanFiles[u]; if (a.impulse != b.impulse) return true; for (int k = 0; k < 2; ++k) if (a.shape[k] != b.shape[k] && ! (*a.shape[k] == *b.shape[k])) return true; }
    return samples != cleanSamples;
}

// ------------------------------------------------------ LFO shapes, samples
void Processor::setShape (int lfo, LfoShape s)
{
    const auto i = (size_t) juce::jlimit (0, 2, lfo); s.tidy(); if (shapeTables[i] != nullptr && s == shapes[i]) return;
    shapes[i] = std::move (s); auto t = shapes[i].table(); shapeTables[i] = t; shapePool.push_back (t);
    const juce::SpinLock::ScopedLockType lock (tableLock); shapesPending[i] = t;
}
void Processor::setSampleSet (SampleSet::Ptr s)
{
    if (s == samples) return;
    samples = s; if (s != nullptr) samplePool.push_back (s);
    { const juce::SpinLock::ScopedLockType lock (tableLock); std::swap (samplesPending, s); }        // what it replaces is let go outside the lock
}
double Processor::getTailLengthSeconds() const
{
    double longest = 6; if (const auto s = samplesPending; s != nullptr && value ("smp_on") > 0.5f) for (const auto& z : s->zones) if (z.sample != nullptr) longest = juce::jmax (longest, z.sample->frames / z.sample->rate + 1);
    for (int u = 0; u < kNumFx; ++u) if (fxIn (u) == fxReverb) longest = juce::jmax (longest, (int) fxValue (u, rev::type) == rvConvolution && files[(size_t) u].impulse != nullptr ? 1 + ImpulseAsset::kLongest : 1 + 1.2 * (double) fxValue (u, rev::decay));
    return juce::jmin (120.0, longest);
}

// -------------------------------------------------------------- Wavetables
Wavetable::Ptr Processor::tableFor (int osc) const
{
    const int i = (int) value ("o" + juce::String (osc + 1) + "_table");
    if (i == choices::kUserTable) return user[osc] != nullptr ? user[osc] : factory->tables[0];
    return factory->tables[(size_t) i];
}

juce::String Processor::tableName (int osc) const
{
    const int i = (int) value ("o" + juce::String (osc + 1) + "_table");
    return i == choices::kUserTable ? (userName[osc].isNotEmpty() ? userName[osc] : "User (empty)") : choices::tables()[i];
}

void Processor::setUserTable (int osc, Wavetable::Ptr t, const juce::String& name)
{
    user[osc] = std::move (t);
    userName[osc] = name;
    refreshTables();
}

void Processor::refreshTables()
{
    for (int i = 0; i < 2; ++i)
    {
        auto t = tableFor (i);
        if (t == pending[i]) continue;
        tablePool.push_back (t);
        const juce::SpinLock::ScopedLockType lock (tableLock);
        pending[i] = t;
        if (playing[i] == nullptr) playing[i] = t;
    }
}

void Processor::timerCallback()
{
    refreshTables();
    refreshUnits();
    fx.clean();
    tablePool.erase (std::remove_if (tablePool.begin(), tablePool.end(), [] (auto& t) { return t.use_count() == 1; }), tablePool.end());
    shapePool.erase (std::remove_if (shapePool.begin(), shapePool.end(), [] (auto& t) { return t.use_count() == 1; }), shapePool.end());
    assetPool.erase (std::remove_if (assetPool.begin(), assetPool.end(), [] (auto& t) { return t.use_count() == 1; }), assetPool.end());
    samplePool.erase (std::remove_if (samplePool.begin(), samplePool.end(), [] (auto& t) { return t.use_count() == 1; }), samplePool.end());
}

// ------------------------------------------------------------------- State
juce::ValueTree Processor::saveTree (Kind kind, const juce::String& unit) const
{
    auto usesFiles = [this] (int u) { const int id = fxIn (u); return (id == fxFilter && (int) fxValue (u, flt::type) == ffShape) || (id == fxReverb && (int) fxValue (u, rev::type) == rvConvolution) || (id == fxParam && files[(size_t) u].eq->count() > 0); };
    juce::ValueTree tree ("HypertranceSynth");
    if (kind == Kind::FxUnit && unit.containsChar ('@'))         // written under the effect's own names, so it loads into any unit
    {
        tree.setProperty ("version", kStateVersion, nullptr);
        const int u = unit.fromFirstOccurrenceOf ("@", false, false).getIntValue(); juce::ValueTree params ("Params"); const auto& t = fxType (fxIn (u));
        for (int c = 0; c < (int) t.controls.size(); ++c) params.setProperty (juce::String (t.prefix) + t.controls[(size_t) c].id, fxValue (u, c), nullptr);
        tree.appendChild (params, nullptr); if (usesFiles (u)) tree.appendChild (filesTree (u), nullptr); return tree;
    }
    tree.setProperty ("version", kStateVersion, nullptr);
    auto shapeTree = [this] (int i) { juce::ValueTree t ("LfoShape"); t.setProperty ("lfo", i, nullptr); t.setProperty ("name", shapes[(size_t) i].name, nullptr); t.setProperty ("points", shapes[(size_t) i].toString(), nullptr); return t; };
    if (kind == Kind::FilterShape) { const auto& s = *files[(size_t) juce::jlimit (0, kNumFx - 1, unit.getIntValue())].shape[unit.endsWithChar ('1') ? 1 : 0]; juce::ValueTree t ("FilterShape"); t.setProperty ("name", s.name, nullptr); t.setProperty ("points", s.toString(), nullptr); tree.appendChild (t, nullptr); return tree; }
    if (kind == Kind::Shape) { tree.appendChild (shapeTree (juce::jlimit (0, 2, unit.getIntValue() - 1)), nullptr); return tree; }

    juce::ValueTree params ("Params");
    for (auto* p : getParameters())
        if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (inScope (kind, q->paramID, unit))
                params.setProperty (q->paramID, q->convertFrom0to1 (q->getValue()), nullptr);
    tree.appendChild (params, nullptr);

    const bool all = kind == Kind::Session || kind == Kind::Patch;
    if (kind == Kind::Session || kind == Kind::Seq)
    {
        juce::ValueTree t ("Pattern");
        for (int l = 0; l < kNumLanes; ++l)
        {
            juce::StringArray cells;
            for (int s = 0; s < kMaxSteps; ++s) cells.add (juce::String (pattern.get (l, s), 3));
            t.setProperty (laneInfo (l).id, cells.joinIntoString (" "), nullptr);
        }
        tree.appendChild (t, nullptr);
    }
    if (all || kind == Kind::FxChainKind)
    {
        juce::StringArray o;
        for (int i : getFxOrder()) o.add (juce::String (i));
        tree.setProperty ("fxOrder", o.joinIntoString (" "), nullptr);
        for (int u = 0; u < kNumFx; ++u) if (usesFiles (u) || (kind == Kind::Session && (files[(size_t) u].impulse != nullptr || files[(size_t) u].eq->count() > 0 || files[(size_t) u].shape[0]->name != "Flat" || files[(size_t) u].shape[1]->name != "Flat"))) tree.appendChild (filesTree (u), nullptr);
    }
    if (kind == Kind::FxUnit) if (const int u = fxTypeForPrefix (unit); u >= 0 && usesFiles (u)) tree.appendChild (filesTree (u), nullptr);
    if (all || kind == Kind::Osc)
        for (int i = 0; i < 2; ++i)
            if (user[i] != nullptr && (kind == Kind::Session || (int) value ("o" + juce::String (i + 1) + "_table") == choices::kUserTable))
            {
                juce::MemoryOutputStream raw;
                {
                    juce::GZIPCompressorOutputStream zip (raw, 6);
                    for (float v : user[i]->samples()) zip.writeShort ((short) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, v) * 32767.0f));
                }
                juce::ValueTree t ("Table");
                t.setProperty ("osc", i, nullptr);
                t.setProperty ("name", userName[i], nullptr);
                t.setProperty ("data", juce::Base64::toBase64 (raw.getData(), raw.getDataSize()), nullptr);
                tree.appendChild (t, nullptr);
            }
    if (all) { juce::StringArray lines; for (int i = 0; i < 3; ++i) for (bool levels : { false, true }) lines.add (juce::String (lfoGrid (i, levels))); tree.setProperty ("lfoGrids", lines.joinIntoString (" "), nullptr); }
    if (all) for (int i = 0; i < 3; ++i) if ((int) value ("l" + juce::String (i + 1) + "_shape") == kDrawnShape || (kind == Kind::Session && ! (shapes[(size_t) i] == LfoShape()))) tree.appendChild (shapeTree (i), nullptr);
    if ((all || kind == Kind::Sampler) && samples != nullptr && (kind != Kind::Patch || value ("smp_on") > 0.5f))
    {
        const int rule = prefs->embed.load(); int linked = 0;                    // 0: up to 24 MB, 1: always, 2: never while the files are there
        tree.appendChild (samples::toTree (*samples, rule == 1 ? std::numeric_limits<juce::int64>::max() : rule == 2 ? 0 : 24LL * 1024 * 1024, &linked), nullptr);
        if (kind == Kind::Session) linkedInProject.store (linked);
    }
    if (kind == Kind::Session)
    {
        tree.setProperty ("preset", presetName, nullptr);
        tree.setProperty ("sequence", sequence.name, nullptr); tree.setProperty ("sequenceFrom", (int) sequence.from, nullptr); tree.setProperty ("sequenceEdited", sequenceModified(), nullptr); tree.setProperty ("sequenceOwned", sequence.owned, nullptr);
        juce::ValueTree t ("MidiMap");
        for (int cc = 0; cc < 128; ++cc)
            if (const int index = ccMap[(size_t) cc].load(); index >= 0)
                if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (getParameters()[index]))
                    t.setProperty ("cc" + juce::String (cc), q->paramID, nullptr);
        tree.appendChild (t, nullptr);
        if (! tuning.cents.empty() || std::abs (tuning.a4 - 440) > 1.0e-6)
        {
            juce::ValueTree u ("Tuning"); juce::StringArray c; for (double v : tuning.cents) c.add (juce::String (v, 6));
            u.setProperty ("a4", tuning.a4, nullptr); u.setProperty ("name", tuning.name, nullptr); u.setProperty ("cents", c.joinIntoString (" "), nullptr); tree.appendChild (u, nullptr);
        }
        const juce::ScopedLock held (unitLock);
        juce::ValueTree memory ("FxMemory");                     // settings of effects that are not loaded at the moment
        for (const auto& [key, v] : fxMemory) { juce::StringArray c; for (float x : v) c.add (juce::String (x, 5)); memory.setProperty ("u" + juce::String (key.first) + "_" + juce::String (key.second), c.joinIntoString (" "), nullptr); }
        if (memory.getNumProperties() > 0) tree.appendChild (memory, nullptr);
    }
    return tree;
}

// Anything in scope but missing from the tree returns to its default.
void Processor::loadTree (const juce::ValueTree& tree, Kind kind, const juce::String& unit)
{
    const auto params = tree.getChildWithName ("Params");
    if (kind == Kind::FxUnit && unit.containsChar ('@'))
    {
        const int u = unit.fromFirstOccurrenceOf ("@", false, false).getIntValue(); const auto& t = fxType (fxIn (u));
        for (int c = 0; c < (int) t.controls.size(); ++c) { const auto* v = params.getPropertyPointer (juce::String (t.prefix) + t.controls[(size_t) c].id); setFxValue (u, c, v != nullptr ? (float) *v : t.controls[(size_t) c].def); }
        loadFiles (u, tree.getChildWithName ("UnitFiles")); refreshFiles(); return;
    }
    if (kind == Kind::FilterShape)
    {
        const auto t = tree.getChildWithName ("FilterShape"); FilterShape s (t["name"].toString()); if (t.isValid() && FilterShape::fromString (t["points"].toString(), s)) setFilterShape (juce::jlimit (0, kNumFx - 1, unit.getIntValue()), unit.endsWithChar ('1') ? 1 : 0, std::move (s)); return;
    }
    if (kind == Kind::Shape)
    {
        const int i = juce::jlimit (0, 2, unit.getIntValue() - 1); const auto t = tree.getChildWithName ("LfoShape"); if (! t.isValid()) return;
        setShape (i, LfoShape::fromString (t["points"].toString(), t["name"].toString())); setValue ("l" + juce::String (i + 1) + "_shape", (float) kDrawnShape); return;
    }
    const bool all = kind == Kind::Session || kind == Kind::Patch;
    if (all) soundChanged = true;
    if (all)
    {
        std::array<LfoShape, 3> next; for (const auto& t : tree) if (t.hasType ("LfoShape")) next[(size_t) juce::jlimit (0, 2, (int) t["lfo"])] = LfoShape::fromString (t["points"].toString(), t["name"].toString());
        for (int i = 0; i < 3; ++i) setShape (i, next[(size_t) i]);
        const auto lines = juce::StringArray::fromTokens (tree["lfoGrids"].toString(), " ", {}); for (int i = 0; i < 3; ++i) for (bool levels : { false, true }) { const int k = 2 * i + (levels ? 1 : 0); setLfoGrid (i, levels, k < lines.size() ? lines[k].getIntValue() : 8); }
    }
    if (all || kind == Kind::Sampler) { const auto t = tree.getChildWithName ("Samples"); if (t.isValid() || kind != Kind::Sampler || tree.getNumChildren() == 0) setSampleSet (t.isValid() ? samples::fromTree (t) : nullptr); }

    if (all || kind == Kind::Osc)
        for (const auto& t : tree)
            if (t.hasType ("Table"))
            {
                juce::MemoryOutputStream packed;
                if (! juce::Base64::convertFromBase64 (packed, t["data"].toString())) continue;
                juce::MemoryInputStream in (packed.getData(), packed.getDataSize(), false);
                juce::GZIPDecompressorInputStream unzip (in);
                std::vector<float> wave;
                constexpr size_t limit = (size_t) Wavetable::kMaxFrames * Wavetable::N;
                char pair[2];
                while (wave.size() < limit && unzip.read (pair, 2) == 2)
                    wave.push_back ((float) (short) juce::ByteOrder::littleEndianShort (pair) / 32767.0f);
                if (wave.size() >= (size_t) Wavetable::N)
                {
                    const int osc = juce::jlimit (0, 1, (int) t["osc"]);
                    user[osc] = Wavetable::create (std::move (wave));
                    userName[osc] = t["name"].toString();
                }
            }

    // Files from earlier versions know nothing of the controls that effects have gained since. In a unit with a foreign effect
    // the place of such a control held a filler, so there it starts from the effect's own default.
    if (all || kind == Kind::FxChainKind) { for (int u = 0; u < kNumFx; ++u) loadFiles (u, {}); for (const auto& t : tree) if (t.hasType ("UnitFiles")) loadFiles (juce::jlimit (0, kNumFx - 1, (int) t["unit"]), t); }
    if (kind == Kind::FxUnit) if (const int u = fxTypeForPrefix (unit); u >= 0) loadFiles (u, tree.getChildWithName ("UnitFiles"));
    const int layout = tree.hasProperty ("version") ? (int) tree["version"] : kStateVersion; auto isNew = [layout] (const FxControl& q) { return (layout < 2 && q.version >= 6) || (layout < 3 && q.version >= 7); };
    auto gained = [&] (const juce::String& id) -> std::optional<float>
    {
        if (layout >= kStateVersion || id.length() < 7 || ! id.startsWith ("fx_") || id[4] != '_' || id[5] != 'c') return {};
        const int u = kDefaultFxOrder[(size_t) juce::jlimit (0, kNumFx - 1, (int) id[3] - 'a')], c = id.substring (6).getIntValue() - 1, held = (int) params.getProperty (id.substring (0, 5) + "type", u + 1) - 1;
        if (held < 0 || held == u) return {};
        if (held == fxFilter && c == flt::type && layout < 3) return fxType (fxFilter).controls[flt::type].to01 (std::round ((float) params.getProperty (id, 0.0f)));       // a choice of two then
        const auto& list = fxType (held).controls; return c < (int) list.size() && isNew (list[(size_t) c]) ? std::optional<float> (list[(size_t) c].to01 (list[(size_t) c].def)) : std::nullopt;
    };
    for (auto* p : getParameters())
        if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (inScope (kind, q->paramID, unit) && ! (kind == Kind::Patch && prefs->bendLock.load() != 0 && (q->paramID == "bend" || q->paramID == "bend_down")))
            {
                const auto* v = params.getPropertyPointer (q->paramID);
                const auto fresh = gained (q->paramID);
                const float target = fresh ? *fresh : v != nullptr ? q->convertTo0to1 ((float) *v) : q->paramID == "seq_retrig" ? 0.0f : q->getDefaultValue();      // projects from before version 10 go on as they were made
                if (! juce::approximatelyEqual (target, q->getValue())) q->setValueNotifyingHost (target);
            }

    if (kind == Kind::Session || kind == Kind::Seq)
    {
        ++patternLoads;
        const auto t = tree.getChildWithName ("Pattern");
        for (int l = 0; l < kNumLanes; ++l)
        {
            const auto cells = juce::StringArray::fromTokens (t[laneInfo (l).id].toString(), " ", {});
            for (int s = 0; s < kMaxSteps; ++s) pattern.set (l, s, s < cells.size() ? cells[s].getFloatValue() : laneInfo (l).def);
        }
    }
    if (all || kind == Kind::FxChainKind)
    {
        const auto cells = juce::StringArray::fromTokens (tree["fxOrder"].toString(), " ", {});
        auto o = kDefaultFxOrder;
        if (cells.size() == kNumFx) for (int i = 0; i < kNumFx; ++i) o[(size_t) i] = cells[i].getIntValue();
        auto check = o;
        std::sort (check.begin(), check.end());
        bool ok = true;
        for (int i = 0; i < kNumFx; ++i) ok = ok && check[(size_t) i] == i;
        setFxOrder (ok ? o : kDefaultFxOrder);
    }
    if (kind == Kind::Session)
    {
        presetName = tree.getProperty ("preset", "Init").toString();
        const bool known = tree.hasProperty ("sequenceFrom"); markSequenceClean (tree["sequence"].toString(), known ? (SequenceFrom) juce::jlimit (0, 2, (int) tree["sequenceFrom"]) : SequenceFrom::nowhere);
        sequence.owned = tree["sequenceOwned"]; if (known ? (bool) tree["sequenceEdited"] : ! sequenceEmpty()) sequence.cleanSettings.clear();        // counts as edited
        for (auto& c : ccMap) c = -1;
        const auto t = tree.getChildWithName ("MidiMap");
        for (int i = 0; i < t.getNumProperties(); ++i)
        {
            const auto name = t.getPropertyName (i);
            const int cc = name.toString().substring (2).getIntValue();
            if (cc >= 0 && cc < 128) ccMap[(size_t) cc] = paramIndex (t[name].toString());
        }
        Tuning own; if (const auto u = tree.getChildWithName ("Tuning"); u.isValid())
        { own.a4 = u["a4"]; own.name = u["name"].toString(); for (const auto& c : juce::StringArray::fromTokens (u["cents"].toString(), " ", {})) own.cents.push_back (c.getDoubleValue()); }
        setTuning (own);                                         // a project without one was made in equal temperament at 440
        const juce::ScopedLock held (unitLock);
        fxMemory.clear(); const auto memory = tree.getChildWithName ("FxMemory");
        for (int i = 0; i < memory.getNumProperties(); ++i)
        {
            const auto name = memory.getPropertyName (i).toString(); const auto cells = juce::StringArray::fromTokens (memory[memory.getPropertyName (i)].toString(), " ", {}); std::array<float, kFxControls> v {};
            const auto& list = fxType (name.fromLastOccurrenceOf ("_", false, false).getIntValue()).controls;
            for (int c = 0; c < kFxControls; ++c) { const auto* q = c < (int) list.size() ? &list[(size_t) c] : nullptr; v[(size_t) c] = q != nullptr && (c >= cells.size() || isNew (*q)) ? q->to01 (q->def) : c < cells.size() ? juce::jlimit (0.0f, 1.0f, cells[c].getFloatValue()) : 0.5f; }
            fxMemory[{ name.substring (1).getIntValue(), name.fromLastOccurrenceOf ("_", false, false).getIntValue() }] = v;
        }
    }
    refreshTables();
    refreshUnits();
    if (all) markClean();
    if (all) soundChanged = true;                                // again, in case the audio thread ran while the values were changing
}

void Processor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = saveTree (Kind::Session).createXml()) copyXmlToBinary (*xml, dest);
}

void Processor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (auto tree = juce::ValueTree::fromXml (*xml); tree.hasType ("HypertranceSynth"))
            { loadTree (tree, Kind::Session); ++projects; }
}

void Processor::initialise (Kind kind, const juce::String& unit)
{
    beginEdit (kind == Kind::Seq ? Snapshot::sequencer : kind == Kind::Patch && sequence.owned ? Snapshot::everything : Snapshot::sound);
    juce::ValueTree blank ("HypertranceSynth");
    if (kind == Kind::Seq)                                       // an empty grid is silent, so start with straight steps
    {
        juce::ValueTree t ("Pattern");
        t.setProperty ("on", juce::String::repeatedString ("1 ", kMaxSteps), nullptr);
        blank.appendChild (t, nullptr);
        juce::ValueTree params ("Params");
        params.setProperty ("seq_mode", value ("seq_mode"), nullptr);
        blank.appendChild (params, nullptr);
    }
    if (const auto start = defaultPatchFile(); kind == Kind::Patch && start.existsAsFile())
        if (auto xml = juce::parseXML (start)) blank = juce::ValueTree::fromXml (*xml);
    loadTree (blank, kind, unit);
    if (kind == Kind::Patch) { presetName = "Init"; if (sequence.owned) clearSequence(); sequence.owned = false; }
    if (kind == Kind::Seq) { markSequenceClean ({}, SequenceFrom::nowhere); }
}

// Random values are drawn from musically useful ranges rather than the full span.
void Processor::randomise (Kind kind)
{
    beginEdit (kind == Kind::Seq ? Snapshot::sequencer : Snapshot::sound);
    if (kind == Kind::Patch) soundChanged = true;
    auto& r = juce::Random::getSystemRandom();
    auto between = [&r] (float a, float b) { return a + (b - a) * r.nextFloat(); };
    auto chance = [&r] (float c) { return r.nextFloat() < c; };
    auto set = [this] (const juce::String& id, float v) { setValue (id, v); };

    if (kind == Kind::Patch || kind == Kind::Osc)
    {
        for (int i = 1; i <= 2; ++i)
        {
            const auto k = "o" + juce::String (i) + "_";
            const bool stack = chance (0.65f);
            set (k + "on", i == 1 || chance (0.7f));
            set (k + "table", chance (0.4f) ? 0.0f : (float) r.nextInt (choices::kUserTable));
            set (k + "pos", r.nextFloat());
            set (k + "level", between (0.55f, 0.9f));
            set (k + "pan", 0);
            set (k + "oct", i == 1 ? 0.0f : (float) (r.nextInt (3) - 1));
            set (k + "semi", i == 2 && chance (0.2f) ? 7.0f : 0.0f);
            set (k + "fine", i == 2 ? between (-9, 9) : 0.0f);
            set (k + "uni", stack ? (float) (3 + r.nextInt (7)) : 1.0f);
            set (k + "detune", between (0.12f, 0.45f));
            set (k + "spread", between (0.4f, 1));
            set (k + "blend", between (0.4f, 1));
        }
        set ("sync", chance (0.15f));
        set ("fm", chance (0.25f) ? between (0.05f, 0.45f) : 0.0f);
        set ("ring", chance (0.1f) ? between (0.2f, 0.7f) : 0.0f);
        set ("sub_level", chance (0.4f) ? between (0.2f, 0.7f) : 0.0f);
        set ("noise_level", chance (0.25f) ? between (0.03f, 0.2f) : 0.0f);
    }
    if (kind == Kind::Patch)
    {
        static const int types[] = { 0, 1, 1, 1, 6, 6, 4 };
        const bool pluck = chance (0.5f);
        set ("f1_on", 1);
        set ("f1_type", (float) types[r.nextInt (7)]);
        set ("f1_cutoff", 200.0f * std::pow (40.0f, r.nextFloat()));
        set ("f1_res", between (0, 0.6f));
        set ("f1_drive", chance (0.5f) ? between (0, 0.6f) : 0.0f);
        set ("f1_env", between (0.1f, 0.7f));
        set ("f2_on", 0);
        set ("e1_a", chance (0.75f) ? 0.002f : between (0.05f, 0.8f));
        set ("e1_d", between (0.15f, 1.0f));
        set ("e1_s", pluck ? between (0, 0.3f) : between (0.6f, 1));
        set ("e1_r", between (0.08f, 0.9f));
        set ("e2_a", 0.002f);
        set ("e2_d", between (0.08f, 0.9f));
        set ("e2_s", between (0, 0.5f));
        set ("e2_r", between (0.1f, 0.8f));
        for (int i = 1; i <= kNumMatrix; ++i) { const auto k = "mx" + juce::String (i) + "_"; for (auto* s : { "src", "via", "dst", "amt", "pol" }) set (k + s, 0); }
        static const int dests[] = { dPos1, dPos2, dCut1, dPitch, dDetune, dFm, dPan };
        for (int i = 1; i <= 3; ++i)
        {
            const auto k = "mx" + juce::String (i) + "_";
            const int d = dests[r.nextInt (7)];
            set (k + "src", (float) (1 + r.nextInt (3)));
            set (k + "dst", (float) d);
            set (k + "amt", d == dPitch ? 0.06f : between (-0.4f, 0.4f));
            set ("l" + juce::String (i) + "_rate", 0.1f * std::pow (70.0f, r.nextFloat()));
            set ("l" + juce::String (i) + "_shape", (float) r.nextInt (kDrawnShape)); set ("l" + juce::String (i) + "_phase", 0); set ("l" + juce::String (i) + "_mode", 0);
        }
        set ("volume", -9); set ("smp_on", 0);
        for (int u = 0; u < kNumFx; ++u) set ("fx_" + unitName (u).toLowerCase() + "_type", (float) (u + 1));       // each unit back to its own effect
        for (auto* s : { "dist", "cho", "pha", "fla" }) set ("fx_" + juce::String (s) + "_on", chance (0.3f));
        set ("fx_dist_type", (float) r.nextInt (kNumDist)); set ("fx_dist_drive", between (0.1f, 0.5f));
        for (int i = 0; i < 3; ++i) set ("fx_dist_x" + juce::String (i + 1), distInfo ((int) value ("fx_dist_type")).def[i]);
        set ("fx_dist_thr", 0); set ("fx_dist_bias", 0); set ("fx_dist_out", 0);
        set ("core_on", chance (0.4f));
        for (auto* s : { "core_x", "core_y", "core_feedback", "core_spread" }) set (s, r.nextFloat());
        set ("core_amount", between (0.4f, 1)); set ("core_mix", between (0.5f, 1)); set ("core_drive", between (0, 0.6f)); set ("core_body", between (0.3f, 1)); set ("core_tone", between (-0.3f, 0.3f)); set ("core_tune", 0); set ("core_out", 0);
        set ("core_motion", chance (0.5f) ? between (0.1f, 0.6f) : 0.0f); set ("core_rate", between (0.05f, 1.5f)); set ("core_orbit", (float) r.nextInt (4));
        set ("fx_dly_on", chance (0.6f));
        set ("fx_rev_on", chance (0.8f));
        set ("fx_rev_mix", between (0.1f, 0.35f));
        presetName = "Random"; sequence.owned = false;
    }
    if (kind == Kind::Seq)
    {
        static const int steps[] = { 0, 0, 0, 0, 3, 5, 7, 7, 10, 12, -5, -12, 2 };
        ++patternLoads; if (value ("seq_mode") < 0.5f) set ("seq_mode", 1);
        const float density = between (0.55f, 0.95f);
        for (int s = 0; s < kMaxSteps; ++s)
        {
            if (s >= 16) { for (int l = 0; l < kNumLanes; ++l) pattern.set (l, s, pattern.get (l, s - 16)); continue; }     // repeat the bar
            pattern.set (laneOn, s, s % 4 == 0 || chance (density));
            pattern.set (laneNote, s, (float) steps[r.nextInt (13)]);
            pattern.set (laneVel, s, s % 4 == 0 ? 1.0f : between (0.5f, 0.9f));
            pattern.set (laneGate, s, between (0.3f, 0.9f));
            pattern.set (laneProb, s, chance (0.15f) ? 0.6f : 1.0f);
            pattern.set (laneRatchet, s, chance (0.08f) ? (float) (2 + r.nextInt (3)) : 1.0f);
            pattern.set (laneMod, s, between (-1, 1));
        }
    }
    if (kind == Kind::FxChainKind)
    {
        for (int u = 0; u < kNumFx; ++u) if (fxIn (u) != fxEmpty) { set (fxOnId (u), chance (0.4f)); randomiseEffect (u); }
    }
    if (kind == Kind::Core)
    {
        set ("core_on", 1);
        for (auto* c : { "core_x", "core_y", "core_feedback", "core_spread" }) set (c, r.nextFloat());
        set ("core_amount", between (0.5f, 1)); set ("core_drive", between (0, 0.8f)); set ("core_body", between (0.2f, 1)); set ("core_tone", between (-0.4f, 0.4f));
        set ("core_motion", chance (0.6f) ? between (0.1f, 0.9f) : 0.0f); set ("core_rate", 0.05f * std::pow (40.0f, r.nextFloat())); set ("core_orbit", (float) r.nextInt (4));
    }
    refreshTables();
    refreshUnits();
    if (kind == Kind::Patch) markClean();
}

void Processor::randomiseEffect (int u)
{
    auto& r = juce::Random::getSystemRandom();
    auto between = [&r] (float a, float b) { return a + (b - a) * r.nextFloat(); };
    const auto& t = fxType (fxIn (u)); auto set = [&] (const char* id, float v) { setFxValue (u, t.find (id), v); };
    switch (fxIn (u))
    {
        case fxDist:   { const int type = r.nextInt (kNumDist); set ("type", (float) type); set ("drive", between (0.05f, 0.7f)); set ("tone", between (0.5f, 1)); for (int i = 0; i < 3; ++i) setFxValue (u, Distortion::x1 + i, juce::jlimit (0.0f, 1.0f, distInfo (type).def[i] + between (-0.25f, 0.25f))); break; }
        case fxFilter: set ("freq", between (1500, 12000)); set ("type", 0); break;
        case fxDelay:  set ("fb", between (0.2f, 0.65f)); set ("mix", between (0.1f, 0.4f)); set ("div", (float) (5 + r.nextInt (4))); break;
        case fxReverb: set ("decay", between (0.8f, 7)); set ("size", r.nextFloat()); set ("mix", between (0.1f, 0.4f)); break;
        case fxPhaser: set ("rate", between (0.05f, 1.5f)); break;
        case fxFlanger: set ("rate", between (0.05f, 0.8f)); break;
        case fxChorus: set ("rate", between (0.2f, 2)); break;
        case fxParam:                                         // a low cut and a few broad moves, as a starting point
        {
            EqSetup e; const int n = 4 + r.nextInt (3); for (int b = 0; b < n; ++b)
            {
                auto& q = e.band[(size_t) b]; q.used = true; q.type = b == 0 ? (int) eqHighPass : b == n - 1 ? (int) eqHighShelf : (int) eqBell; q.slope = b == 0 ? 24 : 12;
                setFxValue (u, peq::control (b, peq::freq), b == 0 ? between (25, 60) : 120 * std::pow (90.0f, ((float) b - 1 + r.nextFloat()) / (float) (n - 1))); setFxValue (u, peq::control (b, peq::gain), b == 0 ? 0.0f : between (-7, 7)); setFxValue (u, peq::control (b, peq::q), b == 0 || b == n - 1 ? 0.70710678f : between (0.6f, 2.5f)); setFxValue (u, peq::control (b, peq::dyn), 0);
            }
            set ("scale", 1); set ("out", 0); set ("mix", 1); setEq (u, e); break;
        }
        default: break;
    }
}

// -------------------------------------------------------------------- Undo
Snapshot Processor::capture (Snapshot::Scope what) const
{
    Snapshot s;
    s.scope = what;
    s.pattern = pattern.values();
    if (what == Snapshot::notes) return s;
    for (auto* p : getParameters()) s.params.push_back (p->getValue());
    s.sequence = sequence;
    if (what == Snapshot::sequencer) return s;
    s.order = getFxOrder();
    for (int i = 0; i < 2; ++i) { s.user[i] = user[i]; s.userName[i] = userName[i]; }
    s.presetName = presetName;
    for (size_t i = 0; i < 3; ++i) { s.shapes[i] = shapes[i]; for (int k = 0; k < 2; ++k) s.grids[i][k] = lfoGrids[i][(size_t) k]; }
    s.samples = samples; s.files = files;
    return s;
}

void Processor::restore (const Snapshot& s)
{
    if (s.scope == Snapshot::notes) { pattern.assign (s.pattern); return; }              // the clock, the settings and what is sounding never notice
    restoring = true;
    const bool ofSound = s.scope != Snapshot::sequencer, ofSequencer = s.scope != Snapshot::sound;
    if (ofSound && s.presetName != presetName) soundChanged = true;
    auto keep = [&] (juce::AudioProcessorParameter* p)
    {
        auto* q = dynamic_cast<juce::AudioProcessorParameterWithID*> (p);
        return q != nullptr && ! (q->paramID.startsWith ("seq_") ? ofSequencer : ofSound);
    };
    for (int i = 0; i < getParameters().size(); ++i)
        if (auto* p = getParameters()[i]; ! keep (p) && ! juce::approximatelyEqual (p->getValue(), s.params[(size_t) i]))
            p->setValueNotifyingHost (s.params[(size_t) i]);
    if (ofSequencer) { pattern.assign (s.pattern); sequence = s.sequence; } else sequence.owned = s.sequence.owned;
    if (ofSound)
    {
        setFxOrder (s.order);
        for (int i = 0; i < 2; ++i) { user[i] = s.user[i]; userName[i] = s.userName[i]; }
        if (presetName != s.presetName) for (int i = 0; i < 3; ++i) for (int k = 0; k < 2; ++k) setLfoGrid (i, k == 1, s.grids[i][k]);       // a sound came with its own. Any other step leaves the grids as they were chosen since
        presetName = s.presetName;
        for (int i = 0; i < 3; ++i) setShape (i, s.shapes[i]);
        setSampleSet (s.samples); files = s.files;
        refreshTables();
        refreshUnits();
    }
    restoring = false;
}

void Processor::beginEdit (Snapshot::Scope what)
{
    if (restoring) return;
    if (const int now = projects.load(); historyOf != now) { undoStack.clear(); historyOf = now; }        // notes of another project must not come back into this one
    undoStack.push_back (capture (what));
    if (undoStack.size() > 300) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void Processor::editPattern (int lane, int step, float value, bool& begun)
{
    const float now = pattern.get (lane, step), next = Pattern::fit (lane, value);
    if (juce::approximatelyEqual (now, next)) return;
    if (! std::exchange (begun, true)) beginEdit (Snapshot::notes);
    pattern.set (lane, step, next);
}

bool Processor::undo()
{
    if (! canUndo()) return false;
    redoStack.push_back (capture (undoStack.back().scope));
    restore (undoStack.back());
    undoStack.pop_back();
    return true;
}

bool Processor::redo()
{
    if (! canRedo()) return false;
    undoStack.push_back (capture (redoStack.back().scope));
    restore (redoStack.back());
    redoStack.pop_back();
    return true;
}

// Knob and menu edits arrive here as gestures; host automation does not, so it never fills the undo history.
void Processor::audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int parameter)
{
    if (! juce::MessageManager::existsAndIsCurrentThread()) return;
    auto* q = dynamic_cast<const juce::AudioProcessorParameterWithID*> (getParameters()[parameter]);
    beginEdit (q != nullptr && q->paramID.startsWith ("seq_") ? Snapshot::sequencer : Snapshot::sound);
    if (const int i = routeEndedBy (parameter); i >= 0) routeWasActive = routeParams[i][0]->load() > 0 && routeParams[i][2]->load() > 0;
}

// Picking a source and a target by hand completes a route. At an amount of 0 it would do nothing, so it starts at
// 25%, as a new cable does. Part of the same undo step. Presets, automation and MIDI learn never come this way.
void Processor::audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int parameter)
{
    if (! juce::MessageManager::existsAndIsCurrentThread()) return;
    const int i = routeEndedBy (parameter);
    if (i < 0 || routeWasActive || routeParams[i][0]->load() <= 0 || routeParams[i][2]->load() <= 0) return;
    if (std::abs (routeParams[i][4]->load()) < 1.0e-4f) setValue ("mx" + juce::String (i + 1) + "_amt", 0.25f);
}
int Processor::routeEndedBy (int parameter) const
{
    auto* q = dynamic_cast<const juce::AudioProcessorParameterWithID*> (getParameters()[parameter]);
    if (q == nullptr || ! q->paramID.startsWith ("mx") || ! (q->paramID.endsWith ("_src") || q->paramID.endsWith ("_dst"))) return -1;
    return juce::jlimit (0, kNumMatrix - 1, q->paramID.substring (2).getIntValue() - 1);
}

// -------------------------------------------------------------- MIDI learn
void Processor::handleLearn (const juce::MidiBuffer& midi)
{
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! m.isController()) continue;
        const int cc = m.getControllerNumber();
        if (cc == 64 || cc >= kStepModCC) continue;              // pedal, step modulation and channel-mode messages are reserved
        if (const int target = learning.exchange (-1); target >= 0)
        {
            for (auto& c : ccMap) if (c.load() == target) c = -1;
            ccMap[(size_t) cc] = target;
        }
        if (const int index = ccMap[(size_t) cc].load(); index >= 0)
            getParameters()[index]->setValueNotifyingHost ((float) m.getControllerValue() / 127.0f);
    }
}
void Processor::startLearn (const juce::String& id)      { learning = isLearning (id) ? -1 : paramIndex (id); }
bool Processor::isLearning (const juce::String& id) const { return learning.load() >= 0 && learning.load() == paramIndex (id); }
void Processor::clearLearn (const juce::String& id)      { const int i = paramIndex (id); for (auto& c : ccMap) if (c.load() == i) c = -1; }
int Processor::learnedCC (const juce::String& id) const
{
    const int i = paramIndex (id);
    for (int cc = 0; cc < 128; ++cc) if (ccMap[(size_t) cc].load() == i) return cc;
    return -1;
}

juce::Array<int> Processor::lastHeldNotes() const
{
    juce::Array<int> notes;
    for (int n = 0; n < 128; ++n) if (keyboard.isNoteOnForChannels (0xffff, n)) notes.add (n);
    if (notes.isEmpty()) { if ((int) value ("seq_mode") == Sequencer::Arp) notes = { 57, 60, 64 }; else notes = { 60 }; }
    return notes;
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
} // namespace ht

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ht::Processor(); }
