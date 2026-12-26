// Checks for what version 8 added: Engine Core, the distortion types, effects in any unit, the settings and old projects.
#pragma once

// Counts memory requests made by one thread while it is being watched. The audio thread must make none.
static thread_local bool watched = false; static std::atomic<int> requests { 0 };
struct Watch { Watch() { requests = 0; watched = true; } ~Watch() { watched = false; } static int count() { return requests.load(); } };
#if ! defined (__SANITIZE_ADDRESS__) && ! defined (__SANITIZE_THREAD__) && ! defined (_MSC_VER)
void* operator new (std::size_t n) { if (watched) ++requests; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n) { return operator new (n); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
#endif

static float db (float a, float b) { return juce::Decibels::gainToDecibels (a / juce::jmax (1.0e-9f, b), -120.0f); }
static double level (const juce::AudioBuffer<float>& b, int from, int n) { return 0.5 * (b.getRMSLevel (0, from, n) + b.getRMSLevel (1, from, n)); }

// Runs a signal through one unit of a rack of its own.
struct Bench
{
    Patch patch {}; float mods[kNumDests] = {}; FxChain chain; FxOrder order = kDefaultFxOrder; double sr;
    explicit Bench (double rate = 48000) : sr (rate) { forEachParam (patch, [] (const ParamDef& d, float& f) { f = d.def; }); for (int u = 0; u < kNumFx; ++u) chain.install (u, u); chain.prepare (rate); }
    void load (int unit, int id) { patch.unit[unit].type = (float) (id + 1); (id == unit ? patch.homeOn[unit] : patch.unit[unit].on) = 1; const auto& t = fxType (id); for (int c = 0; c < (int) t.controls.size(); ++c) set (unit, c, t.controls[(size_t) c].def); chain.install (unit, id); }
    void set (int unit, int c, float real) { const int id = (int) patch.unit[unit].type - 1; if (id == unit) patch.home[unit][c] = real; else patch.unit[unit].c[c] = fxType (id).controls[(size_t) c].to01 (real); }
    void distort (int unit, int type, float drive) { load (unit, fxDist); set (unit, Distortion::type_, (float) type); set (unit, Distortion::drive, drive); for (int i = 0; i < 3; ++i) set (unit, Distortion::x1 + i, distInfo (type).def[i]); }
    void run (juce::AudioBuffer<float>& b, std::function<void (int)> each = nullptr)
    {
        for (int at = 0; at < b.getNumSamples(); at += kFxChunk) { if (each) each (at); chain.process (b.getWritePointer (0, at), b.getWritePointer (1, at), juce::jmin (kFxChunk, b.getNumSamples() - at), patch, mods, 140, order, 0.13f); }
    }
};
static juce::AudioBuffer<float> saws (int n, double sr = 48000, float gain = 0.17f)
{
    juce::AudioBuffer<float> b (2, n); for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { float v = 0; for (float hz : { 55.0f, 110.4f, 164.8f, 221.0f }) { const double ph = hz * i / sr + 0.1 * c; v += (float) (2 * (ph - std::floor (ph)) - 1); } b.setSample (c, i, v * gain); } return b;
}
static juce::AudioBuffer<float> tone (int n, double hz, float gain, double sr = 48000) { juce::AudioBuffer<float> b (2, n); for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) b.setSample (c, i, gain * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sr)); return b; }
static std::vector<float> spectrum (const juce::AudioBuffer<float>& b, int from)       // 24 bands in dB, without the overall level
{
    juce::dsp::FFT fft (13); std::vector<float> d (16384, 0.0f); for (int i = 0; i < 8192; ++i) d[(size_t) i] = b.getSample (0, from + i) * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / 8192));
    fft.performFrequencyOnlyForwardTransform (d.data(), true); std::vector<float> out; float sum = 0;
    for (int k = 0; k < 24; ++k) { const int lo = (int) (5 * std::pow (600.0, k / 24.0)), hi = juce::jmax (lo + 1, (int) (5 * std::pow (600.0, (k + 1) / 24.0))); float e = 1.0e-9f; for (int i = lo; i < hi; ++i) e += d[(size_t) i] * d[(size_t) i]; out.push_back (10 * std::log10 (e)); sum += out.back(); }
    for (auto& v : out) v -= sum / 24; return out;
}
static float apart (const std::vector<float>& a, const std::vector<float>& b) { float e = 0; for (size_t i = 0; i < a.size(); ++i) e += (a[i] - b[i]) * (a[i] - b[i]); return std::sqrt (e / (float) a.size()); }

// 0: the same shape at any level, 1: nothing in common
static double unlike (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from, int n) { double best = 0; for (int lag = -12; lag <= 12; ++lag) { double ab = 0, aa = 0, bb = 0; for (int i = from; i < from + n - 12; ++i) { const double x = a.getSample (0, i), y = b.getSample (0, i + lag); ab += x * y; aa += x * x; bb += y * y; } best = juce::jmax (best, ab / std::sqrt (aa * bb + 1.0e-12)); } return std::sqrt (1 - best * best); }

static void testDistortion()
{
    std::vector<std::vector<float>> prints; std::vector<juce::AudioBuffer<float>> waves; float widest = 0; juce::String worst;
    for (float drive : { 0.0f, 0.15f, 0.4f, 0.75f, 1.0f })
    {
        double soft = 0;
        for (int t = 0; t < kNumDist; ++t)
        {
            Bench b; b.distort (fxDist, t, drive); auto a = saws (24000); b.run (a);
            const double l = level (a, 9600, 14400); if (t == 0) soft = l;
            check (finite (a) && a.getMagnitude (0, 24000) < 4, juce::String (distInfo (t).name) + " stays in bounds at " + juce::String (drive));
            if (t > dtCrush) { const float off = db ((float) l, (float) soft); if (std::abs (off) > std::abs (widest)) { widest = off; worst = juce::String (distInfo (t).name) + " at drive " + juce::String (drive); } }
            if (drive > 0.39f && drive < 0.41f) { prints.push_back (spectrum (a, 12000)); waves.push_back (a); }
        }
    }
    std::cout << "  a new type is at most " << juce::String (widest, 1) << " dB from Soft clip (" << worst << ")" << std::endl; check (std::abs (widest) < 3, "the new distortion types are about as loud as each other");
    float nearest = 1000; juce::String pair; for (size_t i = 0; i < prints.size(); ++i) for (size_t j = 0; j < i; ++j) if (const float d = juce::jmax (apart (prints[i], prints[j]), (float) (10 * unlike (waves[i], waves[j], 12000, 12000))); d < nearest) { nearest = d; pair = juce::String (distInfo ((int) i).name) + " and " + distInfo ((int) j).name; }
    std::cout << "  the two most alike: " << pair << ", " << juce::String (nearest, 1) << " apart" << std::endl; check (nearest > 0.6f, "every distortion type sounds different");

    // Quiet in, quiet out: nothing hums, sticks or gates into noise
    for (int t = 0; t < kNumDist; ++t)
    {
        Bench b; b.distort (fxDist, t, 0.8f); auto a = saws (12000); b.run (a); juce::AudioBuffer<float> rest (2, 48000); rest.clear(); b.run (rest);
        check (rest.getMagnitude (36000, 12000) < 0.002f, juce::String (distInfo (t).name) + " falls silent after the sound");
    }
    // Oversampling removes tones that do not belong: a sine at 5 kHz must only have whole multiples of 5 kHz
    for (int t : { (int) dtHard, (int) dtTube, (int) dtTransistor, (int) dtFull, (int) dtGrind, (int) dtFuzz, (int) dtFold })
    {
        float dirt[4] = {};
        for (int os = 0; os < 4; ++os)
        {
            Bench b; b.distort (fxDist, t, 0.6f); b.set (fxDist, Distortion::os, (float) os); b.set (fxDist, Distortion::tone, 1); auto a = tone (24000, 5015.625, 0.5f); b.run (a);
            juce::dsp::FFT fft (13); std::vector<float> d (16384, 0.0f); for (int i = 0; i < 8192; ++i) d[(size_t) i] = a.getSample (0, 12000 + i) * (0.42f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / 8192) + 0.08f * std::cos (2 * juce::MathConstants<float>::twoPi * (float) i / 8192));
            fft.performFrequencyOnlyForwardTransform (d.data(), true); double in = 0, out = 0; const int f0 = 856; for (int i = 20; i < 3400; ++i) { const int near = std::abs (i - ((i + f0 / 2) / f0) * f0); (near < 5 ? in : out) += d[(size_t) i] * d[(size_t) i]; }
            dirt[os] = (float) (10 * std::log10 (out / in + 1.0e-12));
        }
        check (dirt[1] < dirt[0] - 3 && (dirt[2] < dirt[1] - 2 || dirt[2] < -60) && dirt[3] <= juce::jmax (-60.0f, dirt[2] + 1), juce::String (distInfo (t).name) + " gets cleaner with oversampling: " + juce::String (dirt[0], 1) + ", " + juce::String (dirt[1], 1) + ", " + juce::String (dirt[2], 1) + ", " + juce::String (dirt[3], 1) + " dB");
    }
    // Every control of every type does something
    for (int t = 0; t < kNumDist; ++t)
    {
        const auto& info = distInfo (t);
        auto heard = [t] (int c, float v) { Bench b; b.distort (fxDist, t, 0.4f); b.set (fxDist, c, v); auto a = saws (16000, 48000, t == dtFuzz && c == Distortion::x1 ? 0.004f : 0.12f); b.run (a); return a; };
        auto differs = [&] (int c, float v1, float v2) { const auto a = heard (c, v1), b = heard (c, v2); float m = 0; for (int i = 8000; i < 16000; ++i) m = juce::jmax (m, std::abs (a.getSample (0, i) - b.getSample (0, i))); return m > 0.004f; };
        for (int i = 0; i < 3; ++i) if (info.extra[i] != nullptr) check (differs (Distortion::x1 + i, 0, 1), juce::String (info.name) + ": " + info.extra[i] + " does something");
        if (info.bias) check (differs (Distortion::bias, 0, 0.8f), juce::String (info.name) + ": bias does something");
        if (info.threshold) check (differs (Distortion::thr, 0, -18), juce::String (info.name) + ": threshold does something");
        check (differs (Distortion::tone, 0.2f, 1) && differs (Distortion::out, 0, -12) && differs (Distortion::mix, 0.3f, 1) && differs (Distortion::drive, 0.1f, 0.9f), juce::String (info.name) + ": drive, tone, output and mix do something");
    }
}

static void testRack()
{
    // Any effect sounds the same in any unit
    for (int id = 0; id < kNumFx; ++id)
    {
        auto run = [id] (int unit) { Bench b; b.load (unit, id); auto a = saws (24000); b.run (a); return a; };
        const auto home = run (id);
        for (int unit : { 0, 4, 7, 9 }) if (unit != id) { const auto a = run (unit); float m = 0; for (int i = 0; i < 24000; ++i) m = juce::jmax (m, std::abs (a.getSample (0, i) - home.getSample (0, i))); check (m < 0.012f, juce::String (fxType (id).name) + " sounds the same in unit " + unitName (unit) + " as at home (" + juce::String (m, 5) + ")"); }
    }
    // Ten at once, all different and all their own
    {
        Processor p; p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256);
        for (int u = 0; u < kNumFx; ++u) { p.setFx (u, fxDist); p.setDistortionType (u, (u * 5) % kNumDist); p.setFxValue (u, Distortion::drive, 0.05f * (float) (u + 1)); p.setValue (p.fxOnId (u), 1); }
        bool own = true; for (int u = 0; u < kNumFx; ++u) own = own && p.fxIn (u) == fxDist && (int) p.fxValue (u, Distortion::type_) == (u * 5) % kNumDist && std::abs (p.fxValue (u, Distortion::drive) - 0.05f * (float) (u + 1)) < 1.0e-4f;
        check (own, "ten distortions keep ten sets of settings");
        const auto r = render (p, { 45, 57 }, 1.0, 1.5); check (finite (r.audio) && r.peak > 0.01f && r.peak < 4, "ten distortions in a row play");
        // Changing an effect and changing back brings its settings back, also through a project
        p.setFx (fxEq, fxDelay); p.setFxValue (fxEq, fxType (fxDelay).find ("fb"), 0.77f); p.setFx (fxEq, fxReverb); p.setFxValue (fxEq, 1, 9); p.setFx (fxEq, fxEq); p.setValue ("fx_eq_lg", 5);
        juce::MemoryBlock m; p.getStateInformation (m); Processor q; q.setStateInformation (m.getData(), (int) m.getSize());
        check (q.fxIn (fxEq) == fxEq && std::abs (q.value ("fx_eq_lg") - 5) < 0.01f, "a unit back at its first effect has its first settings"); q.setFx (fxEq, fxDelay); check (std::abs (q.fxValue (fxEq, 3) - 0.77f) < 0.001f, "a project remembers the settings of an effect that is not loaded"); q.setFx (fxEq, fxReverb); check (std::abs (q.fxValue (fxEq, 1) - 9) < 0.02f, "and of a second one");
        q.undo(); check (q.fxIn (fxEq) == fxDelay, "undo brings the effect before back"); q.redo(); check (q.fxIn (fxEq) == fxReverb, "redo");
        check (q.apvts.getParameter ("fx_c_c1")->getName (60).contains ("Reverb"), "the host sees what a general control does: " + q.apvts.getParameter ("fx_c_c2")->getName (60) + " = " + q.apvts.getParameter ("fx_c_c2")->getCurrentValueAsText());
        check (! q.apvts.getParameter ("fx_c_type")->isAutomatable(), "the effect in a unit is not automated");
    }
    // Swapping while it plays does not click. A steady sine: any click shows as energy it does not have
    {
        auto edge = [] (const juce::AudioBuffer<float>& a, int from, int to) { float m = 0; for (int i = from + 2; i < to; ++i) m = juce::jmax (m, std::abs (a.getSample (0, i) - 2 * a.getSample (0, i - 1) + a.getSample (0, i - 2))); return m; };
        float worst = 0; juce::String name;
        for (int from = 0; from <= kNumFx; ++from) for (int to = 0; to <= kNumFx; ++to)
        {
            if (from == to || from == fxDist || to == fxDist) continue;            // distortion makes edges of its own
            Bench b; if (from == fxEmpty) { b.patch.unit[3].type = 0; b.chain.install (3, fxEmpty); } else b.load (3, from);
            auto a = tone (19200, 200, 0.4f); b.run (a, [&] (int at) { if (at == 9600) { if (to == fxEmpty) { b.patch.unit[3].type = 0; b.chain.install (3, fxEmpty); } else b.load (3, to); } });
            const float e = edge (a, 9500, 13000), calm = juce::jmax (edge (a, 6000, 9500), edge (a, 15000, 19000)); if (e - calm > worst) { worst = e - calm; name = juce::String (fxType (from).name) + " to " + fxType (to).name; }
        }
        std::cout << "  sharpest edge from changing an effect: " << juce::String (worst, 4) << " (" << name << ")" << std::endl; check (worst < 0.012f, "changing an effect does not click");
        worst = 0; for (int from = 0; from < kNumDist; ++from) for (int to = 0; to < kNumDist; ++to)
        {
            if (from == to) continue; Bench b; b.distort (fxDist, from, 0.3f); auto a = tone (14400, 200, 0.4f); b.run (a, [&] (int at) { if (at == 7200) { b.patch.home[fxDist][Distortion::type_] = (float) to; for (int i = 0; i < 3; ++i) b.set (fxDist, Distortion::x1 + i, distInfo (to).def[i]); } });
            const float e = maxStep (a, 7100, 8400), calm = juce::jmax (maxStep (a, 4000, 7100), maxStep (a, 9600, 14400)); if (e - calm > worst) { worst = e - calm; name = juce::String (distInfo (from).name) + " to " + distInfo (to).name; }
        }
        std::cout << "  extra step from changing the distortion type: " << juce::String (worst, 3) << " (" << name << ")" << std::endl; check (worst < 0.12f, "changing the distortion type does not click");
    }
    // Presets of one effect fit in any unit
    {
        Processor p; PresetBank bank (p); p.setFx (fxChorus, fxDelay); const auto where = p.fxPresetUnit (fxChorus); check (where == "fx_dly_@3", "a preset knows its unit: " + where);
        for (const auto& i : bank.list (Kind::FxUnit, where)) if (i.name == "Endless Echo") bank.load (Kind::FxUnit, i, where);
        check (std::abs (p.fxValue (fxChorus, 3) - 0.82f) < 0.001f && std::abs (p.value ("fx_dly_fb") - 0.4f) < 0.001f, "a delay preset loads into unit G and leaves the other delay alone");
        p.setFxValue (fxChorus, 3, 0.33f); check (bank.save (Kind::FxUnit, "__v8 test", "User", "", where).wasOk(), "saving it"); p.setFx (fxPhaser, fxDelay); bool found = false;
        for (const auto& i : bank.list (Kind::FxUnit, p.fxPresetUnit (fxPhaser))) if (i.name == "__v8 test") { found = true; bank.load (Kind::FxUnit, i, p.fxPresetUnit (fxPhaser)); check (std::abs (p.fxValue (fxPhaser, 3) - 0.33f) < 0.001f, "and loading it in another unit"); i.file.deleteFile(); } check (found, "a saved effect preset is listed for every unit that holds the effect");
        juce::StringArray problems; for (auto k : { Kind::Core, Kind::FxUnit, Kind::FxChainKind }) for (int i = 0; i < PresetBank::factoryCount (k); ++i) PresetBank::factoryTree (k, i, {}, &problems); check (problems.isEmpty(), "factory effect presets are well formed: " + problems.joinIntoString ("; "));
    }
    // A unit's own modulation target moves only that unit
    {
        Bench b; b.load (3, fxDelay); b.load (4, fxDelay); b.set (3, 6, 0); b.set (4, 6, 0); b.mods[dFxMix + unitLetter (4)] = 0.8f; auto a = saws (48000); const auto dry = a; b.run (a); float m = 0; for (int i = 30000; i < 48000; ++i) m = juce::jmax (m, std::abs (a.getSample (0, i) - dry.getSample (0, i)));
        check (m > 0.02f, "a unit's mix can be modulated"); Bench c; c.load (3, fxDelay); c.set (3, 6, 0); c.mods[dFxMix + unitLetter (4)] = 0.8f; auto a2 = saws (48000); c.run (a2); m = 0; for (int i = 30000; i < 48000; ++i) m = juce::jmax (m, std::abs (a2.getSample (0, i) - dry.getSample (0, i))); check (m < 1.0e-5f, "without touching the unit beside it");
    }
}

struct CoreBench
{
    Patch patch {}; float mods[kNumDests] = {}; EngineCore core; double sr;
    explicit CoreBench (double rate = 48000) : sr (rate) { forEachParam (patch, [] (const ParamDef& d, float& f) { f = d.def; }); patch.core.on = 1; core.prepare (rate); }
    void run (juce::AudioBuffer<float>& b, float note = 45, std::function<void (int)> each = nullptr) { for (int at = 0; at < b.getNumSamples(); at += kFxChunk) { if (each) each (at); core.process (b.getWritePointer (0, at), b.getWritePointer (1, at), juce::jmin (kFxChunk, b.getNumSamples() - at), patch, mods, note, 140, at / sr * 140 / 60, true, 0); } }
};
static void testCore()
{
    { CoreBench b; b.patch.core.on = 0; auto a = saws (4800); const auto dry = a; b.run (a); check (fingerprint (a) == fingerprint (dry), "Engine Core changes nothing while it is off"); }
    // Four characters, each its own
    std::vector<std::vector<float>> prints; for (float x : { 0.0f, 1.0f / 3, 2.0f / 3, 1.0f }) { CoreBench b; b.patch.core.x = x; b.patch.core.y = 0.6f; auto a = saws (24000); b.run (a, 33); prints.push_back (spectrum (a, 14000)); }
    { auto d = saws (24000); prints.push_back (spectrum (d, 14000)); } float nearest = 1000; for (size_t i = 0; i < prints.size(); ++i) for (size_t j = 0; j < i; ++j) nearest = juce::jmin (nearest, apart (prints[i], prints[j])); std::cout << "  characters differ by at least " << juce::String (nearest, 1) << " dB on average" << std::endl; check (nearest > 3, "the four characters and the plain sound are far apart");
    // Y goes from subtle to extreme
    { float before = 0; bool rising = true; auto d = saws (24000); const auto plain = spectrum (d, 14000); for (float y : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }) { CoreBench b; b.patch.core.x = 0.4f; b.patch.core.y = y; auto a = saws (24000); b.run (a, 33); const float now = apart (spectrum (a, 14000), plain); rising = rising && now > before - 0.3f; before = now; } check (rising && before > 5, "more Y is further from the plain sound: " + juce::String (before, 1) + " dB at the top"); }
    // Level stays level all over the sphere
    float lo = 100, hi = -100; for (float x = 0; x <= 1.001f; x += 0.125f) for (float y = 0; y <= 1.001f; y += 0.25f) { CoreBench b; b.patch.core.x = x; b.patch.core.y = y; auto a = saws (48000); const double in = level (a, 24000, 24000); b.run (a, 33); const float off = db ((float) level (a, 24000, 24000), (float) in); lo = juce::jmin (lo, off); hi = juce::jmax (hi, off); }
    std::cout << "  level across the sphere: " << juce::String (lo, 1) << " to " << juce::String (hi, 1) << " dB" << std::endl; check (lo > -4 && hi < 2.5f, "moving across the sphere changes the character, not the volume");
    // Anything goes: random settings that jump, at every sample rate, with loud and broken input
    juce::Random r (5); float top = 0; for (double sr : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        CoreBench b (sr); juce::AudioBuffer<float> a (2, (int) (sr * 3)); for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) a.setSample (c, i, (i / 9000) % 4 == 3 ? 0.0f : (r.nextFloat() * 2 - 1) * ((i / 9000) % 4 == 1 ? 3.0f : 0.5f));
        b.run (a, 45, [&] (int at) { if (at % 1024 == 0) forEachParam (b.patch, [&] (const ParamDef& d, float& f) { if (d.id.startsWith ("core_") && d.id != "core_out" && d.id != "core_place") f = d.type == ParamDef::Float ? d.min + r.nextFloat() * (d.max - d.min) : (float) r.nextInt ((int) d.max + 1); }); });
        check (finite (a), "random jumps stay finite at " + juce::String (sr)); top = juce::jmax (top, a.getMagnitude (0, a.getNumSamples()));
    }
    check (top < 6, "and within bounds: " + juce::String (top, 2));
    // Mix lines the two sounds up: half of an engine that does nothing is still the plain sound, highs included
    { float worst = 0; for (double hz : { 3000.0, 8000.0, 14000.0 }) { float l[2]; for (int half = 0; half < 2; ++half) { CoreBench b; b.patch.core.amount = 0; b.patch.core.body = 0; b.patch.core.feedback = 0; b.patch.core.mix = half ? 0.5f : 1.0f; auto a = tone (24000, hz, 0.3f); b.run (a); l[half] = (float) level (a, 12000, 12000); } worst = juce::jmax (worst, std::abs (db (l[1], l[0]))); } check (worst < 0.3f, "Mix does not thin the highs: " + juce::String (worst, 2) + " dB"); }
    // Feedback at full never drones on
    { CoreBench b; b.patch.core.feedback = b.patch.core.y = b.patch.core.amount = b.patch.core.x = b.patch.core.drive = 1; auto a = saws (24000); b.run (a, 45); juce::AudioBuffer<float> rest (2, 96000); rest.clear(); b.run (rest, 45); check (rest.getMagnitude (72000, 24000) < 1.0e-4f, "full feedback dies away once the sound stops: " + juce::String (rest.getMagnitude (72000, 24000), 6)); }
    // Moving and switching: no edges beyond what the sound has anyway
    {
        auto edge = [] (const juce::AudioBuffer<float>& a, int from, int to) { float m = 0; for (int i = from + 2; i < to; ++i) m = juce::jmax (m, std::abs (a.getSample (0, i) - 2 * a.getSample (0, i - 1) + a.getSample (0, i - 2))); return m; };
        for (const char* what : { "on and off", "a jump across the sphere", "before and after" })
        {
            CoreBench b; b.patch.core.y = 0.5f; auto a = tone (48000, 110, 0.4f); const juce::String w (what);
            b.run (a, 45, [&] (int at) { if (at == 23040) { if (w[0] == 'o') b.patch.core.on = 0; else if (w[0] == 'a') { b.patch.core.x = 1; b.patch.core.y = 0.9f; } else b.patch.core.place = 1; } if (at == 30720) { b.patch.core.on = 1; b.patch.core.x = 0.33f; b.patch.core.y = 0.5f; b.patch.core.place = 0; } });
            const float e = juce::jmax (edge (a, 23000, 28000), edge (a, 30700, 36000)), calm = juce::jmax (edge (a, 15000, 23000), edge (a, 28500, 30600)); check (e < calm + (w[0] == 'a' ? 0.02f : 0.012f), w + " does not click: " + juce::String (e, 4) + " against " + juce::String (calm, 4));
        }
    }
    // The size of the host's blocks does not matter, tuning follows the note, and modulation arrives
    { Processor p; PresetBank bank (p); for (const auto& i : bank.list (Kind::Patch)) if (i.name == "String Theory") bank.load (Kind::Patch, i); p.setValue ("o1_rand", 0); p.setValue ("noise_level", 0); p.setValue ("analog", 0); const auto a = render (p, { 57 }, 0.6, 1, 48000, 32); juce::MemoryBlock m; p.getStateInformation (m); juce::String prints; for (int size : { 32, 480, 1024 }) { Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); prints << juce::String::toHexString ((juce::int64) fingerprint (render (q, { 57 }, 0.6, 1, 48000, size).audio)) << " "; } const auto t = juce::StringArray::fromTokens (prints.trim(), " ", {}); check (t[0] == t[1] && t[1] == t[2], "Engine Core sounds the same at any buffer size"); check (std::abs (p.engineCore().shownHz.load() - 220) < 1.5f, "it is tuned to the note"); }
    { CoreBench b; b.mods[dCoreX] = 0.5f; b.patch.core.x = 0.2f; auto a = saws (24000); b.run (a, 45); check (std::abs (b.core.shownX.load() - 0.7f) < 0.01f, "X can be modulated"); b.patch.core.motion = 1; b.patch.core.rate = 2; float min = 1, max = 0; auto c = saws (48000); b.run (c, 45, [&] (int) { min = juce::jmin (min, b.core.shownX.load()); max = juce::jmax (max, b.core.shownX.load()); }); check (max - min > 0.4f, "Motion moves it"); }
    { Processor p; juce::ValueTree t; p.setValue ("core_on", 1); p.setValue ("core_x", 0.83f); p.setValue ("core_orbit", 2); juce::MemoryBlock m; p.getStateInformation (m); Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); check (std::abs (q.value ("core_x") - 0.83f) < 1.0e-4f && q.value ("core_on") > 0.5f && (int) q.value ("core_orbit") == 2, "a project keeps the Core settings"); }
}

// The sounds this version added, for listening and measuring
static void listenCore (const juce::File& dir)
{
    dir.createDirectory(); Processor p; PresetBank bank (p);
    for (const auto& i : bank.list (Kind::Core)) { bank.load (Kind::Patch, bank.list (Kind::Patch)[0]); p.setValue ("fx_rev_on", 0); p.setValue ("fx_dly_on", 0); bank.load (Kind::Core, i); p.setValue ("core_on", 1); const auto r = render (p, { 45, 57 }, 2, 2.3); p.setValue ("core_on", 0); const auto d = render (p, { 45, 57 }, 2, 2.3); std::cout << i.name << ": " << juce::String (db (r.rms, d.rms), 1) << " dB, peak " << juce::String (r.peak, 2) << ", " << juce::String (apart (spectrum (r.audio, 40000), spectrum (d.audio, 40000)), 1) << " dB of change, CPU " << juce::String (100 * (r.seconds - d.seconds) / 2.3, 2) << "% more" << std::endl; writeWav (dir.getChildFile (i.name + ".wav"), r.audio, 48000); }
}

static void testRealTime()
{
    Processor p; PresetBank bank (p); for (const auto& i : bank.list (Kind::Patch)) if (i.name == "Reactor Reese") bank.load (Kind::Patch, i);
    p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256); juce::AudioBuffer<float> b (2, 256); int count = 0, worst = 0;
    auto go = [&] (int blocks) { for (int i = 0; i < blocks; ++i) { juce::MidiBuffer m; if (i % 40 == 0) { m.addEvent (juce::MidiMessage::noteOn (1, 33 + i % 12, 0.8f), 3); m.addEvent (juce::MidiMessage::noteOff (1, 33 + (i + 5) % 12), 90); } { Watch w; p.processBlock (b, m); } worst = juce::jmax (worst, Watch::count()); count += Watch::count(); } };
    go (200); for (int u = 0; u < kNumFx; ++u) { p.setFx (u, (u * 3 + 1) % kNumFx); p.setValue (p.fxOnId (u), 1); go (30); } for (int t = 0; t < kNumDist; ++t) { p.setFx (3, fxDist); p.setDistortionType (3, t); go (20); }
    p.setValue ("core_place", 1); go (20); for (float x = 0; x < 1; x += 0.1f) { p.setValue ("core_x", x); go (5); } p.prefs->set ("velocity", 2); go (80); p.prefs->set ("velocity", 1);
    check (count == 0, "the audio thread never asks for memory: " + juce::String (count) + " requests, " + juce::String (worst) + " in one block");

    // The editor and the audio at the same time
    std::atomic<bool> stop { false }; std::atomic<bool> bad { false };
    std::thread audio ([&] { juce::AudioBuffer<float> a (2, 128); int k = 0; while (! stop) { juce::MidiBuffer m; if (++k % 30 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 40 + k % 24, 0.8f), 0); if (k % 30 == 15) m.addEvent (juce::MidiMessage::allNotesOff (1), 0); p.processBlock (a, m); if (! finite (a)) bad = true; } });
    juce::Random r (3); const auto until = juce::Time::getMillisecondCounter() + 2500; int swaps = 0;
    while (juce::Time::getMillisecondCounter() < until) { const int u = r.nextInt (kNumFx); p.setFx (u, r.nextInt (kNumFx + 1)); ++swaps; if (r.nextInt (3) == 0) p.undo(); if (r.nextInt (9) == 0) bank.step (1); if (r.nextInt (12) == 0) { juce::MemoryBlock m; p.getStateInformation (m); p.setStateInformation (m.getData(), (int) m.getSize()); } juce::MessageManager::getInstance()->runDispatchLoopUntil (2); }
    stop = true; audio.join(); check (! bad, "effects can be swapped " + juce::String (swaps) + " times while it plays");
}

// Every setting on this computer does what it says.
static void testSettings()
{
    Processor p; const QuietIntro quiet (p); auto& s = *p.prefs; PresetBank bank (p); p.initialise (Kind::Patch); juce::StringArray kept; const char* keys[] = { "velocity", "channel", "pedal", "mpe", "transportStop", "voiceLimit", "unisonLimit", "draft1", "tail", "confirmLoad", "showFooter", "startTab", "doubleClick", "readouts", "typeOctave", "keyVelocity", "animation", "wheelVibrato", "fxOver", "tooltips" };
    for (auto* k : keys) kept.add (juce::String (s.get (k)));
    s.resetAll(); p.setValue ("o1_rand", 0); p.setValue ("analog", 0); p.setValue ("e1_r", 0.3f);
    auto loud = [&] (float vel) { return render (p, { 60 }, 0.3, 0.4, 48000, 256, vel).rms; };
    const float soft = loud (0.4f); s.set ("velocity", 0); check (loud (0.4f) > soft * 1.05f, "Soft touch plays louder"); s.set ("velocity", 2); check (loud (0.4f) < soft * 0.95f, "Firm touch plays quieter"); s.set ("velocity", 3); check (std::abs (loud (0.4f) - loud (1.0f)) < 0.001f, "Always full"); s.set ("velocity", 1); check (std::abs (loud (0.4f) / soft - 1) < 0.02f, "As played");
    s.set ("channel", 5); check (loud (0.8f) < 1.0e-5f, "another channel is not heard"); s.set ("channel", 1); check (loud (0.8f) > 0.01f, "the chosen channel is"); s.set ("channel", 0);

    auto block = [&] (std::initializer_list<juce::MidiMessage> all, int blocks = 1) { float m = 0; for (int i = 0; i < blocks; ++i) { juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer in; if (i == 0) for (const auto& x : all) in.addEvent (x, 0); p.processBlock (b, in); m = b.getMagnitude (0, 256); } return m; };
    auto fresh = [&] { p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256); }; using M = juce::MidiMessage;
    fresh(); block ({ M::controllerEvent (1, 64, 127), M::noteOn (1, 60, 0.8f) }, 20); check (block ({ M::noteOff (1, 60) }, 200) > 0.01f, "the pedal holds a note"); s.set ("pedal", 0); fresh(); block ({ M::controllerEvent (1, 64, 127), M::noteOn (1, 60, 0.8f) }, 20); check (block ({ M::noteOff (1, 60) }, 400) < 0.001f, "unless it is switched off"); s.set ("pedal", 1);
    // MPE: bending one note leaves the other alone
    s.set ("mpe", 1); fresh(); p.setValue ("f1_on", 0); p.setValue ("o1_table", 3);
    { juce::AudioBuffer<float> all (2, 256 * 120); for (int i = 0; i < 120; ++i) { juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer in; if (i == 0) { in.addEvent (M::noteOn (2, 60, 0.8f), 0); in.addEvent (M::noteOn (3, 67, 0.8f), 0); in.addEvent (M::pitchWheel (3, 8192 + 8192 * 5 / 48), 1); } p.processBlock (b, in); for (int c = 0; c < 2; ++c) all.copyFrom (c, i * 256, b, c, 0, 256); }
      const auto e = [&] (double note) { return energyAt (all, 440 * std::pow (2, (note - 69) / 12), 48000, 14000, 16000); }; check (e (60) > 10 * e (65) && e (72) > 10 * e (67), "MPE bends one note and not the other"); } s.set ("mpe", 0);
    // Transport
    for (int action = 0; action < 3; ++action) { s.set ("transportStop", action); fresh(); FakeHost host; p.setPlayHead (&host); block ({ M::noteOn (1, 60, 0.8f) }, 20); host.playing = false; const float at1 = block ({}, 3), at2 = block ({}, 300); p.setPlayHead (nullptr); check (action == 0 ? at2 > 0.01f : action == 1 ? at1 > 0.001f && at2 < 0.001f : at1 < 0.002f && at2 < 0.001f, "when the host stops, choice " + juce::String (action)); } s.set ("transportStop", 0);
    // Limits
    s.set ("voiceLimit", 2); fresh(); block ({ M::noteOn (1, 60, 0.8f), M::noteOn (1, 64, 0.8f), M::noteOn (1, 67, 0.8f), M::noteOn (1, 71, 0.8f) }, 60); check (p.activeVoices() <= 2, "the voice limit holds: " + juce::String (p.activeVoices())); s.set ("voiceLimit", 32);
    p.setValue ("o1_uni", 8); p.setValue ("o1_table", 0); auto print = [&] { return fingerprint (render (p, { 60 }, 0.1, 0.2).audio); }; const auto normal = print(); check (print() == normal, "a render repeats exactly"); s.set ("unisonLimit", 2); check (print() != normal, "the unison limit thins the stack"); s.set ("unisonLimit", 16); s.set ("draft1", 1); check (print() != normal, "draft changes the sound a little"); s.set ("draft1", 0); check (print() == normal, "and it comes back");
    // Keys that track, tuning
    p.setValue ("o1_uni", 1); p.setValue ("o1_table", 3); auto pitchAt = [&] (int note, double hz) { const auto a = render (p, { note }, 0.7, 0.8); return energyAt (a.audio, hz, 48000, 9600, 19200) / juce::jmax (1.0e-9f, energyAt (a.audio, hz * 1.03, 48000, 9600, 19200)); };
    check (pitchAt (69, 440) > 20, "A4 is 440 Hz"); { auto t = p.tuning; t.a4 = 432; p.setTuning (t); } check (pitchAt (69, 432) > 20, "or 432");
    { Processor::Tuning t; check (Processor::readScala ("! x.scl\nQuarter comma\n 7\n!\n193.157\n386.314\n 503.422\n696.578\n889.735\n1082.892\n 2/1\n", t).wasOk() && t.cents.size() == 7, "a Scala file is read"); p.setTuning (t); check (pitchAt (64, 440 * std::pow (2, -9 / 12.0) * std::pow (2, 696.578 / 1200)) > 20, "and plays its fourth step on the fourth key"); check (Processor::readScala ("nonsense", t).failed() && Processor::readScala ("a\n 5\n1.0\n", t).failed(), "a broken one is refused"); }
    { juce::MemoryBlock m; p.getStateInformation (m); Processor q; check (q.tuning.cents.empty(), "a new instance is not affected"); q.setStateInformation (m.getData(), (int) m.getSize()); check (q.tuning.cents.size() == 7, "a project keeps its scale"); } p.setTuning ({});
    p.setValue ("o1_track", 0); check (pitchAt (81, 261.63) > 20, "an oscillator that does not follow the keys plays middle C"); p.setValue ("o1_track", 1);
    // Voices
    { p.setValue ("voice_mode", 1); p.setValue ("mono_priority", 1); fresh(); block ({ M::noteOn (1, 69, 0.8f), M::noteOn (1, 57, 0.8f) }, 4); juce::AudioBuffer<float> b (2, 19200); for (int i = 0; i < 75; ++i) { juce::AudioBuffer<float> c (2, 256); juce::MidiBuffer none; p.processBlock (c, none); for (int k = 0; k < 2; ++k) b.copyFrom (k, i * 256, c, k, 0, 256); } check (energyAt (b, 440, 48000, 4800, 9600) > 20 * energyAt (b, 220, 48000, 4800, 9600), "highest note wins"); p.setValue ("voice_mode", 0); }
    // Starting sound. The person's own file is put back
    { const auto f = Processor::defaultPatchFile(); juce::MemoryBlock own; const bool had = f.existsAsFile(); if (had) f.loadFileAsData (own); p.setValue ("f1_cutoff", 1234); check (p.modified(), "a change is noticed"); check (p.saveDefaultPatch().wasOk(), "the starting sound is saved"); { Processor q; check (std::abs (q.value ("f1_cutoff") - 1234) < 2 && ! q.modified(), "a new instance starts with it"); q.setValue ("f1_cutoff", 500); q.initialise (Kind::Patch); check (std::abs (q.value ("f1_cutoff") - 1234) < 2, "so does Init"); q.setValue ("core_on", 1); q.saveDefaultPatch(); Processor old; juce::MemoryBlock m; { Processor plain; auto t = plain.saveTree (Kind::Session); auto all = t.getChildWithName ("Params"); for (int i = all.getNumProperties(); --i >= 0;) if (all.getPropertyName (i).toString().startsWith ("core_")) all.removeProperty (all.getPropertyName (i), nullptr); juce::AudioProcessor::copyXmlToBinary (*t.createXml(), m); } check (old.value ("core_on") > 0.5f, "a starting sound can use Engine Core"); old.setStateInformation (m.getData(), (int) m.getSize()); check (old.value ("core_on") < 0.5f, "but a project from before it opens without"); } f.deleteFile(); if (had) f.replaceWithData (own.getData(), own.getSize()); }

    // The window
    {
        Editor e (p); e.addToDesktop (0); e.setVisible (true); Seat seat { e }; seat.wait (200); auto* opt = seat.find<juce::Button> ([] (juce::Button& b) { return b.getButtonText() == "Options"; }); check (opt != nullptr, "there is an Options button"); seat.click (seat.middle (*opt)); seat.wait (200);
        check (e.settings() != nullptr && e.settings()->isOnDesktop() && e.settings()->getTopLevelComponent() == e.settings(), "Options opens a window of its own"); if (e.settings() == nullptr) return; auto& w = *e.settings();
        w.setSize (640, 400); seat.wait (30); w.setSize (900, 700); seat.wait (30); check (w.getWidth() == 900, "it can be resized"); int rows = 0; bool named = true, resets = true;
        for (int i = 0; i < SettingsPanel::numPages; ++i) { w.panel.show (i); seat.wait (20); for (auto& r : w.panel.shownRows()) if (! r->heading) { ++rows; named = named && r->label.isNotEmpty(); if (r->reset) r->reset(); } } std::cout << "  " << rows << " settings" << std::endl; check (named && resets && rows > 40, "every page is filled");
        w.panel.show (SettingsPanel::interface_); const int before = e.getHeight(); s.set ("showFooter", 0); seat.wait (250); check (e.getHeight() < before && std::abs ((float) e.getWidth() / (float) e.getHeight() - 1240.0f / 724) < 0.01f, "hiding the keyboard makes the window shorter"); s.set ("showFooter", 1); seat.wait (250); check (std::abs (e.getHeight() - before) <= 1, "and back");
        s.set ("animation", 2); seat.wait (250); check (motion::reduced(), "reduced animation"); s.set ("animation", 1); seat.wait (250); check (! motion::reduced(), "full animation"); s.set ("animation", 0); seat.wait (250);
        // A second window hears about it too
        { Processor p2; check (p2.prefs->get ("velocity") == 1, "settings are shared"); s.set ("velocity", 2); check (p2.prefs->get ("velocity") == 2, "between instances, at once"); s.set ("velocity", 1); }
        e.closeSettings(); seat.wait (100); check (e.settings() == nullptr, "it closes"); check (! e.hasKeyboardFocus (true), "and leaves the keyboard to the host");
        // Asking before a changed sound is replaced
        bank.load (Kind::Patch, bank.list (Kind::Patch)[3]); p.setValue ("f1_cutoff", 777); s.set ("confirmLoad", 1); auto* next = seat.find<juce::Button> ([] (juce::Button& b) { return b.getButtonText() == ">"; }); next->triggerClick(); seat.wait (200);
        auto* ask = dynamic_cast<juce::AlertWindow*> (juce::ModalComponentManager::getInstance()->getModalComponent (0)); check (ask != nullptr && std::abs (p.value ("f1_cutoff") - 777) < 1, "it asks before replacing a changed sound"); if (ask != nullptr) { png (ask->createComponentSnapshot (ask->getLocalBounds()), juce::File ("/tmp/out/ask.png")); ask->exitModalState (0); seat.wait (100); check (std::abs (p.value ("f1_cutoff") - 777) < 1, "Keep it keeps it"); next->triggerClick(); seat.wait (200); if (auto* a2 = juce::ModalComponentManager::getInstance()->getModalComponent (0)) a2->exitModalState (1); seat.wait (100); check (std::abs (p.value ("f1_cutoff") - 777) > 1, "Replace replaces it"); }
        // Dragging the sphere
        e.showTab (Editor::tabCore); seat.wait (100); auto& ball = e.core().sphere; for (float x : { 0.0f, 0.3f, 1.0f }) for (float y : { 0.0f, 0.6f, 1.0f }) { const auto back = ball.position (ball.spot (x, y)); check (std::abs (back.x - x) < 0.012f && std::abs (back.y - y) < 0.012f, "the sphere maps back at " + juce::String (x) + ", " + juce::String (y)); }
        p.setValue ("core_x", 0.5f); p.setValue ("core_y", 0.5f); const auto at = [&] (float x, float y) { return e.getLocalPoint (&ball, ball.spot (x, y)); }; seat.mouse (at (0.5f, 0.5f), false); seat.mouse (at (0.5f, 0.5f), true); seat.mouse (at (0.7f, 0.6f), true); seat.mouse (at (0.9f, 0.8f), true); seat.mouse (at (0.9f, 0.8f), false); seat.wait (30); check (std::abs (p.value ("core_x") - 0.9f) < 0.02f && std::abs (p.value ("core_y") - 0.8f) < 0.02f, "dragging the sphere sets X and Y: " + juce::String (p.value ("core_x"), 3) + ", " + juce::String (p.value ("core_y"), 3)); p.undo(); check (std::abs (p.value ("core_x") - 0.5f) < 0.01f && std::abs (p.value ("core_y") - 0.5f) < 0.01f, "one undo takes the whole drag back");
        // Changing the effect with the menu of a card
        e.showTab (Editor::tabFx); seat.wait (60); auto* card = seat.find<FxCard> ([] (FxCard& c) { return c.unit == fxChorus; }); auto* menu = seat.find<MenuBox> ([] (MenuBox&) { return true; }, card); menu->setSelectedId (fxDelay + 1, juce::sendNotificationSync); seat.wait (80); check (p.fxIn (fxChorus) == fxDelay && seat.find<Knob> ([] (Knob& k) { return k.id == "fx_g_c4"; }, card) != nullptr, "the menu on a card changes the effect and its controls");
    }
    // Automation written by version 7 for the two lists that grew
    {
        using W = juce::AudioProcessor::WrapperType; juce::AudioProcessor::setTypeOfNextNewPlugin (W::wrapperType_VST3); juce::PluginHostType::jucePlugInClientCurrentWrapperType = W::wrapperType_VST3; Processor v; juce::PluginHostType::jucePlugInClientCurrentWrapperType = W::wrapperType_Undefined; juce::AudioProcessor::setTypeOfNextNewPlugin (W::wrapperType_Undefined);
        bool same = true; for (int i = 0; i < 4; ++i) { auto* q = v.apvts.getParameter ("fx_dist_type"); q->setValueNotifyingHost ((float) i / 3); same = same && (int) v.value ("fx_dist_type") == i; } for (int i = 0; i < 32; ++i) { auto* q = v.apvts.getParameter ("mx3_dst"); q->setValueNotifyingHost ((float) i / 31); same = same && (int) v.value ("mx3_dst") == i; } check (same, "old automation of the distortion type and of the router targets still means the same");
        bool all = true; for (int i = 0; i < kNumDist; ++i) { v.setValue ("fx_dist_type", (float) i); all = all && (int) v.value ("fx_dist_type") == i && v.apvts.getParameter ("fx_dist_type")->getCurrentValueAsText() == distInfo (i).name; } check (all, "and every new item can be reached");
    }
    for (int i = 0; i < kept.size(); ++i) s.set (keys[i], kept[i].getIntValue());
}
