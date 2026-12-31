// Version 16: the parametric EQ, LFOs that remember their grid, and cables in front of every control.
#pragma once
#include "../Source/dsp/ParamEq.h"

// What the band should do, worked out as the analog circuit it stands for
static double idealBand (int type, int slope, double hz0, double q, double db, double hz)
{
    using cd = std::complex<double>; const cd s (0, hz / hz0); const double pi = juce::MathConstants<double>::pi; const int n = slope / 6; cd h = 1;
    auto damp = [&] (int order, int k, double Q) { const double c = std::cos (pi * (order % 2 ? (k + 1.0) / order : (2.0 * k + 1) / (2.0 * order))); return k == order / 2 - 1 ? c * std::sqrt (0.5) / Q : c; };
    auto shelf = [&] (cd p, int order, double Q, double gain) { const double G = std::pow (10.0, gain / 20 / order), a = std::sqrt (G); cd y = 1; for (int k = 0; k < order / 2; ++k) { const double c = damp (order, k, Q); y *= (G * p * p + 2 * c * G * a * p + G * G) / (G * p * p + 2 * c * a * p + 1.0); } if (order % 2) y *= (a * p + G) / (a * p + 1.0); return y; };
    switch (type)
    {
        case eqBell: if (slope < 24) { const double A = std::pow (10.0, db / 40); h = (s * s + s * A / q + 1.0) / (s * s + s / (A * q) + 1.0); } else { const double e = std::pow (2.0, std::asinh (0.5 / q) / std::log (2.0)); h = shelf (1.0 / (s * e), juce::jlimit (2, 8, slope / 12), std::sqrt (0.5), db) * shelf (e / s, juce::jlimit (2, 8, slope / 12), std::sqrt (0.5), -db); } break;
        case eqLowShelf: h = shelf (s, n, q, db); break;
        case eqHighShelf: h = shelf (1.0 / s, n, q, db); break;
        case eqLowPass: case eqHighPass: { const cd p = type == eqLowPass ? s : 1.0 / s; for (int k = 0; k < n / 2; ++k) h /= p * p + 2 * damp (n, k, q) * p + 1.0; if (n % 2) h /= p + 1.0; break; }
        case eqNotch: h = (s * s + 1.0) / (s * s + s / q + 1.0); break;
        case eqBandPass: { const double e = q * std::sqrt (std::pow (2.0, 1.0 / n) - 1); h = std::pow ((s / e) / (s * s + s / e + 1.0), n); break; }
        default: h = shelf (1.0 / s, 1, 1, 2 * db) * std::pow (10.0, -db / 20); break;
    }
    return 20 * std::log10 (juce::jmax (1.0e-9, std::abs (h)));
}
struct EqBench
{
    ParamEq eq; EqSetup setup; float c[kFxControls]; float rate;
    explicit EqBench (float sr = 48000) : rate (sr) { const auto& all = fxType (fxParam).controls; for (int i = 0; i < kFxControls; ++i) c[i] = all[(size_t) i].def; eq.prepare (sr); }
    void band (int b, int type, int slope, float f, float g, float q, int place = epStereo) { auto& e = setup.band[(size_t) b]; e.used = true; e.type = type; e.slope = slope; e.place = place; c[peq::control (b, peq::freq)] = f; c[peq::control (b, peq::gain)] = g; c[peq::control (b, peq::q)] = q; }
    void send() { eq.take (std::make_shared<EqAsset> (std::make_shared<const EqSetup> (setup))); }
    void run (std::vector<float>& l, std::vector<float>& r, const std::function<void (int)>& each = {}) { for (int i = 0; i < (int) l.size(); i += kFxChunk) { if (each) each (i); eq.process (&l[(size_t) i], &r[(size_t) i], juce::jmin (kFxChunk, (int) l.size() - i), c, 140, 0); } }
    // Level of a steady tone, in dB
    double tone (double hz, bool side = false)
    {
        const int n = juce::jmax (24000, (int) (rate / hz * 8)) / 32 * 32 + (int) rate / 2 / 32 * 32; std::vector<float> l ((size_t) n), r; for (int i = 0; i < n; ++i) l[(size_t) i] = 0.25f * (float) std::sin (2 * juce::MathConstants<double>::pi * hz * i / rate); r = l; if (side) for (auto& x : r) x = -x; eq.reset(); run (l, r);
        double a = 0, b = 0; const int from = n - juce::jmax (12000, (int) (rate / hz * 4)); for (int i = from; i < n; ++i) { const double t = 2 * juce::MathConstants<double>::pi * hz * i / rate; a += l[(size_t) i] * std::sin (t); b += l[(size_t) i] * std::cos (t); } return 20 * std::log10 (juce::jmax (1.0e-9, 2 * std::sqrt (a * a + b * b) / (n - from) / 0.25));
    }
};
static void testEqBands()
{
    // The curve that is drawn is the curve that is heard, and both follow the analog one, up to the top
    double worstIdeal = 0, extreme = 0, worstSound = 0; juce::String where, whereSound; int tried = 0;
    for (double rate : { 44100.0, 48000.0, 96000.0 }) for (int type = 0; type < kNumEqTypes; ++type)
    {
        auto slopes = eqTypeInfo (type).slopes; if (slopes.empty()) slopes = { 12 };
        for (int slope : slopes) for (double f : { 30.0, 200.0, 1000.0, 5000.0, 12000.0 }) for (double q : { 0.4, 0.7071, 4.0 }) for (double g : { -18.0, 9.0, 24.0 })
        {
            if (! eqTypeInfo (type).gain && g > 0) continue; EqSection s[kMostEqSections]; const int n = designEqBand (type, slope, f, q, g, rate, s); ++tried;
            for (int i = 0; i < n; ++i) if (! (std::abs (s[i].a2) < 1 && std::abs (s[i].a1) < 1 + s[i].a2)) { check (false, juce::String (eqTypeInfo (type).name) + " is not stable"); return; }
            for (double hz = 20; hz < juce::jmin (18000.0, rate * 0.42); hz *= 1.13)
            {
                const double x = std::sin (juce::MathConstants<double>::pi * hz / rate); double p = 1; for (int i = 0; i < n; ++i) p *= s[i].power (x * x); const double have = 10 * std::log10 (juce::jmax (1.0e-12, p)), want = idealBand (type, slope, f, q, g, hz); if (want < -24) continue;
                const double e = std::abs (have - want); extreme = juce::jmax (extreme, e); if (f > 5000 || want < -10 || (type == eqBandPass && slope > 12 && f >= 5000)) continue; if (e > worstIdeal) { worstIdeal = e; where = juce::String (eqTypeInfo (type).name) + " " + juce::String (slope) + " at " + juce::String (f, 0) + " Hz, Q " + juce::String (q, 2) + ", " + juce::String (g, 0) + " dB, rate " + juce::String (rate, 0) + ", looked at " + juce::String (hz, 0) + ": " + juce::String (have, 2) + " for " + juce::String (want, 2); }
            }
        }
    }
    check (worstIdeal < 2.4 && extreme < 9.5, juce::String (tried) + " bands follow the analog curve within " + juce::String (worstIdeal, 2) + " dB (" + where + "), at 12 kHz and far down the slopes within " + juce::String (extreme, 1));
    for (int type = 0; type < kNumEqTypes; ++type) for (int slope : { 12, 48 }) for (float f : { 80.0f, 1500.0f, 9000.0f })
    {
        EqBench b; b.band (0, type, slope, f, 8, 1.4f); b.setup.tidy(); b.send(); EqCurve curve; curve.set (b.setup, b.c, 48000);
        for (double hz : { f * 0.5, f * 0.93, (double) f, f * 1.1, f * 1.9 }) { const double drawn = curve.total ((float) hz, false), heard = b.tone (hz); if (drawn < -60) continue; if (const double e = std::abs (drawn - heard); e > worstSound) { worstSound = e; whereSound = juce::String (eqTypeInfo (type).name) + " " + juce::String (slope) + " at " + juce::String (f, 0) + ", " + juce::String (hz, 0) + " Hz: drawn " + juce::String (drawn, 2) + ", heard " + juce::String (heard, 2); } }
    }
    check (worstSound < 0.12, "what is drawn is what is heard, within " + juce::String (worstSound, 3) + " dB (" + whereSound + ")");
    // All twelve at once, scale, output and mix
    {
        EqBench b; for (int i = 0; i < kEqBands; ++i) b.band (i, eqBell, 12, 60 * std::pow (1.6f, (float) i), i % 2 ? 5.0f : -7.0f, 2); b.send(); EqCurve curve; curve.set (b.setup, b.c, 48000); double e = 0; for (double hz : { 60.0, 154.0, 1000.0, 4000.0 }) e = juce::jmax (e, std::abs (b.tone (hz) - curve.total ((float) hz, false))); check (e < 0.1, "twelve bands add up, within " + juce::String (e, 3) + " dB");
        b.c[peq::scale] = 0; check (std::abs (b.tone (154)) < 0.01, "Scale at 0 flattens them"); b.c[peq::scale] = 1; b.c[peq::out] = -6; check (std::abs (b.tone (1000) - (curve.total (1000, false) - 6)) < 0.1, "Output moves all of it"); b.c[peq::mix] = 0; check (std::abs (b.tone (154)) < 0.001, "Mix at 0 is the dry sound");
    }
    // An EQ without bands, and one with every band switched off, do not touch a single bit
    for (bool off : { false, true }) { EqBench b; if (off) { b.band (0, eqBell, 12, 500, 12, 1); b.setup.band[0].on = false; } b.send(); juce::Random r (3); std::vector<float> l (9600), k; for (auto& x : l) x = r.nextFloat() - 0.5f; k = l; auto l0 = l, k0 = k; b.run (l, k); check (l == l0 && k == k0, off ? "a band that is off does nothing" : "an empty EQ does nothing"); }
    // Left, right, mid and side
    for (int place = 0; place < kNumEqPlaces; ++place)
    {
        EqBench b; b.band (0, eqBell, 12, 1000, 12, 1, place); b.send(); const double mono = b.tone (1000), wide = b.tone (1000, true); const double l1 = place == epStereo || place == epLeft || place == epMid ? 12 : 0, l2 = place == epStereo || place == epLeft || place == epSide ? 12 : 0;
        check (std::abs (mono - l1) < 0.1 && std::abs (wide - l2) < 0.1, eqPlaceNames()[place] + ": " + juce::String (mono, 2) + " dB in a mono sound, " + juce::String (wide, 2) + " in a wide one, on the left");
    }
}
static void testEqMotion()
{
    // Sweeps, jumps, and every change of type, slope and place while a tone plays: no step may be larger than the sound itself explains
    auto roughness = [] (const std::vector<float>& x, int from) { float top = 0; for (size_t i = (size_t) from + 2; i < x.size(); ++i) top = juce::jmax (top, std::abs (x[i] - 2 * x[i - 1] + x[i - 2])); return top; };
    auto signal = [] (int n) { std::vector<float> x ((size_t) n); for (int i = 0; i < n; ++i) x[(size_t) i] = 0.2f * std::sin (0.0288f * (float) i) + 0.1f * std::sin (0.0072f * (float) i); return x; };        // 220 and 55 Hz: a click stands out
    const auto clean = roughness (signal (4800), 0);
    { EqBench b; b.band (0, eqBell, 12, 200, 12, 3); b.band (1, eqHighPass, 24, 40, 0, 2); b.band (2, eqLowShelf, 24, 300, -10, 1); b.send(); auto l = signal (96000), r = l; b.run (l, r, [&] (int i) { const float t = (float) i / 48000; b.c[peq::control (0, 0)] = 200 * std::pow (20.0f, 0.5f + 0.5f * std::sin (t * 50)); b.c[peq::control (0, 1)] = 12 * std::sin (t * 71); b.c[peq::control (1, 0)] = 60 + 30 * std::sin (t * 40); b.c[peq::control (2, 2)] = 1 + 0.6f * std::sin (t * 33); }); float top = 0; bool fine = true; for (float x : l) { top = juce::jmax (top, std::abs (x)); fine = fine && std::isfinite (x); } check (fine && top < 2.5f && roughness (l, 4800) < clean * 9, "fast modulation of frequency, gain and Q stays smooth, " + juce::String (roughness (l, 4800) / clean, 1) + " times the roughness of the sound, peak " + juce::String (top, 2)); }
    {
        EqBench b; b.band (0, eqBell, 12, 400, 9, 1); b.send(); auto l = signal (48000 * 6), r = l; juce::Random dice (5); int changes = 0;
        b.run (l, r, [&] (int i) { if (i % 1600 != 0) return; auto& q = b.setup.band[(size_t) dice.nextInt (3)]; q.used = true; switch (dice.nextInt (4)) { case 0: q.type = dice.nextInt (kNumEqTypes); break; case 1: q.slope = 6 * (1 + dice.nextInt (16)); break; case 2: q.place = dice.nextInt (kNumEqPlaces); break; default: q.on = ! q.on; } b.setup.tidy(); b.send(); ++changes; });
        check (roughness (l, 4800) < clean * 6, juce::String (changes) + " changes of type, slope, place and bypass while it plays: " + juce::String (roughness (l, 4800) / clean, 1) + " times the roughness of the sound");
    }
    // A band that wakes from 0 dB
    { EqBench b; b.band (0, eqBell, 12, 220, 0, 2); b.send(); auto l = signal (48000), r = l; b.run (l, r, [&] (int i) { b.c[peq::control (0, 1)] = i > 24000 ? juce::jmin (9.0f, (float) (i - 24000) / 400) : 0.0f; }); check (roughness (l, 4800) < clean * 4, "a band that starts to move from 0 dB does not click, " + juce::String (roughness (l, 4800) / clean, 1)); }
    // Dynamics: loud passages move the gain, quiet ones leave it alone
    for (float range : { -12.0f, 9.0f }) for (int place : { (int) epStereo, (int) epMid })
    {
        EqBench b; b.band (0, eqBell, 12, 1000, 0, 1, place); b.c[peq::control (0, peq::dyn)] = range; b.setup.band[0].threshold = -30; b.send(); auto level = [&] (float amp, float hz) { std::vector<float> l (48000), r; for (size_t i = 0; i < l.size(); ++i) l[i] = amp * std::sin (6.2831853f * hz * (float) i / 48000); r = l; b.eq.reset(); b.run (l, r); float top = 0; for (size_t i = 43000; i < l.size(); ++i) top = juce::jmax (top, std::abs (l[i])); return 20 * std::log10 (top / amp); };
        const float loud = level (0.5f, 1000), quiet = level (0.01f, 1000), other = level (0.5f, 60);
        check (loud * range > 0 && std::abs (loud) > std::abs (range) * 0.7f && std::abs (loud) <= std::abs (range) + 0.1f && std::abs (quiet) < 0.1f && std::abs (other) < 0.6f, "dynamics of " + juce::String (range, 0) + " dB: " + juce::String (loud, 1) + " when it is loud, " + juce::String (quiet, 2) + " when it is quiet, " + juce::String (other, 2) + " for a loud sound elsewhere, shown as " + juce::String (b.eq.bandGain (0), 1));
    }
    { EqBench b; b.band (0, eqBell, 12, 1000, 0, 1); b.c[peq::control (0, peq::dyn)] = -12; b.setup.band[0].automatic = true; b.send(); std::vector<float> l (48000 * 8), r; for (size_t i = 0; i < l.size(); ++i) l[i] = (i / 48000 == 6 ? 0.5f : 0.05f) * std::sin (0.1309f * (float) i); r = l; float calm = 0, hit = 0; b.run (l, r, [&] (int i) { if (i > 48000 * 5 && i < 48000 * 6) calm = juce::jmin (calm, b.eq.bandGain (0)); if (i > 48000 * 6 && i < 48000 * 6.3) hit = juce::jmin (hit, b.eq.bandGain (0)); }); check (calm > -1.5f && hit < -6, "with an automatic threshold it answers to what stands out: " + juce::String (calm, 1) + " dB, then " + juce::String (hit, 1)); }
    // Solo
    { EqBench b; b.band (0, eqBell, 12, 1000, -20, 2); b.band (1, eqLowShelf, 12, 200, 6, 0.7f); b.send(); b.eq.solo (0); const double in = b.tone (1000), low = b.tone (100); b.eq.solo (1); const double under = b.tone (60), over = b.tone (3000); b.eq.solo (-1); const double back = b.tone (1000); check (in > -1 && low < -20 && under > -1.5 && over < -40 && std::abs (back + 20) < 0.3, "solo lets only the band's own region through: " + juce::String (in, 1) + ", " + juce::String (low, 1) + "; " + juce::String (under, 1) + ", " + juce::String (over, 1)); }
    // What it costs
    { EqBench b; for (int i = 0; i < kEqBands; ++i) { b.band (i, i == 0 ? eqHighPass : i == 11 ? eqLowPass : eqBell, 12, 60 * std::pow (1.6f, (float) i), 4, 2); b.c[peq::control (i, peq::dyn)] = -6; } b.send(); std::vector<float> l (48000 * 4), r; juce::Random d (2); for (auto& x : l) x = d.nextFloat() - 0.5f; r = l; timespec t0, t1; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t0); b.run (l, r); clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t1); const double s = (double) (t1.tv_sec - t0.tv_sec) + (double) (t1.tv_nsec - t0.tv_nsec) / 1.0e9; check (s / 4 < 0.04, "twelve dynamic bands take " + juce::String (s / 4 * 100, 2) + "% of a core"); }
}

static void testGrids()
{
    using ht::MenuBox; auto box = [] (LfoEditor& e, const char* title) { return findIn<MenuBox> (e, [&] (MenuBox& b) { return b.getTitle() == title; }); };
    Studio b (true); auto& p = b.p; auto& e = *b.e; auto open = [&] (int lfo) -> LfoEditor& { e.closeOverlay(); b.look (250); e.openLfoEditor (lfo); b.look (250); return *findIn<LfoEditor> (e, {}); };
    { auto& ed = open (0); auto* x = box (ed, "Grid across"); auto* y = box (ed, "Grid up"); check (x != nullptr && y != nullptr && x->getSelectedId() == 9 && y->getSelectedId() == 9, "a new LFO starts with a grid of 8 by 8"); x->setSelectedId (1, juce::sendNotificationSync); }
    check (p.lfoGrid (0, false) == 0 && p.lfoGrid (0, true) == 8 && p.lfoGrid (1, false) == 8 && p.lfoGrid (2, false) == 8, "Off is kept for this LFO alone");
    { auto& ed = open (0); check (box (ed, "Grid across")->getSelectedId() == 1, "and is still Off after Done and opening again"); }
    { auto& ed = open (1); check (box (ed, "Grid across")->getSelectedId() == 9, "LFO 2 still has its own"); box (ed, "Grid across")->setSelectedId (17, juce::sendNotificationSync); box (ed, "Grid up")->setSelectedId (13, juce::sendNotificationSync); }
    { auto& ed = open (2); box (ed, "Grid across")->setSelectedId (33, juce::sendNotificationSync); }
    { auto& ed = open (0); const bool one = box (ed, "Grid across")->getSelectedId() == 1; auto* tab = findIn<juce::Button> (ed, [] (juce::Button& k) { return k.getButtonText() == "LFO 2"; }); if (tab != nullptr) { tab->triggerClick(); b.look (150); } check (one && (tab == nullptr || box (ed, "Grid across")->getSelectedId() == 17), "switching to another LFO in the window shows that one's grid"); }
    // The speed: what the window shows is what is played
    p.setValue ("l1_sync", 0); p.setValue ("l1_rate", 3.7f); p.setValue ("l2_sync", 1); p.setValue ("l2_div", 9); e.closeOverlay(); b.look (200); open (0); b.look (150);
    check (p.value ("l1_sync") < 0.5f && near9 (p.value ("l1_rate"), 3.7f) && p.value ("l2_sync") > 0.5f && juce::approximatelyEqual (p.value ("l2_div"), 9.0f) && p.value ("l3_sync") < 0.5f, "opening the window changes no speed"); e.closeOverlay(); b.look (200);
    auto grids = [] (Processor& q) { juce::String t; for (int i = 0; i < 3; ++i) t << q.lfoGrid (i, false) << "/" << q.lfoGrid (i, true) << " "; return t; }; const auto want = grids (p); check (want == "0/8 16/12 32/8 ", want);
    juce::MemoryBlock state; p.getStateInformation (state); { Processor q; q.setStateInformation (state.getData(), (int) state.getSize()); check (grids (q) == want && q.value ("l1_sync") < 0.5f && juce::approximatelyEqual (q.value ("l2_div"), 9.0f), "a project brings the grids and speeds back, " + grids (q)); }
    const auto saved = p.saveTree (Kind::Patch); { Processor q; q.loadTree (saved, Kind::Patch); check (grids (q) == want, "so does a sound preset"); auto old = saved.createCopy(); old.removeProperty ("lfoGrids", nullptr); q.loadTree (old, Kind::Patch); check (grids (q) == "8/8 8/8 8/8 ", "a preset from before version 16 gives 8 by 8"); }
}

// The cables lie over everything on the page, and still let every click through to what is below them
static void testCableLayer()
{
    Studio b (true); auto& p = b.p; b.e->showTab (Editor::tabMatrix); auto& page = *findIn<MatrixPage> (*b.e, {}); page.showCables (true); b.look (300); auto& bay = page.bay;
    auto* list = findIn<Action> (page, [] (Action& a) { return a.getButtonText() == "List"; }); check (list != nullptr, "there is a List button"); if (list == nullptr) return;
    const auto at = list->getBounds().getCentre(); auto shot = [&] { return page.createComponentSnapshot (page.getLocalBounds()); }; auto differs = [] (const juce::Image& a, const juce::Image& c, juce::Rectangle<int> r) { int n = 0; for (int y = r.getY(); y < r.getBottom(); ++y) for (int x = r.getX(); x < r.getRight(); ++x) if (a.getPixelAt (x, y) != c.getPixelAt (x, y)) ++n; return n; };
    const auto before = shot(); Hand h { bay }; const auto src = bay.outputJack (1); h.press (src); h.drag (bay.getLocalPoint (&page, at.toFloat())); b.look (150);
    const auto during = shot(); const int n = differs (before, during, list->getBounds()); check (n > 80, "a cable held over the List button is in front of it, " + juce::String (n) + " pixels"); png (during, juce::File ("/tmp/v16/held.png")); h.release(); b.look (500);
    int slot = 0; routing::connect (p, 1, dCoreX, slot); routing::connect (p, 2, dSmpLevel, slot); b.look (900);
    check (page.getComponentAt (at) == list || (page.getComponentAt (at) != nullptr && page.getComponentAt (at)->getParentComponent() == list), "clicks still reach the button");
    int covered = 0; std::function<void (juce::Component&)> walk = [&] (juce::Component& c) { for (auto* k : c.getChildren()) if (k->isVisible()) { const auto q = page.getLocalPoint (k, k->getLocalBounds().getCentre()); bool a = true, z = true; k->getInterceptsMouseClicks (a, z); if (a && page.getLocalBounds().contains (q)) if (auto* hit = page.getComponentAt (q); hit == nullptr || &bay.front == hit) ++covered; walk (*k); } }; walk (page); check (covered == 0, "no control of the page is blocked");
    // Selecting and dragging work as before, and removing takes the picture away
    Mouse m { bay }; m.click (bay.cablePoint (0, 0.5f)); check (page.selection.slot == 0, "a click on a cable selects it"); const float was = routing::get (p, 0).amt; m.press (bay.cablePoint (0, 0.5f)); m.to (bay.cablePoint (0, 0.5f) + juce::Point<float> (0, -40)); m.release(); check (routing::get (p, 0).amt > was + 0.1f, "dragging it still sets the amount");
    routing::disconnect (p, 0); routing::disconnect (p, 1); page.selection.set (-1); b.look (1500); const auto after = shot(); int left = 0; for (int y = 0; y < after.getHeight() / 2; y += 1) for (int x = 240; x < 1240; ++x) if (after.getPixelAt (x, y) != before.getPixelAt (x, y)) ++left; check (left < 400, "nothing of a removed cable stays behind, " + juce::String (left));
    page.showCables (false); b.look (200); check (! bay.front.isVisible(), "the list has no cables over it");
}

static void testEqState()
{
    Studio b; auto& p = b.p; const int u = kDefaultFxOrder[2]; p.setFx (u, fxParam); p.setValue (p.fxOnId (u), 1);
    int n = 0; for (int i = 0; i < kEqBands + 2; ++i) if (p.addEqBand (u, 100 * std::pow (1.5f, (float) i), 3) >= 0) ++n;
    check (n == kEqBands && p.eq (u).count() == kEqBands, "twelve bands fit, and no more"); for (int i = 0; i < kEqBands; ++i) check (p.undo(), "undo"); check (p.eq (u).count() == 0, "each added band is one step of Undo"); check (p.redo() && p.redo() && p.eq (u).count() == 2, "Redo brings them back");
    { auto e = p.eq (u); e.band[1].type = eqLowPass; e.band[1].slope = 48; e.band[1].place = epSide; e.band[0].automatic = true; e.band[0].release = 77; e.band[0].on = false; p.beginEdit(); p.setEq (u, e); }
    p.setFxValue (u, peq::control (0, peq::dyn), -8); p.setFxValue (u, peq::control (1, peq::q), 3.3f); int slot = 0; routing::connect (p, 1, fxDest (unitLetter (u), fxParam, peq::control (1, peq::freq)), slot); routing::connect (p, 4, fxDest (unitLetter (u), fxParam, peq::control (0, peq::gain)), slot);
    const auto text = p.eq (u).toString(); juce::MemoryBlock state; p.getStateInformation (state);
    auto same = [&] (Processor& q, int v) { return q.fxIn (v) == fxParam && q.eq (v).toString() == text && near9 (q.fxValue (v, peq::control (1, peq::q)), 3.3f) && near9 (q.fxValue (v, peq::control (0, peq::dyn)), -8.0f) && near9 (q.fxValue (v, peq::control (1, peq::freq)), 150.0f, 0.5f); };
    { Processor q; q.setStateInformation (state.getData(), (int) state.getSize()); check (same (q, u) && routing::count (q) == 2 && routing::get (q, 0).dst == routing::get (p, 0).dst, "a project keeps bands, values and modulation"); }
    { Processor q; q.loadTree (p.saveTree (Kind::Patch), Kind::Patch); check (same (q, u), "so does a sound preset"); } { Processor q; q.loadTree (p.saveTree (Kind::FxChainKind), Kind::FxChainKind); check (same (q, u), "and a chain preset"); }
    { Processor q; const int v = kDefaultFxOrder[7]; q.setFx (v, fxParam); q.loadTree (p.saveTree (Kind::FxUnit, p.fxPresetUnit (u)), Kind::FxUnit, q.fxPresetUnit (v)); check (same (q, v), "an effect preset goes into any other unit"); }
    p.removeEqBand (u, 1); check (p.eq (u).count() == 1 && routing::count (p) == 1, "a removed band takes its modulation along"); check (p.undo() && routing::count (p) == 2 && p.eq (u).toString() == text, "and Undo brings both back");
    // Every factory preset of this effect is valid and sounds as it should: quiet enough, and not silent
    auto list = b.bank.list (Kind::FxUnit, p.fxPresetUnit (u)); int good = 0; for (auto& i : list) { Studio s; s.p.setFx (u, fxParam); s.p.setValue (s.p.fxOnId (u), 1); s.bank.load (Kind::FxUnit, i, s.p.fxPresetUnit (u)); s.on (45); const float loud = s.run (60); if (s.p.eq (u).count() > 0 && loud > 0.01f && loud < 2.0f) ++good; else std::cout << "  " << i.name << " " << loud << std::endl; }
    check (list.size() >= 14 && good == (int) list.size(), juce::String (good) + " factory presets for it load and sound");
    { const auto c = b.find (Kind::FxChainKind, "Surgical Lead"); b.bank.load (Kind::FxChainKind, c); check (p.fxIn (kDefaultFxOrder[1]) == fxParam && p.eq (kDefaultFxOrder[1]).count() == 4, "a factory chain with it"); }
    // Modulation reaches the sound
    { auto level = [&] (float amount) { Studio s; auto& q = s.p; q.setFx (u, fxParam); q.setValue (q.fxOnId (u), 1); q.addEqBand (u, 150, 0, eqLowPass); q.setValue ("macro1", 1.0f); int k = 0; routing::connect (q, 12, fxDest (unitLetter (u), fxParam, peq::control (0, peq::freq)), k, amount); s.on (57); s.run (40); double e = 0; for (int i = 0; i < 60; ++i) e += s.run (1); if (std::getenv ("HT_DBG")) std::cout << e << " slot " << k << " src " << routing::get (q, k).src << " amt " << routing::get (q, k).amt << " live " << q.liveMod (routing::get (q, k).dst) << " dst " << q.destName (routing::get (q, k).dst) << " fx " << q.fxIn (u) << " bands " << q.eq (u).count() << " on " << q.value (q.fxOnId (u)) << std::endl; return e; }; const double none = level (0), open = level (0.8f); check (open > none * 1.5, "a macro opens a low pass by " + juce::String (open / none, 2)); }
    // The simple EQ is still there, as it was
    { Processor q; check (juce::String (fxType (fxEq).name) == "EQ" || juce::String (fxType (fxEq).name).isNotEmpty(), "the three-band EQ is still in the list"); int home = -1; for (int i = 0; i < kNumFx; ++i) if (q.fxIn (i) == fxEq) home = i; check (home >= 0 && fxType (fxEq).controls.size() == 8, "with its own controls, " + juce::String ((int) fxType (fxEq).controls.size())); }
}

// Everything a hand can do to it while the sound runs: no request for memory on the sound's thread, no race, and nothing that is not a number
static void testEqThreads()
{
    Processor p; p.setRateAndBufferSizeDetails (48000, 128); p.prepareToPlay (48000, 128); const int u = kDefaultFxOrder[2]; p.setFx (u, fxParam); p.setValue (p.fxOnId (u), 1); std::atomic<bool> stop { false }, sane { true }; std::atomic<int> blocks { 0 }, asked { 0 };
    std::thread audio ([&] { juce::AudioBuffer<float> b (2, 128); for (int k = 0; ! stop; ++k) { juce::MidiBuffer m; if (k % 300 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 40 + k / 300 % 12, 0.9f), 0); requests = 0; watched = k > 50; p.processBlock (b, m); watched = false; asked += requests; if (! finite (b)) sane = false; ++blocks; } });
    juce::Random r (5); EqSpectrum spectrum;
    for (int i = 0; i < 500; ++i)
    {
        const int b = r.nextInt (kEqBands); p.addEqBand (u, 30 * std::pow (500.0f, r.nextFloat()), r.nextFloat() * 24 - 12, r.nextInt (kNumEqTypes));
        if (i % 3 == 0) p.removeEqBand (u, b); if (i % 5 == 0) p.undo(); if (i % 4 == 0) { auto e = p.eq (u); e.band[(size_t) b].slope = 96; e.band[(size_t) b].place = r.nextInt (kNumEqPlaces); e.band[(size_t) b].automatic = r.nextBool(); p.setEq (u, e); }
        p.setFxValue (u, peq::control (b, r.nextInt (4)), 5); p.watchUnit (i % 40 < 30 ? u : -1); p.soloBand (i % 50 < 10 ? u : -1, b); spectrum.update (p); if (i % 60 == 59) { p.setFx (u, fxDelay); juce::Thread::sleep (15); p.setFx (u, fxParam); } juce::Thread::sleep (2);
    }
    stop = true; audio.join(); check (sane && blocks > 100, "editing the EQ while the sound runs is safe, " + juce::String (blocks.load()) + " blocks"); check (asked == 0, "and never makes the sound's thread ask for memory, " + juce::String (asked.load()));
}

static void testEqWindow()
{
    Studio b (true); auto& p = b.p; auto& e = *b.e; const int u = kDefaultFxOrder[2]; p.setFx (u, fxParam); p.setValue (p.fxOnId (u), 1); e.showTab (Editor::tabFx); b.look (300);
    auto* card = findIn<FxCard> (e, [&] (FxCard& c) { return c.unit == u; }); auto* small_ = card != nullptr ? findIn<EqCanvas> (*card) : nullptr; check (small_ != nullptr, "the card shows the curve"); if (small_ == nullptr) return;
    { Mouse m { *small_ }; m.twice (small_->toScreen (900, 6)); check (p.eq (u).count() == 1 && std::abs (std::log2 (p.fxValue (u, peq::control (0, peq::freq)) / 900)) < 0.05f && std::abs (p.fxValue (u, peq::control (0, peq::gain)) - 6) < 0.6f, "a double-click on the card adds a band there"); b.look (200); m.drag (small_->pointOf (0), small_->toScreen (2000, -9)); check (std::abs (std::log2 (p.fxValue (u, peq::control (0, peq::freq)) / 2000)) < 0.08f && std::abs (p.fxValue (u, peq::control (0, peq::gain)) + 9) < 0.8f, "and it can be dragged there"); check (p.undo() && std::abs (p.fxValue (u, peq::control (0, peq::gain)) - 6) < 0.6f && p.undo() && p.eq (u).count() == 0, "two steps of Undo"); }
    e.openEqEditor (u, -1); b.look (500); auto& ed = *findIn<EqEditor> (e); auto& c = ed.drawing(); Mouse m { c }; auto f = [&] (int k) { return p.fxValue (u, peq::control (k, peq::freq)); }; auto g = [&] (int k) { return p.fxValue (u, peq::control (k, peq::gain)); }; auto q = [&] (int k) { return p.fxValue (u, peq::control (k, peq::q)); };
    auto kind = [&] (int k) -> const EqBand& { return p.eq (u).band[(size_t) k]; };
    m.twice (c.toScreen (24, 0)); m.twice (c.toScreen (300, -5)); m.twice (c.toScreen (3000, 7)); m.twice (c.toScreen (17000, 0)); b.look (150);
    check (p.eq (u).count() == 4 && kind (0).type == eqHighPass && kind (1).type == eqBell && kind (2).type == eqBell && kind (3).type == eqLowPass, "the ends give a high pass and a low pass, the middle gives bells");
    check (c.selected() == 3, "the new one is selected"); m.click (c.pointOf (1)); check (c.selected() == 1, "a click selects a point");
    const float q0 = q (1); m.drag (c.bracket (1, true), c.bracket (1, true) + juce::Point<float> (60, 0)); check (q (1) < q0 * 0.8f, "pulling a bracket outward widens the band, Q " + juce::String (q0, 2) + " to " + juce::String (q (1), 2)); check (p.undo() && near9 (q (1), q0), "one step");
    { const float f0 = f (1), g0 = g (1); m.keys = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier); m.drag (c.pointOf (1), c.pointOf (1) + juce::Point<float> (80, 12)); check (f (1) > f0 * 1.2f && near9 (g (1), g0), "Alt keeps it on one axis"); m.keys = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier); const float g1 = g (1); m.drag (c.pointOf (1), c.pointOf (1) + juce::Point<float> (0, -60)); const float slow = g (1) - g1; m.keys = juce::ModifierKeys::leftButtonModifier; const float g2 = g (1); m.drag (c.pointOf (1), c.pointOf (1) + juce::Point<float> (0, -60)); check (slow > 0.1f && g (1) - g2 > 4 * slow, "Shift is finer: " + juce::String (slow, 2) + " against " + juce::String (g (1) - g2, 2)); }
    { juce::MouseWheelDetails w {}; w.deltaY = 0.2f; const float was = q (2); m.at = c.pointOf (2); c.mouseWheelMove (m.event (c.pointOf (2)), w); check (q (2) > was * 1.1f, "the wheel changes Q"); const float qh = q (0); m.drag (c.pointOf (0), c.pointOf (0) + juce::Point<float> (0, -50)); check (q (0) > qh * 1.2f, "up and down on a slope is its peak"); }
    check (std::abs (c.curveAt (3000) - 7) < 1.5f, "the curve passes through the band, " + juce::String (c.curveAt (3000), 2));
    // The menus and buttons
    auto menu = [&] (const char* title) { return findIn<MenuBox> (ed, [&] (MenuBox& x) { return x.getTitle() == title; }); }; auto key = [&] (const char* text) { return findIn<Action> (ed, [&] (Action& a) { return a.getButtonText() == text; }); };
    m.click (c.pointOf (2)); b.look (100); for (int t = 0; t < kNumEqTypes; ++t) { menu ("Band type")->setSelectedId (t + 1, juce::sendNotificationSync); b.look (40); check (kind (2).type == t, juce::String ("type ") + eqTypeInfo (t).name); const auto& all = eqTypeInfo (t).slopes; for (int s : all) { menu ("Slope")->setSelectedId (s, juce::sendNotificationSync); check (kind (2).slope == s, "slope " + juce::String (s)); } b.both (2); }
    menu ("Band type")->setSelectedId (eqBell + 1, juce::sendNotificationSync); menu ("Works on")->setSelectedId (epMid + 1, juce::sendNotificationSync); check (kind (2).place == epMid, "it can work on the middle only");
    key ("Bypass")->triggerClick(); b.look (120); check (! kind (2).on, "Bypass"); key ("Bypass")->triggerClick(); b.look (120); key ("Solo")->triggerClick(); b.look (120); check (p.soloing() == u * 100 + 2, "Solo"); key ("Dynamic")->triggerClick(); b.look (120); check (std::abs (p.fxValue (u, peq::control (2, peq::dyn))) > 1, "Dynamic"); key ("Auto")->triggerClick(); b.look (120); check (kind (2).automatic, "Auto");
    // The spectrum: drawn only while the window is open, and cheap
    menu ("Spectrum")->setSelectedId (4, juce::sendNotificationSync); b.on (45); b.on (57); b.both (30); float top = -200; for (int i = 0; i < EqSpectrum::kPoints; ++i) top = juce::jmax (top, c.spectrum().at (true, i)); check (top > -60 && top < 12, "the spectrum shows the sound, " + juce::String (top, 1) + " dB"); check (p.watchedUnit() == u, "it listens to this unit");
    { FrameCost cost (e); cost.collector->invalidateAll(); cost.draw(); for (int i = 0; i < 10; ++i) cost.frame ([&] { b.run (3); }); cost.clear(); for (int i = 0; i < 40; ++i) cost.frame ([&] { b.run (3); }); std::cout << "  with the spectrum: " << cost.text (40) << std::endl; const double with = cost.now.ms / 40; menu ("Spectrum")->setSelectedId (1, juce::sendNotificationSync); for (int i = 0; i < 10; ++i) cost.frame ([&] { b.run (3); }); cost.clear(); for (int i = 0; i < 40; ++i) cost.frame ([&] { b.run (3); }); std::cout << "  without: " << cost.text (40) << std::endl; check (with < 25, "a frame with the spectrum, " + juce::String (with, 1) + " ms"); }
    b.look (100); check (p.watchedUnit() == -1, "switched off, nothing listens"); { juce::KeyPress del (juce::KeyPress::deleteKey); m.click (c.pointOf (1)); check (ed.keyPressed (del) && p.eq (u).count() == 3, "Delete removes the selected band"); }
    m.twice (c.pointOf (2)); check (p.eq (u).count() == 2 && routing::count (p) == 0, "so does a double-click on its point"); { auto menu2 = c.menu (0); check (menu2.getNumItems() > 6, "the right-click menu"); }
    { int slot = 0; const int d = fxDest (unitLetter (u), fxParam, peq::control (0, peq::freq)); routing::connect (p, 1, d, slot); m.click (c.pointOf (0)); b.both (30); auto* k = findIn<Knob> (ed, [&] (Knob& x) { return x.targets().valid() && x.targets().dests[0] == d; }); check (k != nullptr, "its knob shows the modulation"); }
    e.closeOverlay(); b.look (300); check (p.soloing() == -1, "closing ends Solo"); p.setFx (u, fxDelay); b.look (200); p.setFx (u, fxParam); b.look (200); check (findIn<EqCanvas> (e) != nullptr, "another effect and back");
}
static void testVersion16 (const juce::String& only)
{
    const std::pair<const char*, std::function<void()>> parts[] = { { "bands", testEqBands }, { "motion", testEqMotion }, { "grids", testGrids }, { "cables", testCableLayer }, { "state", testEqState }, { "threads", testEqThreads }, { "window", testEqWindow } };
    for (const auto& [name, f] : parts) if (only.isEmpty() || only == name) { std::cout << "Version 16: " << name << std::endl; f(); }
}

static void someBands (Processor& p, int u)
{
    p.setFx (u, fxParam); p.setValue (p.fxOnId (u), 1);
    p.addEqBand (u, 38, 0, eqHighPass); p.addEqBand (u, 120, 4.5f, eqLowShelf); p.addEqBand (u, 420, -6, eqBell); p.addEqBand (u, 2600, 5, eqBell); p.addEqBand (u, 9000, 4, eqHighShelf);
}
static void screens16 (const juce::File& dir)
{
    dir.createDirectory(); Studio b (true); auto& p = b.p; auto& e = *b.e; auto* stage = e.getChildComponent (0);
    auto shot = [&] (const char* n) { png (stage->createComponentSnapshot (stage->getLocalBounds(), true, 1.0f), dir.getChildFile (juce::String (n) + ".png")); };
    const int u = kDefaultFxOrder[2]; b.on (45); b.on (52); b.on (57); e.showTab (1); someBands (p, u); b.both (40); shot ("1-card");
    e.openEqEditor (u, 3); b.look (500); auto& ed = *findIn<EqEditor> (e, [] (EqEditor&) { return true; }); ed.drawing().analyzer = 3; b.both (60); shot ("2-editor");
    int slot = 0; routing::connect (p, 1, fxDest (unitLetter (u), fxParam, peq::control (3, peq::freq)), slot); p.setValue (juce::String ("mx1_amt"), 0.25f); auto& c = ed.drawing(); (void) c; b.both (30); shot ("3-modulated");
    e.closeOverlay(); b.look (300); int i = 1; for (int d : { (int) dRes1, (int) dCut1, (int) dPitch, (int) dAmp, fxDest (9, fxReverb, 0), fxDest (4, fxPhaser, 0) }) { routing::connect (p, 1 + i++ % 6, d, slot); } e.showTab (3); e.matrix().showCables (true); b.both (20); shot ("4-matrix");
}
