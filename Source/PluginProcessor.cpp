#include "PluginProcessor.h"
#include "IntroSound.h"
#include "ui/PluginEditor.h"

namespace ht
{
static juce::String formatValue (const ParamDef& d, float v)
{
    const auto& id = d.id;
    auto ends = [&id] (const char* s) { return id.endsWith (s); };
    if (ends ("cutoff") || ends ("_freq") || ends ("_lf") || ends ("_mf") || ends ("_hf"))
        return v >= 1000 ? juce::String (v / 1000, v >= 10000 ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    if (ends ("_rate"))                                       return juce::String (v, 2) + " Hz";
    if (ends ("_fine"))                                       return juce::String (juce::roundToInt (v)) + " ct";
    if (ends ("_mq") || ends ("_ratio"))                      return juce::String (v, 2) + (ends ("_ratio") ? ":1" : "");
    if (id == "volume" || ends ("_lg") || ends ("_mg") || ends ("_hg") || ends ("_thr") || ends ("_gain")) return juce::String (v, 1) + " dB";
    if (ends ("_time") || ends ("_haas") || ends ("_att") || ends ("_rel"))  return juce::String (v, v < 10 ? 1 : 0) + " ms";
    if (id == "glide" || ends ("_a") || ends ("_d") || ends ("_r") || ends ("_hold") || ends ("_delay") || id == "fx_rev_decay")
        return v < 1 ? juce::String (v * 1000, v < 0.01f ? 1 : 0) + " ms" : juce::String (v, 2) + " s";
    if (ends ("_pan"))
        return std::abs (v) < 0.005f ? "C" : juce::String (juce::roundToInt (std::abs (v) * 100)) + (v < 0 ? " L" : " R");
    return juce::String (juce::roundToInt (v * 100)) + "%";
}

juce::AudioProcessorValueTreeState::ParameterLayout Processor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    Patch dummy;
    forEachParam (dummy, [&layout] (const ParamDef& d, float&)
    {
        const juce::ParameterID pid { d.id, d.version };
        switch (d.type)
        {
            case ParamDef::Bool:   layout.add (std::make_unique<juce::AudioParameterBool> (pid, d.name, d.def > 0.5f)); break;
            case ParamDef::Choice: layout.add (std::make_unique<juce::AudioParameterChoice> (pid, d.name, d.items, (int) d.def)); break;
            case ParamDef::Int:    layout.add (std::make_unique<juce::AudioParameterInt> (pid, d.name, (int) d.min, (int) d.max, (int) d.def)); break;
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
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    forEachParam (smoothed, [this] (const ParamDef& d, float& field)
    {
        field = d.def;
        binds.push_back ({ apvts.getRawParameterValue (d.id), &field, d.type == ParamDef::Float });
    });
    for (int i = 0; i < kNumMatrix; ++i)
    {
        int f = 0;
        for (auto* name : { "src", "via", "dst", "pol", "amt" }) routeParams[i][f++] = apvts.getRawParameterValue ("mx" + juce::String (i + 1) + "_" + name);
    }
    for (auto& c : ccMap) c = -1;
    for (auto& s : scope) s = 0;
    for (size_t i = 0; i < order.size(); ++i) order[i] = kDefaultFxOrder[i];
    sequenced.ensureSize (8192);

    juce::PropertiesFile::Options o;
    o.applicationName = "settings";
    o.filenameSuffix = ".xml";
    o.folderName = "HypertranceSynth";
    o.osxLibrarySubFolder = "Application Support";
    props = std::make_unique<juce::PropertiesFile> (o);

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
    fx.prepare (sampleRate);
    sequencer.prepare (sampleRate);
    half2.reset(); half4.reset();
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
    sequencer.reset();
    half2.reset(); half4.reset();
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
    snap = false;
}

void Processor::renderChunk (float* l, float* r, int n, double bpm, double ppq, bool isPlaying)
{
    const int over = 1 << juce::jlimit (0, 2, (int) smoothed.quality);
    if (over != lastOversampling)
    {
        lastOversampling = over;
        engine.setSampleRate (getSampleRate() * over);
        half2.reset(); half4.reset();
    }
    float a[2][kFxChunk * 4] = {}, b[2][kFxChunk * 2];
    engine.render (a[0], a[1], n * over, smoothed, *playing[0], *playing[1], bpm, ppq, isPlaying);
    if (over == 4)
    {
        half4.process (a[0], a[1], b[0], b[1], n * 2);
        half2.process (b[0], b[1], l, r, n);
    }
    else if (over == 2) half2.process (a[0], a[1], l, r, n);
    else { std::copy (a[0], a[0] + n, l); std::copy (a[1], a[1] + n, r); }

    float mods[kNumDests];
    for (int d = 0; d < kNumDests; ++d) mods[d] = engine.liveMod (d);
    fx.process (l, r, n, smoothed, mods, bpm, getFxOrder());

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
        if (lock.isLocked()) for (int i = 0; i < 2; ++i) playing[i] = pending[i];
    }

    double bpm = 140, ppq = freePpq;
    bool transport = false;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            if (auto t = pos->getBpm()) if (*t > 1) bpm = *t;
            if (auto q = pos->getPpqPosition(); q && pos->getIsPlaying()) { ppq = *q; transport = true; }
        }
    bpmForUi.store (bpm, std::memory_order_relaxed);

    if (const int v = wheelBend.exchange (-1); v >= 0) midi.addEvent (juce::MidiMessage::pitchWheel (1, v), 0);
    if (const int v = wheelMod.exchange (-1); v >= 0)  midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, v), 0);
    keyboard.processNextMidiBuffer (midi, 0, total, true);
    handleLearn (midi);
    for (auto& b : binds) if (! b.smooth) *b.target = b.source->load (std::memory_order_relaxed);
    if (soundChanged.exchange (false)) { dipHold = (int) (0.009 * getSampleRate()); engine.fitVoices (smoothed); }
    sequenced.clear();
    sequencer.process (midi, sequenced, total, bpm, ppq, transport, smoothed, pattern);
    midi.clear();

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
    const bool fxParam = id.startsWith ("fx_"), seqParam = id.startsWith ("seq_");
    switch (kind)
    {
        case Kind::Session:     return true;
        case Kind::Patch:       return ! seqParam && id != "quality";     // the sequence is its own thing; quality is a CPU choice
        case Kind::FxChainKind: return fxParam;
        case Kind::Seq:         return seqParam;
        case Kind::FxUnit:      return id.startsWith (unit) && ! id.endsWith ("_on");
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
    tablePool.erase (std::remove_if (tablePool.begin(), tablePool.end(), [] (auto& t) { return t.use_count() == 1; }), tablePool.end());
}

// ------------------------------------------------------------------- State
juce::ValueTree Processor::saveTree (Kind kind, const juce::String& unit) const
{
    juce::ValueTree tree ("HypertranceSynth");
    tree.setProperty ("version", 1, nullptr);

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
    }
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
    if (kind == Kind::Session)
    {
        tree.setProperty ("preset", presetName, nullptr);
        juce::ValueTree t ("MidiMap");
        for (int cc = 0; cc < 128; ++cc)
            if (const int index = ccMap[(size_t) cc].load(); index >= 0)
                if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (getParameters()[index]))
                    t.setProperty ("cc" + juce::String (cc), q->paramID, nullptr);
        tree.appendChild (t, nullptr);
    }
    return tree;
}

// Anything in scope but missing from the tree returns to its default.
void Processor::loadTree (const juce::ValueTree& tree, Kind kind, const juce::String& unit)
{
    const auto params = tree.getChildWithName ("Params");
    const bool all = kind == Kind::Session || kind == Kind::Patch;
    if (all) soundChanged = true;

    if (all || kind == Kind::Osc)
        for (const auto& t : tree)
            if (t.hasType ("Table"))
            {
                juce::MemoryOutputStream packed;
                if (! juce::Base64::convertFromBase64 (packed, t["data"].toString())) continue;
                juce::MemoryInputStream in (packed.getData(), packed.getDataSize(), false);
                juce::GZIPDecompressorInputStream unzip (in);
                std::vector<float> samples;
                constexpr size_t limit = (size_t) Wavetable::kMaxFrames * Wavetable::N;
                char pair[2];
                while (samples.size() < limit && unzip.read (pair, 2) == 2)
                    samples.push_back ((float) (short) juce::ByteOrder::littleEndianShort (pair) / 32767.0f);
                if (samples.size() >= (size_t) Wavetable::N)
                {
                    const int osc = juce::jlimit (0, 1, (int) t["osc"]);
                    user[osc] = Wavetable::create (std::move (samples));
                    userName[osc] = t["name"].toString();
                }
            }

    for (auto* p : getParameters())
        if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (inScope (kind, q->paramID, unit))
            {
                const auto* v = params.getPropertyPointer (q->paramID);
                const float target = v != nullptr ? q->convertTo0to1 ((float) *v) : q->getDefaultValue();
                if (! juce::approximatelyEqual (target, q->getValue())) q->setValueNotifyingHost (target);
            }

    if (kind == Kind::Session || kind == Kind::Seq)
    {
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
        for (auto& c : ccMap) c = -1;
        const auto t = tree.getChildWithName ("MidiMap");
        for (int i = 0; i < t.getNumProperties(); ++i)
        {
            const auto name = t.getPropertyName (i);
            const int cc = name.toString().substring (2).getIntValue();
            if (cc >= 0 && cc < 128) ccMap[(size_t) cc] = paramIndex (t[name].toString());
        }
    }
    refreshTables();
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
            loadTree (tree, Kind::Session);
}

void Processor::initialise (Kind kind, const juce::String& unit)
{
    beginEdit (kind != Kind::Seq);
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
    loadTree (blank, kind, unit);
    if (kind == Kind::Patch) presetName = "Init";
}

// Random values are drawn from musically useful ranges rather than the full span.
void Processor::randomise (Kind kind)
{
    beginEdit (kind != Kind::Seq);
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
            set ("l" + juce::String (i) + "_shape", (float) r.nextInt (7));
        }
        set ("volume", -9);
        for (auto* s : { "dist", "cho", "pha", "fla" }) set ("fx_" + juce::String (s) + "_on", chance (0.3f));
        set ("fx_dly_on", chance (0.6f));
        set ("fx_rev_on", chance (0.8f));
        set ("fx_rev_mix", between (0.1f, 0.35f));
        presetName = "Random";
    }
    if (kind == Kind::Seq)
    {
        static const int steps[] = { 0, 0, 0, 0, 3, 5, 7, 7, 10, 12, -5, -12, 2 };
        if (value ("seq_mode") < 0.5f) set ("seq_mode", 1);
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
        const auto o = getFxOrder();
        for (auto* s : { "dist", "eq", "flt", "cho", "fla", "pha", "dly", "rev", "cmp", "wid" }) set ("fx_" + juce::String (s) + "_on", chance (0.4f));
        set ("fx_dist_drive", between (0.05f, 0.7f));   set ("fx_dist_type", (float) r.nextInt (3));
        set ("fx_flt_freq", between (1500, 12000));     set ("fx_flt_type", 0);
        set ("fx_dly_fb", between (0.2f, 0.65f));       set ("fx_dly_mix", between (0.1f, 0.4f));   set ("fx_dly_div", (float) (5 + r.nextInt (4)));
        set ("fx_rev_decay", between (0.8f, 7));        set ("fx_rev_size", r.nextFloat());         set ("fx_rev_mix", between (0.1f, 0.4f));
        set ("fx_pha_rate", between (0.05f, 1.5f));     set ("fx_fla_rate", between (0.05f, 0.8f)); set ("fx_cho_rate", between (0.2f, 2));
        setFxOrder (o);
    }
    refreshTables();
}

// -------------------------------------------------------------------- Undo
Snapshot Processor::capture (bool soundOnly) const
{
    Snapshot s;
    s.soundOnly = soundOnly;
    for (auto* p : getParameters()) s.params.push_back (p->getValue());
    s.pattern = pattern.values();
    s.order = getFxOrder();
    for (int i = 0; i < 2; ++i) { s.user[i] = user[i]; s.userName[i] = userName[i]; }
    s.presetName = presetName;
    return s;
}

void Processor::restore (const Snapshot& s)
{
    restoring = true;
    if (s.presetName != presetName) soundChanged = true;
    auto keep = [&s] (juce::AudioProcessorParameter* p)
    {
        auto* q = dynamic_cast<juce::AudioProcessorParameterWithID*> (p);
        return s.soundOnly && q != nullptr && inScope (Kind::Seq, q->paramID);
    };
    for (int i = 0; i < getParameters().size(); ++i)
        if (auto* p = getParameters()[i]; ! keep (p) && ! juce::approximatelyEqual (p->getValue(), s.params[(size_t) i]))
            p->setValueNotifyingHost (s.params[(size_t) i]);
    if (! s.soundOnly) pattern.assign (s.pattern);
    setFxOrder (s.order);
    for (int i = 0; i < 2; ++i) { user[i] = s.user[i]; userName[i] = s.userName[i]; }
    presetName = s.presetName;
    refreshTables();
    restoring = false;
}

void Processor::beginEdit (bool soundOnly)
{
    if (restoring) return;
    undoStack.push_back (capture (soundOnly));
    if (undoStack.size() > 100) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

bool Processor::undo()
{
    if (undoStack.empty()) return false;
    redoStack.push_back (capture (undoStack.back().soundOnly));
    restore (undoStack.back());
    undoStack.pop_back();
    return true;
}

bool Processor::redo()
{
    if (redoStack.empty()) return false;
    undoStack.push_back (capture (redoStack.back().soundOnly));
    restore (redoStack.back());
    redoStack.pop_back();
    return true;
}

// Knob and menu edits arrive here as gestures; host automation does not, so it never fills the undo history.
void Processor::audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int parameter)
{
    if (! juce::MessageManager::existsAndIsCurrentThread()) return;
    beginEdit();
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
