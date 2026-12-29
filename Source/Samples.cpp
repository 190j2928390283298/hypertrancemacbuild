#include "Samples.h"

namespace ht::samples
{
namespace
{
    constexpr juce::int64 kMostFrames = 48000 * 60 * 6;    // six minutes
    juce::AudioFormatManager& formats() { static struct M : juce::AudioFormatManager { M() { registerBasicFormats(); } } m; return m; }

    // Packing takes a moment, and hosts ask for the project's state often, so the result is kept as long as the sample lives.
    struct Packed { std::weak_ptr<const SampleData> owner; juce::String text; float scale = 1; };
    std::map<const SampleData*, Packed>& packed() { static std::map<const SampleData*, Packed> m; return m; }
    juce::CriticalSection& packLock() { static juce::CriticalSection c; return c; }

    Packed pack (const SampleData::Ptr& s)
    {
        const juce::ScopedLock held (packLock()); auto& all = packed();
        for (auto it = all.begin(); it != all.end();) it = it->second.owner.expired() ? all.erase (it) : std::next (it);
        if (const auto it = all.find (s.get()); it != all.end()) return it->second;
        Packed out; out.owner = s; juce::AudioBuffer<float> b (s->channels, s->frames);
        for (int c = 0; c < s->channels; ++c) b.copyFrom (c, 0, s->data (c, 0), s->frames);
        out.scale = juce::jmax (1.0f, b.getMagnitude (0, s->frames)); if (out.scale > 1) b.applyGain (1 / out.scale);
        juce::MemoryBlock block;
        {
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream> (block, false); juce::FlacAudioFormat flac;
            if (auto w = flac.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (44100).withNumChannels (s->channels).withBitsPerSample (s->bits).withQualityOptionIndex (5))) w->writeFromAudioSampleBuffer (b, 0, s->frames);
        }
        out.text = juce::Base64::toBase64 (block.getData(), block.getSize()); return all[s.get()] = out;
    }
    SampleData::Ptr unpack (const juce::ValueTree& t)
    {
        juce::MemoryOutputStream raw; if (! juce::Base64::convertFromBase64 (raw, t["data"].toString()) || raw.getDataSize() < 32) return {};
        juce::FlacAudioFormat flac; std::unique_ptr<juce::AudioFormatReader> r (flac.createReaderFor (new juce::MemoryInputStream (raw.getMemoryBlock(), true), true));
        if (r == nullptr || r->lengthInSamples < 1 || r->lengthInSamples > kMostFrames) return {};
        juce::AudioBuffer<float> b ((int) juce::jlimit (1u, 2u, r->numChannels), (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true); b.applyGain ((float) t.getProperty ("scale", 1.0f));
        return SampleData::create (b, (double) t.getProperty ("rate", 44100.0), t["name"].toString(), t["path"].toString(), (int) t.getProperty ("bits", 16));
    }
    juce::Result readSfz (const juce::File&, std::vector<Zone>&, juce::StringArray& problems);
}

juce::String wildcard() { return formats().getWildcardForAllFormats(); }
bool readable (const juce::File& f) { return f.isDirectory() || f.hasFileExtension ("sfz") || formats().findFormatForFileExtension (f.getFileExtension()) != nullptr; }

// "Pad_F#2_loud" gives 42. Middle C is C4, as on the plugin's keyboard. A bare number counts only as "note 60" or "60" between separators.
int noteFromName (const juce::String& name)
{
    const auto s = name.toUpperCase(); const int n = s.length(); auto letter = [&s, n] (int i) { return i >= 0 && i < n && juce::CharacterFunctions::isLetter (s[i]); }; auto digit = [&s, n] (int i) { return i >= 0 && i < n && juce::CharacterFunctions::isDigit (s[i]); };
    for (int i = n; --i >= 0;)
    {
        if (s[i] < 'A' || s[i] > 'G' || letter (i - 1)) continue;
        static constexpr int steps[] = { 9, 11, 0, 2, 4, 5, 7 }; int note = steps[s[i] - 'A'], k = i + 1;
        if (k < n && (s[k] == '#' || (s[k] == 'S' && (digit (k + 1) || (k + 1 < n && s[k + 1] == '-'))))) { ++note; ++k; } else if (k < n && s[k] == 'B' && (digit (k + 1) || (k + 1 < n && s[k + 1] == '-'))) { --note; ++k; }
        bool minus = false; if (k + 1 < n && s[k] == '-' && digit (k + 1) && ! digit (k + 2)) { minus = true; ++k; }
        if (! digit (k) || digit (k + 1)) continue;
        const int octave = minus ? -(s[k] - '0') : s[k] - '0', out = (octave + 1) * 12 + note; if (out >= 0 && out < 128 && octave <= 9) return out;
    }
    for (const auto& t : juce::StringArray::fromTokens (s, "_- .()", {})) if (t.length() >= 2 && t.length() <= 3 && t.containsOnly ("0123456789")) if (const int v = t.getIntValue(); v >= 21 && v <= 108) return v;
    return -1;
}

juce::Result read (const juce::File& file, Zone& z)
{
    std::unique_ptr<juce::AudioFormatReader> r (formats().createReaderFor (file));
    if (r == nullptr) return juce::Result::fail (file.getFileName() + " could not be read. Use WAV, AIFF, FLAC, OGG or MP3.");
    if (r->lengthInSamples < 32) return juce::Result::fail (file.getFileName() + " is too short.");
    const int frames = (int) juce::jmin (r->lengthInSamples, kMostFrames);
    juce::AudioBuffer<float> b ((int) juce::jlimit (1u, 2u, r->numChannels), frames);
    if (! r->read (&b, 0, frames, 0, true, true)) return juce::Result::fail (file.getFileName() + " could not be read to its end.");
    for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < frames; ++i) if (! std::isfinite (b.getSample (c, i))) b.setSample (c, i, 0);
    z.name = file.getFileNameWithoutExtension(); z.path = file.getFullPathName();
    z.sample = SampleData::create (b, r->sampleRate, z.name, z.path, (int) r->bitsPerSample);

    const auto& m = r->metadataValues; const int named = noteFromName (z.name);
    if (named >= 0) z.root = named;
    else if (const int root = m.getValue ("MidiUnityNote", "").getIntValue(); m.containsKey ("MidiUnityNote") && root > 0 && root < 128) z.root = root;
    if (m.getValue ("NumSampleLoops", "0").getIntValue() > 0)
    {
        const double a = m.getValue ("Loop0Start", "0").getDoubleValue(), e = m.getValue ("Loop0End", "0").getDoubleValue() + 1;
        if (a >= 0 && e > a + 16 && e <= frames) { z.own = true; z.loopA = (float) (a / frames); z.loopB = (float) (e / frames); }
    }
    return juce::Result::ok();
}

void spread (std::vector<Zone>& zones)
{
    std::map<int, std::vector<Zone*>> byRoot; for (auto& z : zones) byRoot[z.root].push_back (&z);
    int from = 0;
    for (auto it = byRoot.begin(); it != byRoot.end(); ++it)
    {
        const auto after = std::next (it); const int to = after == byRoot.end() ? 127 : (it->first + after->first) / 2; const int layers = (int) it->second.size();
        for (int k = 0; k < layers; ++k) { auto& z = *it->second[(size_t) k]; z.lo = from; z.hi = to; z.velLo = k == 0 ? 1 : 127 * k / layers + 1; z.velHi = 127 * (k + 1) / layers; }
        from = to + 1;
    }
}

juce::Result read (const juce::StringArray& paths, std::vector<Zone>& out, juce::StringArray& problems)
{
    juce::Array<juce::File> files; std::vector<Zone> ready, fresh;
    for (const auto& p : paths)
    {
        const juce::File f (p);
        if (f.isDirectory()) { for (const auto& e : juce::RangedDirectoryIterator (f, false, "*", juce::File::findFiles)) if (! e.getFile().hasFileExtension ("sfz") && readable (e.getFile())) files.add (e.getFile()); }
        else if (f.hasFileExtension ("sfz")) { if (const auto r = readSfz (f, ready, problems); r.failed()) problems.add (r.getErrorMessage()); }
        else files.add (f);
    }
    struct Natural { static int compareElements (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()); } } order; files.sort (order);
    if (files.size() > 512) { problems.add ("Only the first 512 files were loaded."); files.removeRange (512, files.size()); }
    bool roots = files.size() > 1; juce::int64 room = 1200LL * 1024 * 1024;
    for (const auto& f : files)
    {
        Zone z; if (const auto r = read (f, z); r.failed()) { problems.add (r.getErrorMessage()); continue; }
        room -= (juce::int64) z.sample->bytes(); if (room < 0) { problems.add ("The samples are too large to load all of them."); break; }
        roots = roots && noteFromName (z.name) >= 0; fresh.push_back (std::move (z));
    }
    if (fresh.size() > 1)
    {
        if (roots) spread (fresh);
        else { int key = 48; for (auto& z : fresh) { z.root = z.lo = z.hi = juce::jmin (127, key++); } }          // a kit
    }
    for (auto& z : ready) out.push_back (std::move (z));
    for (auto& z : fresh) out.push_back (std::move (z));
    return out.empty() ? juce::Result::fail (problems.isEmpty() ? juce::String ("There is nothing to load there.") : problems[0]) : juce::Result::ok();
}

namespace
{
    // The parts of SFZ that describe a mapping: where each sample lies, its tuning, volume and loop.
    juce::Result readSfz (const juce::File& file, std::vector<Zone>& out, juce::StringArray& problems)
    {
        juce::StringPairArray control, global, group, region; juce::StringPairArray* now = &global; std::map<juce::String, Zone> known; int count = 0;
        auto note = [] (const juce::String& v) { return v.isNotEmpty() && juce::CharacterFunctions::isLetter (v[0]) ? noteFromName (v) : v.getIntValue(); };
        auto finish = [&]
        {
            if (now != &region) return;
            juce::StringPairArray a; for (auto* s : { &global, &group, &region }) for (const auto& k : s->getAllKeys()) a.set (k, (*s)[k]);
            const auto name = control["default_path"] + a["sample"]; if (a["sample"].isEmpty() || a["sample"].startsWithChar ('*') || a["trigger"] == "release" || ++count > 512) return;
            const auto from = file.getParentDirectory().getChildFile (name.replaceCharacter ('\\', '/')); auto it = known.find (from.getFullPathName());
            if (it == known.end()) { Zone z; if (const auto r = read (from, z); r.failed()) { problems.add (r.getErrorMessage()); return; } it = known.emplace (from.getFullPathName(), z).first; }
            auto z = it->second; const double frames = z.sample->frames; auto has = [&a] (const char* k) { return a.containsKey (k); };
            if (has ("key")) z.lo = z.hi = z.root = note (a["key"]);
            if (has ("lokey")) z.lo = note (a["lokey"]);
            if (has ("hikey")) z.hi = note (a["hikey"]);
            if (has ("pitch_keycenter")) z.root = note (a["pitch_keycenter"]);
            if (has ("lovel")) z.velLo = a["lovel"].getIntValue();
            if (has ("hivel")) z.velHi = a["hivel"].getIntValue();
            z.tune = (float) (a["tune"].getDoubleValue() + 100 * a["transpose"].getDoubleValue()); z.gain = a["volume"].getFloatValue(); z.pan = a["pan"].getFloatValue() / 100;
            if (has ("offset") || has ("end") || has ("loop_start") || has ("loop_end")) z.own = true;
            if (has ("offset")) z.start = (float) (a["offset"].getDoubleValue() / frames);
            if (has ("end") && a["end"].getDoubleValue() > 0) z.end = (float) ((a["end"].getDoubleValue() + 1) / frames);
            if (has ("loop_start")) z.loopA = (float) (a["loop_start"].getDoubleValue() / frames);
            if (has ("loop_end")) z.loopB = (float) ((a["loop_end"].getDoubleValue() + 1) / frames);
            z.lo = juce::jlimit (0, 127, z.lo); z.hi = juce::jlimit (z.lo, 127, z.hi); z.root = juce::jlimit (0, 127, z.root); z.velLo = juce::jlimit (1, 127, z.velLo); z.velHi = juce::jlimit (z.velLo, 127, z.velHi);
            for (float* v : { &z.start, &z.end, &z.loopA, &z.loopB }) *v = juce::jlimit (0.0f, 1.0f, *v);
            out.push_back (std::move (z));
        };
        for (auto line : juce::StringArray::fromLines (file.loadFileAsString()))
        {
            line = line.upToFirstOccurrenceOf ("//", false, false).trim();
            while (line.isNotEmpty())
            {
                if (line.startsWithChar ('<'))
                {
                    const auto head = line.fromFirstOccurrenceOf ("<", false, false).upToFirstOccurrenceOf (">", false, false).trim(); finish();
                    if (head == "region") { region.clear(); now = &region; } else if (head == "group") { group.clear(); now = &group; } else if (head == "global" || head == "master") { global.clear(); group.clear(); now = &global; } else if (head == "control") now = &control; else now = nullptr;
                    static juce::StringPairArray ignored; if (now == nullptr) { ignored.clear(); now = &ignored; }
                    line = line.fromFirstOccurrenceOf (">", false, false).trimStart(); continue;
                }
                const int eq = line.indexOfChar ('='); if (eq < 0) break;
                const auto key = line.substring (0, eq).trim(); auto rest = line.substring (eq + 1); int stop = rest.length();         // a value runs to the next "word=" so that file names may contain spaces
                for (int i = 0; i < rest.length(); ++i) if (rest[i] == ' ' || rest[i] == '\t' || rest[i] == '<')
                {
                    if (rest[i] == '<') { stop = i; break; }
                    int k = i + 1; while (k < rest.length() && (juce::CharacterFunctions::isLetterOrDigit (rest[k]) || rest[k] == '_')) ++k;
                    if ((k < rest.length() && rest[k] == '=' && k > i + 1) || (i + 1 < rest.length() && rest[i + 1] == '<')) { stop = i; break; }
                }
                now->set (key, rest.substring (0, stop).trim()); line = rest.substring (stop).trimStart();
            }
        }
        finish(); return juce::Result::ok();
    }
}

// ----------------------------------------------------------------- Projects
juce::ValueTree toTree (const SampleSet& set, juce::int64 limit, int* linked)
{
    juce::ValueTree t ("Samples"); if (linked != nullptr) *linked = 0;
    if (set.builtin.isNotEmpty()) { t.setProperty ("builtin", set.builtin, nullptr); return t; }
    t.setProperty ("name", set.name, nullptr); std::map<const SampleData*, int> ids; juce::int64 used = 0;
    for (const auto& z : set.zones)
    {
        juce::ValueTree q ("Zone"); q.setProperty ("name", z.name, nullptr); q.setProperty ("path", z.path, nullptr);
        q.setProperty ("keys", juce::String (z.lo) + " " + juce::String (z.hi) + " " + juce::String (z.root) + " " + juce::String (z.velLo) + " " + juce::String (z.velHi), nullptr);
        q.setProperty ("mix", juce::String (z.gain, 3) + " " + juce::String (z.tune, 3) + " " + juce::String (z.pan, 4), nullptr);
        q.setProperty ("part", juce::String (z.own ? 1 : 0) + " " + juce::String (z.start, 7) + " " + juce::String (z.end, 7) + " " + juce::String (z.loopA, 7) + " " + juce::String (z.loopB, 7), nullptr);
        if (z.sample != nullptr)
        {
            auto it = ids.find (z.sample.get());
            if (it == ids.end())
            {
                const auto p = pack (z.sample); const bool file = juce::File::isAbsolutePath (z.sample->path) && juce::File (z.sample->path).existsAsFile();
                if (used + p.text.length() * 3 / 4 > limit && file) { if (linked != nullptr) ++*linked; it = ids.emplace (z.sample.get(), -1).first; }
                else
                {
                    used += p.text.length() * 3 / 4; it = ids.emplace (z.sample.get(), (int) ids.size()).first;
                    juce::ValueTree a ("Audio"); a.setProperty ("id", it->second, nullptr); a.setProperty ("name", z.sample->name, nullptr); a.setProperty ("path", z.sample->path, nullptr); a.setProperty ("rate", z.sample->rate, nullptr); a.setProperty ("bits", z.sample->bits, nullptr); a.setProperty ("scale", p.scale, nullptr); a.setProperty ("data", p.text, nullptr); t.appendChild (a, nullptr);
                }
            }
            q.setProperty ("audio", it->second, nullptr);
        }
        t.appendChild (q, nullptr);
    }
    return t;
}
SampleSet::Ptr fromTree (const juce::ValueTree& t)
{
    if (const auto b = t["builtin"].toString(); b.isNotEmpty()) return builtin (b);
    auto set = std::make_shared<SampleSet>(); set->name = t["name"].toString(); std::map<int, SampleData::Ptr> audio; std::map<juce::String, SampleData::Ptr> files;
    for (const auto& c : t) if (c.hasType ("Audio")) audio[(int) c["id"]] = unpack (c);
    for (const auto& c : t)
    {
        if (! c.hasType ("Zone") || set->zones.size() >= 1024) continue;
        Zone z; z.name = c["name"].toString(); z.path = c["path"].toString(); auto cells = [&c] (const char* k) { return juce::StringArray::fromTokens (c[k].toString(), " ", {}); };
        const auto k = cells ("keys"), m = cells ("mix"), p = cells ("part");
        if (k.size() == 5) { z.lo = juce::jlimit (0, 127, k[0].getIntValue()); z.hi = juce::jlimit (z.lo, 127, k[1].getIntValue()); z.root = juce::jlimit (0, 127, k[2].getIntValue()); z.velLo = juce::jlimit (1, 127, k[3].getIntValue()); z.velHi = juce::jlimit (z.velLo, 127, k[4].getIntValue()); }
        if (m.size() == 3) { z.gain = juce::jlimit (-60.0f, 24.0f, m[0].getFloatValue()); z.tune = juce::jlimit (-2400.0f, 2400.0f, m[1].getFloatValue()); z.pan = juce::jlimit (-1.0f, 1.0f, m[2].getFloatValue()); }
        if (p.size() == 5) { z.own = p[0].getIntValue() != 0; float* v[] = { &z.start, &z.end, &z.loopA, &z.loopB }; for (int i = 0; i < 4; ++i) *v[i] = juce::jlimit (0.0f, 1.0f, p[i + 1].getFloatValue()); }
        if (const auto it = audio.find ((int) c.getProperty ("audio", -2)); it != audio.end()) z.sample = it->second;
        if (z.sample == nullptr && juce::File::isAbsolutePath (z.path))
        {
            auto& known = files[z.path]; if (known == nullptr) { Zone file; if (read (juce::File (z.path), file).wasOk()) known = file.sample; }
            z.sample = known;
        }
        set->zones.push_back (std::move (z));
    }
    return set->zones.empty() ? SampleSet::Ptr() : set;
}

// ------------------------------------------------------- Made by the synth
namespace
{
    constexpr double kRate = 44100, kTau = juce::MathConstants<double>::twoPi;
    juce::AudioBuffer<float> blank (double seconds) { juce::AudioBuffer<float> b (2, (int) (seconds * kRate)); b.clear(); return b; }
    void level (juce::AudioBuffer<float>& b, float peak) { const float m = b.getMagnitude (0, b.getNumSamples()); if (m > 0) b.applyGain (peak / m); }
    struct Band { double f, q; double a1 = 0, a2 = 0, b0 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0; void set (double hz, double width) { const double w = kTau * hz / kRate, al = std::sin (w) * width / (2 * hz) * 1.0, a0 = 1 + al; b0 = al / a0; a1 = -2 * std::cos (w) / a0; a2 = (1 - al) / a0; } double run (double x) { const double y = b0 * (x - x2) - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; } };

    // One cycle of a bright wave, for reading at any pitch below `top` Hz without folding
    std::vector<float> cycle (int harmonics, const std::function<double (int)>& amp)
    {
        std::vector<float> t (4097); for (int i = 0; i <= 4096; ++i) { double x = 0; for (int h = 1; h <= harmonics; ++h) x += amp (h) * std::sin (kTau * h * i / 4096); t[(size_t) i] = (float) x; } return t;
    }
    inline double readCycle (const std::vector<float>& t, double phase) { const double x = (phase - std::floor (phase)) * 4096; const auto i = (size_t) x; return t[i] + (x - (double) i) * (t[i + 1] - t[i]); }

    // Voices with formants. `vowel` gives three frequencies for a time 0..1.
    juce::AudioBuffer<float> sung (double hz, double seconds, int singers, bool held, const std::function<std::array<double, 3> (double)>& vowel, int seed)
    {
        auto b = blank (seconds); juce::Random r (seed); const int n = b.getNumSamples(); const auto wave = cycle (juce::jlimit (4, 32, (int) (9000 / hz)), [] (int h) { return 1.0 / h; });
        for (int s = 0; s < singers; ++s)
        {
            Band band[3]; double phase = r.nextDouble(), low = 0; const double cents = singers > 1 ? (r.nextDouble() - 0.5) * 26 : 0, rate = 4.6 + r.nextDouble() * 1.4, start = r.nextDouble() * 6, pan = singers > 1 ? (double) s / (singers - 1) : 0.5; const float left = (float) std::cos (pan * 1.5708), right = (float) std::sin (pan * 1.5708);
            for (int i = 0; i < n; ++i)
            {
                const double t = i / kRate, u = t / seconds; if (i % 32 == 0) { const auto f = vowel (u); for (int k = 0; k < 3; ++k) band[k].set (juce::jmax (f[(size_t) k], hz * 1.02), 70 + 45 * k); }
                const double pitch = hz * std::exp2 ((cents + 14 * juce::jmin (1.0, t * 2) * std::sin (kTau * rate * t + start)) / 1200); phase += pitch / kRate; phase -= std::floor (phase);
                double x = readCycle (wave, phase);
                x += 0.05 * (r.nextDouble() * 2 - 1); low += 0.25 * (x - low);
                const double y = 1.0 * band[0].run (x) + 0.62 * band[1].run (x) + 0.34 * band[2].run (x) + 0.03 * low;
                const double env = held ? juce::jmin (1.0, t / 0.35) * juce::jmin (1.0, (seconds - t) / 0.4) : juce::jmin (1.0, t / 0.012) * juce::jmin (1.0, (seconds - t) / 0.12);
                b.addSample (0, i, (float) (y * env) * left); b.addSample (1, i, (float) (y * env) * right);
            }
        }
        level (b, 0.8f); return b;
    }
    juce::AudioBuffer<float> partials (double hz, double seconds, const std::vector<std::array<double, 3>>& set, double strike, int seed)       // ratio, level, decay in seconds
    {
        auto b = blank (seconds); juce::Random r (seed); const int n = b.getNumSamples();
        for (const auto& p : set)
        {
            const double f = hz * p[0]; if (f > 18000) continue; const double w = kTau * f / kRate, ph = r.nextDouble() * kTau, side = 0.5 + 0.35 * (r.nextDouble() - 0.5);
            for (int i = 0; i < n; ++i) { const float v = (float) (p[1] * std::exp (-i / (kRate * p[2] * 0.4)) * std::sin (w * i + ph)); b.addSample (0, i, v * (float) (1 - side)); b.addSample (1, i, v * (float) side); }
        }
        double low = 0; for (int i = 0; i < (int) (0.03 * kRate); ++i) { const double e = strike * std::exp (-i / (0.004 * kRate)); low += 0.5 * (r.nextDouble() * 2 - 1 - low); for (int c = 0; c < 2; ++c) b.addSample (c, i, (float) (low * e)); }
        for (int c = 0; c < 2; ++c) { for (int i = 0; i < 24; ++i) b.setSample (c, i, b.getSample (c, i) * (float) i / 24); for (int i = 0; i < 2000; ++i) b.setSample (c, n - 1 - i, b.getSample (c, n - 1 - i) * (float) i / 2000); }
        level (b, 0.85f); return b;
    }
    juce::AudioBuffer<float> plucked (double hz, double seconds, double bright, int seed)
    {
        auto b = blank (seconds); juce::Random r (seed); const int n = b.getNumSamples();
        for (int c = 0; c < 2; ++c)
        {
            const double length = kRate / (hz * (c ? 1.0008 : 0.9992)) - 0.5; std::vector<double> line ((size_t) length + 2); double low = 0; for (auto& v : line) { low += bright * (r.nextDouble() * 2 - 1 - low); v = low; }
            const int size = (int) length; const double part = length - size, keep = std::pow (0.001, 1.0 / (hz * seconds * 0.9)); double last = 0, held = 0; int at = 0;
            for (int i = 0; i < n; ++i) { const double x = line[(size_t) at], y = 0.5 * (x + last) * keep; last = x; held = y + part * (held - y) * 0.0; line[(size_t) at] = held; at = (at + 1) % juce::jmax (2, size); b.setSample (c, i, (float) x); }
        }
        level (b, 0.8f); return b;
    }
    juce::AudioBuffer<float> beat()                        // two bars at 140
    {
        const double step = 60.0 / 140 / 4; auto b = blank (step * 32); juce::Random r (140); const int n = b.getNumSamples();
        auto put = [&] (int at, double seconds, float pan, const std::function<double (double)>& f) { const int from = (int) (at * step * kRate); for (int i = 0; i < (int) (seconds * kRate) && from + i < n; ++i) { const float v = (float) f (i / kRate); b.addSample (0, from + i, v * (1 - pan)); b.addSample (1, from + i, v * (1 + pan)); } };
        for (int s = 0; s < 32; ++s)
        {
            if (s == 0 || s == 4 || s == 8 || s == 12 || s == 16 || s == 20 || s == 24 || s == 28 || s == 30) put (s, 0.24, 0, [] (double t) { return 0.95 * std::exp (-t * 14) * std::sin (kTau * (48 * t + 3.4 * (1 - std::exp (-t * 38)))); });
            if (s % 8 == 4) { double low = 0; put (s, 0.2, 0.05f, [&r, low] (double t) mutable { const double x = r.nextDouble() * 2 - 1; low += 0.35 * (x - low); return 0.55 * std::exp (-t * 19) * (x - 0.6 * low) + 0.3 * std::exp (-t * 30) * std::sin (kTau * 190 * t); }); }
            if (s % 4 == 2 || s % 16 == 15) { double low = 0; put (s, 0.12, -0.1f, [&r, low] (double t) mutable { const double x = r.nextDouble() * 2 - 1; low += 0.7 * (x - low); return 0.34 * std::exp (-t * 34) * (x - low) * 1.6; }); }
            if (s % 2 == 1 && s != 15) { double low = 0; put (s, 0.04, 0.2f, [&r, low] (double t) mutable { const double x = r.nextDouble() * 2 - 1; low += 0.75 * (x - low); return 0.2 * std::exp (-t * 90) * (x - low) * 1.6; }); }
        }
        level (b, 0.9f); return b;
    }
    juce::AudioBuffer<float> dusty()                       // a minor ninth chord from an old record
    {
        const double seconds = 6; auto b = blank (seconds); juce::Random r (77); const int n = b.getNumSamples(); const auto wave = cycle (9, [] (int h) { return 1 / (h * (1 + 0.24 * h)); });
        for (int k : { 0, 7, 10, 14, 15, 19 }) for (int v = 0; v < 2; ++v)
        {
            const double hz = 130.81 * std::exp2 ((k + (v ? 0.06 : -0.05)) / 12); double ph = r.nextDouble(); const double wob = r.nextDouble() * 6;
            for (int i = 0; i < n; ++i) { const double t = i / kRate; ph += hz * (1 + 0.0016 * std::sin (kTau * 0.55 * t + wob) + 0.0004 * std::sin (kTau * 6.3 * t)) / kRate; const double x = readCycle (wave, ph); b.addSample (v, i, (float) (x * 0.12)); b.addSample (1 - v, i, (float) (x * 0.05)); }
        }
        for (int i = 0; i < n; ++i) if (r.nextFloat() < 0.0007f) { const float a = 0.05f + 0.16f * r.nextFloat() * r.nextFloat(); const int c = r.nextInt (2); for (int k = 0; k < 14 && i + k < n; ++k) b.addSample (c, i + k, a * std::exp (-(float) k * 0.35f) * (k % 2 ? -1.0f : 1.0f)); }
        for (int i = 0; i < n; ++i) { const float g = juce::jmin (1.0f, (float) i / 900, (float) (n - i) / 9000); for (int c = 0; c < 2; ++c) b.setSample (c, i, b.getSample (c, i) * g); }
        level (b, 0.8f); return b;
    }
    juce::AudioBuffer<float> machine()                     // a texture with a lot going on, for grains
    {
        const double seconds = 5; auto b = blank (seconds); juce::Random r (2001); const int n = b.getNumSamples();
        for (int k = 0; k < 64; ++k)
        {
            const double at = r.nextDouble() * (seconds - 0.8), len = 0.08 + r.nextDouble() * 0.7, f0 = 110 * std::exp2 (r.nextInt (5) + (std::array<int, 5> { 0, 3, 7, 10, 12 })[(size_t) r.nextInt (5)] / 12.0), f1 = f0 * (r.nextInt (4) == 0 ? 2.0 : 1.0), mod = r.nextDouble() * 3.2; const float pan = r.nextFloat(), g = 0.12f + 0.16f * r.nextFloat(); double ph = 0;
            for (int i = 0; i < (int) (len * kRate); ++i) { const double u = i / (len * kRate); ph += (f0 + (f1 - f0) * u) / kRate; const float v = g * (float) (std::sin (kTau * ph + mod * (1 - u) * std::sin (kTau * 2.01 * ph)) * std::pow (std::sin (juce::MathConstants<double>::pi * std::pow (u, 0.4)), 1.5)); const int q = (int) (at * kRate) + i; if (q < n) { b.addSample (0, q, v * (1 - pan)); b.addSample (1, q, v * pan); } }
        }
        level (b, 0.8f); return b;
    }
    // Beginnings for kicks, to lay over the body the oscillators make
    juce::AudioBuffer<float> strike (double seconds, int seed, const std::function<double (double t, double noise)>& f)
    {
        auto b = blank (seconds); juce::Random r (seed); const int n = b.getNumSamples();
        for (int i = 0; i < n; ++i) { const float v = (float) (f (i / kRate, r.nextDouble() * 2 - 1) * juce::jmin (1.0, i / 6.0, (n - i) / 300.0)); b.setSample (0, i, v); b.setSample (1, i, v); }
        level (b, 0.9f); return b;
    }
    // The digital house piano of the late eighties. Each partial has a level at the strike, after 0.4 s and after 1.6 s, and falls
    // in a straight line between them. Strong are the first, second, third, sixth and ninth, and then a glassy group from the
    // 17th to the 26th: that group is what makes chords cut through a mix.
    juce::AudioBuffer<float> housePiano (double hz, double seconds, int seed)
    {
        static constexpr int kParts = 36; static constexpr float level_[3][kParts] = {
            { 0, -5, -6.5f, -13, -22, -11, -21, -21, -10.5f, -26, -18, -14, -15, -20, -18, -17, -13, -15.5f, -19, -13, -19, -15, -19.5f, -19, -20, -15.5f, -19.5f, -20.5f, -22, -24, -19, -26, -23, -25, -23, -30 },
            { -0.5f, -6.5f, -11, -14.5f, -31, -17, -26, -35, -18.5f, -40, -38, -23, -26, -40, -33, -38, -29, -24, -36, -21, -26, -27, -31, -31, -27, -26, -34, -32, -37, -35, -32, -44, -42, -40, -42, -55 },
            { -5, -13, -21, -23, -35, -30, -33, -40, -29, -37, -38, -33, -37, -38, -39, -40, -44, -41, -46, -42, -46, -50, -53, -53, -52, -55, -56, -57, -60, -62, -62, -66, -66, -68, -70, -75 } };
        auto b = blank (seconds); juce::Random r (seed); const int n = b.getNumSamples(); const double stiff = 1.0e-4 * std::pow (hz / 165.0, 1.1), quick = std::pow (hz / 220.0, 0.35);        // shorter toward the top
        for (int h = 1; h <= kParts; ++h)
        {
            const double f = hz * h * std::sqrt (1 + stiff * h * h); if (f > 15500) break;
            const double own = (r.nextDouble() - 0.5) * (h < 4 ? 1.0 : 5.0), dark = f > 6000 ? -9 * std::log2 (f / 6000) : 0;           // no two strings alike
            const double a0 = level_[0][h - 1] + own + dark + 3.5 * juce::jlimit (0.0, 1.0, std::log2 (f / 1500)), a1 = level_[1][h - 1] + own * 1.2 + dark * 1.2, a2 = level_[2][h - 1] + own + dark, k1 = (a1 - a0) / 0.36 * quick, k2 = (a2 - a1) / 1.2 * quick;
            const double turn = kTau * f / kRate, c = std::cos (turn), s_ = std::sin (turn), beat = kTau * (0.25 + 0.5 * r.nextDouble()) / kRate;
            const double p0 = r.nextDouble() * kTau, apart = h < 4 ? 0.12 : 0.9 * (r.nextDouble() + 0.4) * (r.nextBool() ? 1 : -1); double re = std::cos (p0), im = std::sin (p0); const double cr = std::cos (apart), sr = std::sin (apart);
            for (int i = 0; i < n; i += 64)
            {
                const double t = i / kRate, u = (i + 64) / kRate; auto dB = [&] (double x) { return x < 0.36 ? a0 + k1 * x : a0 + k1 * 0.36 + k2 * (x - 0.36); };
                double g = std::pow (10.0, dB (t) / 20) * (1 + 0.10 * std::sin (beat * i + p0)); const double g1 = std::pow (10.0, dB (u) / 20) * (1 + 0.10 * std::sin (beat * (i + 64) + p0)), step = (g1 - g) / 64;
                for (int k = 0; k < 64 && i + k < n; ++k, g += step) { b.addSample (0, i + k, (float) (g * im)); b.addSample (1, i + k, (float) (g * (im * cr + re * sr))); const double x = re * c - im * s_; im = re * s_ + im * c; re = x; }
            }
        }
        // The hammer: a knock in the wood and a tick of the key
        Band wood, tick; wood.set (juce::jlimit (300.0, 1400.0, hz * 2.6), 700); tick.set (3600, 2600);
        for (int i = 0; i < (int) (0.05 * kRate); ++i) { const double x = r.nextDouble() * 2 - 1, v = 0.55 * wood.run (x) * std::exp (-i / (0.011 * kRate)) + 0.5 * tick.run (x) * std::exp (-i / (0.0035 * kRate)); b.addSample (0, i, (float) v); b.addSample (1, i, (float) v); }
        for (int i = 0; i < (int) (0.16 * kRate); ++i) { const double t = i / kRate, v = 0.16 * std::exp (-t / 0.032) * std::sin (kTau * (92 * t + 0.25 * std::exp (-t / 0.012))); b.addSample (0, i, (float) v); b.addSample (1, i, (float) v); }       // and the frame under it
        for (int c = 0; c < 2; ++c) { for (int i = 0; i < 40; ++i) b.setSample (c, i, b.getSample (c, i) * (float) i / 40); for (int i = 0; i < 9000; ++i) b.setSample (c, n - 1 - i, b.getSample (c, n - 1 - i) * (float) i / 9000); }
        level (b, 0.85f); return b;
    }

    // A singer: a glottal pulse with breath in it, through five formants. `shape` gives the formants at a time in seconds; they
    // stay where they are whatever the note, as in a throat. The pitch slides up into the note and vibrato comes late.
    using Mouth = std::array<double, 5>;
    struct Voice_ { double chest = 0.5, breath = 0.10, vibrato = 24, scoop = 90, attack = 0.02, release = 0.08, dry = 0; int singers = 1; double wide = 1, tilt = 1; };
    juce::AudioBuffer<float> singer (double hz, double seconds, const Voice_& v, const std::function<Mouth (double)>& shape, int seed)
    {
        auto b = blank (seconds); juce::Random r (seed); const int n = b.getNumSamples(), most = juce::jlimit (4, 60, (int) (13000 / hz)); const auto wave = cycle (most, [&] (int h) { return 1.0 / std::pow ((double) h, v.tilt); });
        static constexpr double gains[5] = { 1.0, 0.62, 0.50, 0.30, 0.16 }, widths[5] = { 95, 120, 190, 280, 380 };
        for (int s = 0; s < v.singers; ++s)
        {
            Band band[5], air; air.set (6200, 5200); double phase = r.nextDouble(), drift = 0, chest = 0; const double cents = v.singers > 1 ? (r.nextDouble() - 0.5) * 22 : 0, rate = 5.1 + r.nextDouble() * 0.9, start = r.nextDouble() * 6, late = v.singers > 1 ? r.nextDouble() * 0.018 : 0, size = 1 + (v.singers > 1 ? (r.nextDouble() - 0.5) * 0.09 : 0);
            const double pan = v.singers > 1 ? 0.5 + v.wide * ((double) s / (v.singers - 1) - 0.5) : 0.5; const float left = (float) std::cos (pan * kTau / 4), right = (float) std::sin (pan * kTau / 4);
            for (int i = 0; i < n; ++i)
            {
                const double t = i / kRate - late; if (t < 0) continue;
                if (i % 32 == 0) { const auto f = shape (t); for (int k = 0; k < 5; ++k) band[k].set (juce::jmax (f[(size_t) k] * size, k == 0 ? hz * 1.01 : 0.0), widths[k]); drift += 0.06 * (r.nextDouble() - 0.5) - 0.01 * drift; }
                const double sway = v.vibrato * juce::jlimit (0.0, 1.0, (t - 0.18) * 2.6) * std::sin (kTau * rate * t + start), slide = -v.scoop * std::exp (-t / 0.028); phase += hz * std::exp2 ((cents + sway + slide + 9 * drift) / 1200) / kRate; phase -= std::floor (phase);
                const double noise = r.nextDouble() * 2 - 1, x = readCycle (wave, phase) + v.breath * noise * (0.45 + 0.55 * phase);          // the breath comes in puffs, one for each opening
                chest += 0.055 * (x - chest); double y = v.dry * x + v.chest * chest; for (int k = 0; k < 5; ++k) y += gains[k] * band[k].run (x); y += v.breath * 1.3 * air.run (noise);
                const double env = juce::jmin (1.0, t / v.attack) * juce::jmin (1.0, (seconds - i / kRate) / v.release); const double e = env * env * (3 - 2 * env); b.addSample (0, i, (float) (y * e) * left); b.addSample (1, i, (float) (y * e) * right);
            }
        }
        level (b, 0.8f); return b;
    }
    constexpr Mouth kAh { 900, 1250, 2900, 3900, 4950 }, kOoh { 400, 860, 2700, 3700, 4900 }, kEe { 340, 2700, 3250, 4000, 5000 }, kEh { 640, 2150, 2950, 3950, 5000 }, kOh { 560, 930, 2800, 3800, 4900 }, kHuh { 470, 1980, 2650, 4700, 7000 };
    Mouth between (const Mouth& a, const Mouth& b, double t) { t = juce::jlimit (0.0, 1.0, t); t = t * t * (3 - 2 * t); Mouth m; for (size_t i = 0; i < 5; ++i) m[i] = a[i] * std::pow (b[i] / a[i], t); return m; }
    Zone zone (const juce::AudioBuffer<float>& b, const juce::String& set, const juce::String& name, int root, int lo = 0, int hi = 127, int velLo = 1, int velHi = 127)
    {
        Zone z; z.name = name; z.path = "builtin:" + set; z.sample = SampleData::create (b, kRate, name, z.path); z.root = root; z.lo = lo; z.hi = hi; z.velLo = velLo; z.velHi = velHi; return z;
    }
    double hertz (int note) { return 440 * std::exp2 ((note - 69) / 12.0); }
}
namespace
{
    // An impulse response: noise in eight octave bands, each fading in its own time, behind the first echoes of a place; or the ringing of a thing.
    juce::AudioBuffer<float> impulse (const juce::String& name)
    {
        struct Echo { double ms, gain, side; }; struct Mode { double hz, gain, seconds; };
        auto place = [] (double seconds, std::array<double, 8> times, std::array<double, 8> levels, double rise, std::vector<Echo> echoes, int seed)
        {
            auto b = blank (seconds); const int n = b.getNumSamples(); juce::Random r (seed);
            for (int c = 0; c < 2; ++c) for (int k = 0; k < 8; ++k)
            {
                const double hz = 62.5 * std::exp2 (k), g = std::tan (kTau * 0.5 * juce::jmin (hz, kRate * 0.45) / kRate), q = 1.3, a1 = 1 / (1 + g * (g + q)); double s1 = 0, s2 = 0; const double level = levels[(size_t) k] * std::pow (0.70710678, k), fall = std::pow (0.001, 1 / (times[(size_t) k] * kRate)); double e = level;
                for (int i = 0; i < n; ++i) { const double x = r.nextDouble() * 2 - 1, v3 = x - s2, v1 = a1 * s1 + g * a1 * v3, v2 = s2 + g * v1; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; b.addSample (c, i, (float) (v1 * e * (rise > 0 ? 1 - std::exp (-i / (rise * kRate)) : 1.0))); e *= fall; }
            }
            for (const auto& e : echoes) { double low = 0; const int at = (int) (e.ms * 0.001 * kRate); for (int i = 0; i < 60 && at + i < n; ++i) { low = low * 0.72 + (i == 0 ? 0.28 : 0.0); b.addSample (0, at + i, (float) (e.gain * low * (1 - e.side) * 3)); b.addSample (1, at + i, (float) (e.gain * low * (1 + e.side) * 3)); } }
            return b;
        };
        auto thing = [] (double seconds, std::vector<Mode> modes, double hiss, double hissTime, int seed)
        {
            auto b = blank (seconds); const int n = b.getNumSamples(); juce::Random r (seed);
            for (int c = 0; c < 2; ++c)
            {
                for (const auto& m : modes) { if (m.hz > 19000) continue; const double w = kTau * m.hz * (c ? 1.0012 : 0.9988) / kRate, ph = r.nextDouble() * kTau, fall = std::pow (0.001, 1 / (m.seconds * kRate)); double e = m.gain; for (int i = 0; i < n; ++i) { b.addSample (c, i, (float) (e * std::sin (w * i + ph))); e *= fall; } }
                double low = 0; for (int i = 0; i < n; ++i) { const double x = r.nextDouble() * 2 - 1; low += 0.5 * (x - low); b.addSample (c, i, (float) (hiss * low * std::exp (-6.9 * i / (hissTime * kRate)))); }
            }
            return b;
        };
        juce::AudioBuffer<float> b; juce::Random r (name.hashCode());
        if (name == "Concrete stairwell") b = place (3.6, { 3.0, 3.3, 3.2, 2.9, 2.5, 1.9, 1.1, .6 }, { .5, .9, 1, 1, .9, .7, .45, .2 }, .012, { { 6, .9, -.4 }, { 11, .7, .5 }, { 17, .6, -.2 }, { 26, .55, .7 }, { 39, .4, -.6 }, { 58, .35, .3 } }, 1);
        else if (name == "Tiled room") b = place (0.8, { .35, .4, .5, .62, .66, .58, .45, .3 }, { .3, .5, .7, .9, 1, 1, .8, .5 }, 0, { { 2.1, 1, -.5 }, { 3.4, .9, .6 }, { 5.2, .7, .2 }, { 7.9, .6, -.7 }, { 11.3, .5, .4 } }, 2);
        else if (name == "Cathedral") b = place (8.5, { 6.5, 7.5, 7.2, 6.4, 5.2, 3.6, 1.8, .8 }, { .7, 1, 1, .9, .75, .5, .25, .08 }, .11, { { 31, .5, -.3 }, { 47, .45, .6 }, { 78, .4, -.7 }, { 113, .3, .2 } }, 3);
        else if (name == "Snow field") b = place (1.6, { .2, .3, .5, .8, 1.1, 1.3, 1.4, 1.2 }, { .05, .08, .15, .3, .5, .8, 1, 1 }, .05, {}, 4);
        else if (name == "Metal tank") { std::vector<Mode> m; for (int k = 0; k < 90; ++k) m.push_back ({ 92 * std::pow (1.0485, k) * (1 + 0.02 * r.nextDouble()), 0.6 / (1 + 0.012 * k) * (0.4 + r.nextDouble()), 2.8 / (1 + 0.03 * k) }); b = thing (3.2, m, 2.5, .5, 5); }
        else if (name == "Glass bowl") b = thing (4.0, { { 523, .7, 3.6 }, { 1217, 1, 3.4 }, { 2341, .9, 2.7 }, { 3790, .6, 2.0 }, { 5521, .45, 1.4 }, { 7603, .3, .9 }, { 1224, .5, 3.2 }, { 2352, .5, 2.5 } }, .5, .05, 6);
        else if (name == "Cardboard box") b = thing (0.35, { { 146, 1, .16 }, { 231, .9, .13 }, { 318, .8, .11 }, { 467, .7, .09 }, { 705, .5, .07 }, { 1130, .35, .05 }, { 1720, .2, .04 } }, 1.6, .06, 7);
        else if (name == "Old radio") b = thing (0.16, { { 410, .6, .035 }, { 720, 1, .030 }, { 1180, 1.1, .024 }, { 1870, 1, .018 }, { 2650, .8, .013 }, { 3300, .4, .010 } }, .7, .012, 8);
        else if (name == "Long pipe")
        {
            b = blank (2.6); const int n = b.getNumSamples(); double lowL = 0, lowR = 0;
            for (int k = 0; k < 38; ++k) { const double at = 0.0137 * k * kRate + 0.0004 * kRate * k * std::sin (k * 1.7), g = std::pow (0.87, k) * (k & 1 ? -1 : 1), wide = 1 + k * 1.6; for (int i = 0; i < (int) (wide * 6) && (int) at + i < n; ++i) { const double e = g / std::sqrt (wide) * std::exp (-i / wide) * std::cos (0.35 * i * i / (wide * 6)); b.addSample (k & 1, (int) at + i, (float) e); b.addSample (1 - (k & 1), (int) at + i, (float) (0.55 * e)); } }
            for (int i = 0; i < n; ++i) { lowL += 0.45 * (b.getSample (0, i) - lowL); lowR += 0.45 * (b.getSample (1, i) - lowR); b.setSample (0, i, (float) lowL); b.setSample (1, i, (float) lowR); }
        }
        else if (name == "Backward hall") { b = place (2.2, { 2.6, 2.6, 2.4, 2.2, 1.9, 1.5, 1, .7 }, { .5, .8, 1, 1, .9, .7, .5, .3 }, 0, {}, 10); b.reverse (0, b.getNumSamples()); const int n = b.getNumSamples(); for (int i = 0; i < 400; ++i) b.applyGain (n - 1 - i, 1, (float) i / 400); }
        for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < 600 && b.getNumSamples() > 2000; ++i) { const int k = b.getNumSamples() - 1 - i; b.setSample (c, k, b.getSample (c, k) * (float) i / 600); }
        if (b.getNumSamples() > 0) level (b, 0.9f); return b;
    }
}
juce::StringArray impulses() { return { "Concrete stairwell", "Tiled room", "Cathedral", "Snow field", "Metal tank", "Glass bowl", "Cardboard box", "Old radio", "Long pipe", "Backward hall" }; }
juce::StringArray builtins() { return { "Choir", "Voice chop", "Struck glass", "Soft and hard keys", "Plucked wire", "Beat 140", "Dusty chord", "Machine garden", "Kick click", "Kick knock", "Kick steel", "Kick crunch",
                                       "House piano", "Angel ah", "Angel ooh", "Angel chop", "Ghost chop", "Breath choir", "Kick attack" }; }

SampleSet::Ptr builtin (const juce::String& name)
{
    static std::map<juce::String, std::weak_ptr<const SampleSet>> made; static juce::CriticalSection lock; const juce::ScopedLock held (lock);
    if (auto known = made[name].lock()) return known;
    auto set = std::make_shared<SampleSet>(); set->name = set->builtin = name;
    if (name == "Choir")
        for (int k = 0; k < 4; ++k)
        {
            const int root = 45 + k * 9; auto z = zone (sung (hertz (root), 4.2, 7, true, [] (double) { return std::array<double, 3> { 690, 1120, 2650 }; }, 11 + k), name, "Choir " + juce::MidiMessage::getMidiNoteName (root, true, true, 4), root, k == 0 ? 0 : root - 4, k == 3 ? 127 : root + 4);
            z.own = true; z.loopA = 0.28f; z.loopB = 0.86f; set->zones.push_back (std::move (z));
        }
    else if (name == "House piano")
        for (int k = 0; k < 9; ++k)
        {
            const int root = 34 + k * 6; set->zones.push_back (zone (housePiano (hertz (root), juce::jmax (1.6, 3.8 - 0.25 * k), 900 + k), name, "Piano " + juce::MidiMessage::getMidiNoteName (root, true, true, 4), root, k == 0 ? 0 : root - 3, k == 8 ? 127 : root + 2));
        }
    else if (name == "Angel ah" || name == "Angel ooh" || name == "Breath choir")
        for (int k = 0; k < 6; ++k)
        {
            const bool ah = name == "Angel ah", choir = name == "Breath choir"; const int root = 53 + k * 5; Voice_ v; v.breath = choir ? 0.26 : ah ? 0.06 : 0.09; v.chest = choir ? 0.8 : ah ? 1.5 : 0.5; v.singers = choir ? 6 : 2; v.wide = choir ? 1.0 : 0.5; v.attack = choir ? 0.05 : 0.03; v.scoop = choir ? 25 : 70; v.release = 0.02; v.tilt = ah ? 0.92 : 1.05; v.vibrato = choir ? 12 : 22;
            auto z = zone (singer (hertz (root), 2.2, v, [ah, choir] (double t) { return choir ? between (kHuh, kEh, (t - 0.1) * 3) : ah ? between (kEh, kAh, t * 9) : between (kOh, kOoh, t * 7); }, 400 + k * 7 + (ah ? 1 : choir ? 2 : 0)), name, name + " " + juce::MidiMessage::getMidiNoteName (root, true, true, 4), root, k == 0 ? 0 : root - 2, k == 5 ? 127 : root + 2);
            z.own = true; z.loopA = 0.42f; z.loopB = 0.93f; set->zones.push_back (std::move (z));
        }
    else if (name == "Angel chop" || name == "Ghost chop")
        for (int k = 0; k < 6; ++k)
        {
            const bool ghost = name == "Ghost chop"; const int root = 53 + k * 5; Voice_ v; v.breath = ghost ? 0.15 : 0.06; v.chest = ghost ? 0.8 : 1.1; v.singers = ghost ? 3 : 1; v.wide = 0.8; v.attack = ghost ? 0.018 : 0.006; v.scoop = ghost ? 160 : 130; v.vibrato = 10; v.release = ghost ? 0.14 : 0.09; v.tilt = ghost ? 1.1 : 0.88;
            set->zones.push_back (zone (singer (hertz (root), ghost ? 0.60 : 0.46, v, [ghost] (double t) { return ghost ? between (between (kOoh, kOh, t * 9), kAh, (t - 0.16) * 5) : between (kEe, between (kAh, kEh, (t - 0.2) * 5), (t - 0.012) * 13); }, 700 + k * 11 + (ghost ? 5 : 0)), name, name + " " + juce::MidiMessage::getMidiNoteName (root, true, true, 4), root, k == 0 ? 0 : root - 2, k == 5 ? 127 : root + 2));
        }
    else if (name == "Voice chop") set->zones.push_back (zone (sung (hertz (60), 0.62, 1, false, [] (double t) { const double u = juce::jlimit (0.0, 1.0, (t - 0.12) * 2.2); return std::array<double, 3> { 330 + 330 * u, 2200 - 760 * u, 2900 - 250 * u }; }, 5), name, "Hey C4", 60));
    else if (name == "Struck glass") set->zones.push_back (zone (partials (hertz (72), 3.2, { { 1, 1, 2.6 }, { 2.76, 0.5, 1.5 }, { 5.4, 0.3, 0.9 }, { 8.93, 0.16, 0.5 }, { 13.3, 0.08, 0.3 }, { 1.003, 0.5, 2.9 }, { 2.77, 0.3, 1.2 } }, 0.25, 21), name, "Glass C5", 72));
    else if (name == "Soft and hard keys")
        for (int hard = 0; hard < 2; ++hard) for (int k = 0; k < 3; ++k)
        {
            const int root = 48 + k * 12; std::vector<std::array<double, 3>> p; const int most = hard ? 14 : 5;
            for (int h = 1; h <= most; ++h) p.push_back ({ h * std::sqrt (1 + 0.0004 * h * h), 1.0 / std::pow (h, hard ? 0.8 : 1.7), (hard ? 1.9 : 2.4) / (1 + 0.28 * h) * (1.25 - 0.2 * k) });
            set->zones.push_back (zone (partials (hertz (root), 3.0, p, hard ? 0.55 : 0.08, 31 + k), name, juce::String (hard ? "Hard " : "Soft ") + juce::MidiMessage::getMidiNoteName (root, true, true, 4), root, k == 0 ? 0 : root - 6, k == 2 ? 127 : root + 5, hard ? 81 : 1, hard ? 127 : 80));
        }
    else if (name == "Plucked wire") for (int k = 0; k < 3; ++k) { const int root = 45 + k * 12; set->zones.push_back (zone (plucked (hertz (root), 2.6 - 0.4 * k, 0.75, 41 + k), name, "Wire " + juce::MidiMessage::getMidiNoteName (root, true, true, 4), root, k == 0 ? 0 : root - 6, k == 2 ? 127 : root + 5)); }
    else if (name == "Beat 140") set->zones.push_back (zone (beat(), name, "Beat 140 BPM", 60));
    else if (name == "Dusty chord") set->zones.push_back (zone (dusty(), name, "Dusty C minor 9", 60));
    else if (name == "Machine garden") set->zones.push_back (zone (machine(), name, "Machine garden", 60));
    else if (name == "Kick click") set->zones.push_back (zone (strike (0.05, 51, [] (double t, double noise)      // a chirp that is over in a few milliseconds
        { const double phase = 180 * t + 5200 * 0.0022 * (1 - std::exp (-t / 0.0022)); return std::exp (-t / 0.007) * std::sin (kTau * phase) + 0.55 * noise * std::exp (-t / 0.0016); }), name, "Click", 60));
    else if (name == "Kick attack") { double low = 0, high = 0; set->zones.push_back (zone (strike (0.045, 55, [=] (double t, double noise) mutable      // the first moment of a trance kick: a slap around 2 kHz with air above it, over in twelve milliseconds
        {
            low += 0.42 * (noise - low); high = noise - low; const double tone = std::sin (kTau * (900 * t + 1500 * 0.0052 * (1 - std::exp (-t / 0.0052)))), slap = t < 0.0045 ? 1.0 : std::exp (-(t - 0.0045) / 0.0017);
            return 0.62 * tone * slap + 0.85 * low * slap + 0.34 * high * std::exp (-t / 0.0045) + 0.05 * noise * std::exp (-t / 0.012);
        }), name, "Attack", 60)); set->zones.back().gain = 5; }
    else if (name == "Kick knock") set->zones.push_back (zone (strike (0.14, 52, [] (double t, double noise)      // a beater on a tight skin
        { double y = 0; for (const auto& [hz, amp, len] : { std::array<double, 3> { 172, 1.0, 0.030 }, { 318, 0.7, 0.020 }, { 547, 0.5, 0.013 }, { 1130, 0.42, 0.008 }, { 2380, 0.3, 0.004 } }) y += amp * std::exp (-t / len) * std::sin (kTau * hz * t * (1 + 0.12 * std::exp (-t / 0.006))); return y + 0.5 * noise * std::exp (-t / 0.0022); }), name, "Knock", 60));
    else if (name == "Kick steel") set->zones.push_back (zone (strike (0.7, 53, [] (double t, double noise)       // a hammer on a girder
        { double y = 0; for (const auto& [hz, amp, len] : { std::array<double, 3> { 211, 0.8, 0.16 }, { 583, 0.7, 0.20 }, { 1142, 0.6, 0.13 }, { 1889, 0.5, 0.10 }, { 2822, 0.42, 0.07 }, { 4310, 0.3, 0.045 }, { 6120, 0.22, 0.03 } }) y += amp * std::exp (-t / len) * std::sin (kTau * hz * t); return y + 1.4 * noise * std::exp (-t / 0.003); }), name, "Steel", 60));
    else if (name == "Kick crunch") { double held = 0, low = 0; int count = 0; set->zones.push_back (zone (strike (0.2, 54, [=] (double t, double noise) mutable      // torn, clipped, and sampled too slowly
        { if (count++ % 5 == 0) { const double tone = std::sin (kTau * (240 * t + 1900 * 0.012 * (1 - std::exp (-t / 0.012)))), x = 5 * (tone + 0.9 * noise * std::exp (-t / 0.03)) * (0.55 + 0.45 * std::sin (kTau * 730 * t)); held = std::round (std::tanh (x) * 6) / 6; } low += 0.6 * (held - low); return low * std::exp (-t / 0.045); }), name, "Crunch", 60)); }
    else if (impulses().contains (name)) set->zones.push_back (zone (impulse (name), name, name, 60));
    else return {};
    SampleSet::Ptr out = set; made[name] = out; return out;
}
} // namespace ht::samples
