// Version 13: every built-in sound sits in the middle, and the range below the bend wheel is dragged the way it bends.
struct Balance { double lean = 0, least = 1e9, most = -1e9; juce::String times; };       // dB, above 0 is left

// How far a sound leans to one side: the energy of both sides over several notes and takes, so that what moves from side to side evens out.
static Balance balanceOf (Processor& p, const juce::Array<int>& notes, double hold, double tail, int takes)
{
    Balance b; double el = 0, er = 0;
    for (int t = 0; t < takes; ++t)
    {
        auto n = notes; static const int moves[] = { 0, -5, 3, -2, 7, -7, 5, 2 }; for (auto& k : n) k += t < 8 ? moves[t] : (t * 7) % 25 - 12;
        const auto r = render (p, n, hold, hold + tail, 48000, 256, 0.85f, 0.05 + 0.173 * t);      // a different lead-in, so that no two takes get the same noise
        double l = 0, q = 0;
        for (int i = 0; i < r.audio.getNumSamples(); ++i) { l += juce::square ((double) r.audio.getSample (0, i)); q += juce::square ((double) r.audio.getSample (1, i)); }
        const double one = 10 * std::log10 ((l + 1e-12) / (q + 1e-12)); b.least = juce::jmin (b.least, one); b.most = juce::jmax (b.most, one); el += l; er += q;
    }
    b.lean = 10 * std::log10 ((el + 1e-12) / (er + 1e-12)); return b;
}

// name|kind|category|lean|least|most for every factory preset that makes or shapes sound.
template <typename Each> static void eachBalance (int takes, const juce::String& only, Each each)
{
    Processor p; PresetBank bank (p);
    for (auto kind : { Kind::Patch, Kind::Osc, Kind::Core, Kind::Sampler, Kind::FxChainKind, Kind::FxUnit })
        for (const auto& info : bank.list (kind))
        {
            if (! info.isFactory() || (only.isNotEmpty() && info.name != only)) continue;
            p.initialise (Kind::Patch); p.setValue ("o1_uni", 1);
            if (kind == Kind::Patch) loadWithPattern (bank, p, info); else bank.load (kind, info);
            if (kind == Kind::Sampler) p.setValue ("o1_on", 0);
            const bool drum = kind == Kind::Patch && isDrum (info.category);
            each (kind, info, balanceOf (p, kind == Kind::Patch ? notesFor (info.category) : juce::Array<int> { 57 }, drum ? 0.05 : info.category == "FX" ? 4.0 : 2.0, drum ? 1.0 : 1.5, takes));
        }
}
static void reportBalance (int takes, const juce::String& only)
{
    eachBalance (takes, only, [] (Kind k, const PresetInfo& i, const Balance& b) { std::cout << i.name << "|" << (int) k << "|" << i.category << "|" << juce::String (b.lean, 2) << "|" << juce::String (b.least, 2) << "|" << juce::String (b.most, 2) << std::endl; });
}

// Balanced noise through one stage at a time: here nothing is left to chance, so whatever leans, leans by itself.
static double noiseLean (Processor& p, double hold = 12, double tail = 3)
{
    p.setValue ("o1_on", 1); p.setValue ("o1_level", 0); p.setValue ("noise_level", 0.7f); p.setValue ("noise_colour", 1); p.setValue ("noise_width", 1); p.setValue ("f1_on", 0); p.setValue ("polyphony", 1); p.setValue ("volume", -12);
    return balanceOf (p, { 57 }, hold, tail, 1).lean;
}
static void stageLeans()
{
    if (juce::SystemStats::getEnvironmentVariable ("CORE", {}).isNotEmpty()) { Processor p; for (float x : { .5f, .55f, .6f, .64f, .67f, .7f, .75f }) for (float h : { 1.0f, 4.0f, 12.0f }) { p.initialise (Kind::Patch); p.setValue ("core_on", 1); p.setValue ("core_x", x); p.setValue ("core_y", 1); p.setValue ("core_amount", 1); p.setValue ("core_spread", 1); std::cout << x << " " << h << " " << noiseLean (p, h, 0.3) << std::endl; } return; }
    Processor p; PresetBank bank (p); auto say = [] (const juce::String& s, double d) { std::cout << s << "|" << juce::String (d, 2) << std::endl; };
    p.initialise (Kind::Patch); say ("nothing", noiseLean (p));
    for (auto kind : { Kind::FxUnit, Kind::FxChainKind, Kind::Core }) for (const auto& info : bank.list (kind)) if (info.isFactory()) { p.initialise (Kind::Patch); bank.load (kind, info); say (juce::String ((int) kind) + " " + info.category + " " + info.name, noiseLean (p)); }
    for (float x : { 0.0f, 0.33f, 0.67f, 1.0f }) for (float y : { 0.0f, 0.5f, 1.0f }) { p.initialise (Kind::Patch); p.setValue ("core_on", 1); p.setValue ("core_x", x); p.setValue ("core_y", y); p.setValue ("core_amount", 1); p.setValue ("core_spread", 1); say ("core " + juce::String (x) + " " + juce::String (y), noiseLean (p)); }
    for (float size : { 0.0f, 0.3f, 0.6f, 1.0f }) for (float decay : { 0.5f, 2.0f, 8.0f }) { p.initialise (Kind::Patch); p.setValue ("fx_rev_on", 1); p.setValue ("fx_rev_mix", 1); p.setValue ("fx_rev_size", size); p.setValue ("fx_rev_decay", decay); say ("reverb " + juce::String (size) + " " + juce::String (decay), noiseLean (p)); }
}

// The rule itself: with any number of voices and any width, both sides get the same.
static void testSides()
{
    for (int n = 1; n <= 16; ++n)
        for (float blend : { 0.0f, 0.5f, 1.0f })
        {
            double l = 0, r = 0, low = 0; bool same = true;
            for (int u = 0; u < n; ++u)
            {
                const float x = n == 1 ? 0.0f : 2.0f * (float) u / (float) (n - 1) - 1.0f, side = unisonSide (u, n, x), w = std::abs (x) < 1.01f / (float) n ? 1.0f : 0.05f + 0.95f * blend, a = (side + 1) * 0.25f * juce::MathConstants<float>::pi;
                l += juce::square (std::cos (a) * w); r += juce::square (std::sin (a) * w); low = juce::jmin (low, (double) side); if (n % 2 == 1 && ! juce::exactlyEqual (side, (u & 1) ? -x : x)) same = false;
            }
            check (std::abs (l - r) < 1e-5 && (n == 1 || low < -0.99), juce::String (n) + " voices balance and use the full width"); check (same, "odd numbers are as they always were");
        }
    Processor p;                                                                          // and through the engine: oscillator, second oscillator, sampler and grains
    for (int n : { 2, 3, 4, 5, 6, 8 }) for (int which = 0; which < 4; ++which)
    {
        p.initialise (Kind::Patch); PresetBank bank (p); const juce::String id = which == 0 ? "o1_" : which == 1 ? "o2_" : "smp_";
        if (which > 1) for (const auto& i : bank.list (Kind::Patch)) if (i.name == "Ghost Index") { bank.load (Kind::Patch, i); for (int f = 0; f < 10; ++f) p.setValue ("fx_" + juce::String::charToString ((juce::juce_wchar) ('a' + f)) + "_mix", 0); }
        p.setValue ("o1_on", which == 0); p.setValue ("o2_on", which == 1); p.setValue ("smp_on", which > 1); p.setValue ("smp_mode", which == 3 ? 2 : 0); p.setValue (id + "uni", n); p.setValue (id + "detune", 0.4f); p.setValue (id + "spread", 1); p.setValue (id + "blend", 1); p.setValue ("volume", -9);
        const auto b = balanceOf (p, { 57 }, 2.0, 0.5, 6); check (std::abs (b.lean) < 1.2, id + " with " + juce::String (n) + " voices is centered: " + juce::String (b.lean, 2) + " dB");
        if (n == 2) { const auto r = render (p, { 57 }, 1, 1.2); double both = 0, apart = 0; for (int i = 0; i < r.audio.getNumSamples(); ++i) { const double l = r.audio.getSample (0, i), q = r.audio.getSample (1, i); both += juce::square (l + q); apart += juce::square (l - q); } check (apart > 0.2 * both, "and wide"); }
    }
}
static void testCoreSides()
{
    Processor p;
    for (float w : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        p.initialise (Kind::Patch); p.setValue ("o1_level", 0); p.setValue ("noise_level", 0.7f); p.setValue ("noise_width", w); p.setValue ("volume", -12);
        const double d = balanceOf (p, { 57 }, 4, 0.2, 1).lean; check (std::abs (d) < 0.3, "noise is centered at a width of " + juce::String (w) + ": " + juce::String (d, 2) + " dB");
    }
    for (float x : { 0.0f, 0.3f, 0.6f, 1.0f }) for (float y : { 0.3f, 1.0f })
    {
        p.initialise (Kind::Patch); p.setValue ("core_on", 1); p.setValue ("core_x", x); p.setValue ("core_y", y); p.setValue ("core_amount", 1); p.setValue ("core_spread", 1);
        const double d = noiseLean (p, 4, 0.5); check (std::abs (d) < 1.2, "the Core is centered at " + juce::String (x) + ", " + juce::String (y) + ": " + juce::String (d, 2) + " dB");
    }
}

// Every built-in sound, loaded twice with others in between: it sits in the middle, and loading it again gives the same settings.
static void testCentered()
{
    int n = 0; juce::String worst; double most = 0;
    eachBalance (6, {}, [&] (Kind, const PresetInfo& i, const Balance& b)
    {
        ++n; if (std::abs (b.lean) > most) { most = std::abs (b.lean); worst = i.name; }
        const bool roams = i.category == "FX" || i.category == "Pad" || i.category == "Space" || i.category == "Creative";      // long resonant tails and slow movement: single notes lean either way by chance
        check (std::abs (b.lean) < (roams ? 4.5 : 2.6), i.name + " is centered: " + juce::String (b.lean, 2) + " dB");
    });
    std::cout << "  " << n << " built-in presets, furthest from the middle over six notes: " << worst << ", " << juce::String (most, 2) << " dB" << std::endl;
    Processor p; PresetBank bank (p); const auto all = bank.list (Kind::Patch); std::map<juce::String, std::vector<float>> first;
    for (int pass = 0; pass < 3; ++pass) for (const auto& i : all)
    {
        if (! i.isFactory()) continue; bank.load (Kind::Patch, i); std::vector<float> v; for (auto* q : p.getParameters()) v.push_back (std::round (q->getValue() * 1.0e5f) * 1.0e-5f);      // the last digits of a logarithmic scale may round either way
        if (pass == 0) { first[i.name] = v; { check (p.value ("fx_wid_haas") < 0.01f, i.name + " delays neither side"); } for (const auto* id : { "o1_pan", "o2_pan", "smp_pan" }) check (std::abs (p.value (id)) < 1e-4f, i.name + ": " + id + " is in the middle"); } else if (v != first[i.name]) { juce::StringArray what; for (size_t k = 0; k < v.size(); ++k) if (! juce::exactlyEqual (v[k], first[i.name][k])) what.add (p.getParameters()[(int) k]->getName (40) + " " + juce::String (first[i.name][k], 5) + ">" + juce::String (v[k], 5)); check (false, i.name + " loads the same every time: " + what.joinIntoString (", ")); }
    }
    check (true, "three rounds of loading");
}

static void testBend13()
{
    Studio b (true); auto& p = b.p; auto& e = *b.e; b.look(); auto* r = findIn<BendReadout> (e); if (r == nullptr) { check (false, "the display beside the wheel"); return; } using R = BendReadout; plainSine (b);
    auto at = [&] (R::Part k) { return r->area (k).getCentre().toFloat(); }; const juce::Point<float> step (0, 9);
    auto pitch = [&] (int wheelAt) { b.send (juce::MidiMessage::pitchWheel (1, wheelAt)); b.run (8); return 12 * std::log2 (heardPitch (b, 60) / 440); };
    b.on (69); b.run (30);
    {
        Mouse m { *r }; m.press (at (R::down)); int was = r->range (false); bool steady = true, heard = true, sign = true;
        for (int i = 1; i <= 100; ++i) { m.to (at (R::down) + juce::Point<float> (0, (float) i)); const int now = r->range (false); steady &= now == was || now == was + 1; if (now != was && now % 5 == 0) heard &= std::abs (pitch (0) + now) < 0.03; was = now; sign &= p.bendRange (false) >= 0; }
        check (steady && was == 12, "dragged down, the range down grows one semitone at a time to 12"); check (heard && sign, "and is heard at once, at every step"); check (r->range (true) == 2 && std::abs (pitch (16383) - 2) < 0.03, "the range up is left alone");
        for (int i = 100; i >= -40; --i) { m.to (at (R::down) + juce::Point<float> (0, (float) i)); const int now = r->range (false); steady &= now == was || now == was - 1; was = now; }
        check (steady && was == 0 && std::abs (pitch (0)) < 0.03, "dragged back up it shrinks to 0, and the wheel then does nothing downward"); m.release();
    }
    { Mouse m { *r }; m.drag (at (R::up), at (R::up) - step * 10.0f); check (r->range (true) == 12 && r->range (false) == 0 && std::abs (pitch (16383) - 12) < 0.03, "dragged up, the range up grows"); m.drag (at (R::up), at (R::up) + step * 9.0f); check (r->range (true) == 3 && std::abs (pitch (16383) - 3) < 0.03, "dragged down it shrinks"); }
    { Mouse m { *r }; m.drag (at (R::down), at (R::down) + step * 7.0f); check (r->range (false) == 7 && std::abs (pitch (0) + 7) < 0.03, "seven down"); p.undo(); check (r->range (false) == 0, "one step of Undo"); r->mouseMove (m.event (at (R::down))); check (r->getTooltip().contains ("Drag down for more"), r->getTooltip()); r->mouseMove (m.event (at (R::up))); check (r->getTooltip().contains ("Drag up for more"), r->getTooltip()); }
}

static void testVersion13 (const juce::String& only)
{
    const std::pair<const char*, void (*)()> all[] = { { "sides", testSides }, { "core", testCoreSides }, { "centered", testCentered }, { "bend", testBend13 } };
    for (const auto& [n, f] : all) if (only.isEmpty() || only == n) { std::cout << "Version 13: " << n << std::endl; f(); }
}
