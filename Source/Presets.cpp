#include "Presets.h"
#include "FactoryPresets.h"
#include "Samples.h"

namespace ht
{
namespace
{
    template <typename T, size_t N> constexpr int count (const T (&)[N]) { return (int) N; }

    std::pair<const factory::Def*, int> bank (Kind k)
    {
        switch (k)
        {
            case Kind::Patch:       return { factory::patches, count (factory::patches) };
            case Kind::Osc:         return { factory::oscs, count (factory::oscs) };
            case Kind::FxChainKind: return { factory::chains, count (factory::chains) };
            case Kind::Seq:         return { factory::seqs, count (factory::seqs) };
            case Kind::FxUnit:      return { factory::units, count (factory::units) };
            case Kind::Core:        return { factory::cores, count (factory::cores) };
            case Kind::Sampler:     return { factory::samplers, count (factory::samplers) };
            case Kind::Shape:       return { factory::shapes, count (factory::shapes) };
            case Kind::FilterShape: return { factory::curves, count (factory::curves) };
            case Kind::Session:
            default:                return { nullptr, 0 };
        }
    }
    const juce::StringArray sourceIds { "off", "lfo1", "lfo2", "lfo3", "env1", "env2", "env3", "vel", "key", "wheel", "touch", "bend",
                                        "m1", "m2", "m3", "m4", "step", "rnd", "max" };
    const juce::StringArray destIds { "off", "pitch", "pitch1", "pitch2", "wave1", "wave2", "lvl1", "lvl2", "pan1", "pan2", "det", "det1", "det2",
                                      "fm", "ring", "sub", "noise", "cut1", "cut2", "cut", "res1", "res2", "drv", "amp", "pan", "lfo1", "lfo2",
                                      "dist", "fxcut", "dly", "rev", "width",
                                      "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "amix", "bmix", "cmix", "dmix", "emix", "fmix", "gmix", "hmix", "imix", "jmix",      // FX A main .. FX J mix
                                      "corex", "corey", "core", "coretune",
                                      "lfo3", "smp", "smppan", "smppitch", "smppos", "smpsize", "smpdens", "smpspray", "smprand", "smpdet", "smpspread", "smpscan" };
    const juce::StringArray laneTokens { "on", "notes", "vel", "gate", "prob", "rat", "smod" };

    juce::String cleanName (const juce::String& s) { return juce::File::createLegalFileName (s.trim()).substring (0, 60); }
}

int PresetBank::factoryCount (Kind k) { return bank (k).second; }

juce::ValueTree PresetBank::factoryTree (Kind kind, int index, const juce::String& unit, juce::StringArray* problems)
{
    const auto& def = bank (kind).first[index]; return treeFor (kind, def.name, def.category, def.body, unit, problems);
}

juce::ValueTree PresetBank::treeFor (Kind kind, const juce::String& called, const juce::String& category, const juce::String& body, const juce::String& unit, juce::StringArray* problems)
{
    juce::ValueTree tree ("HypertranceSynth"), params ("Params"), pattern ("Pattern");
    int slot = 1;
    auto complain = [&] (const juce::String& t) { if (problems != nullptr) problems->add (called + ": " + t); };
    auto route = [&] (int src, int dst, float amount, int via)
    {
        if (slot > kNumMatrix) { complain ("router is full"); return; }
        const auto k = "mx" + juce::String (slot++) + "_";
        params.setProperty (k + "src", src, nullptr);
        params.setProperty (k + "dst", dst, nullptr);
        params.setProperty (k + "amt", amount, nullptr);
        params.setProperty (k + "via", via, nullptr);
    };
    juce::StringArray known; juce::Array<juce::Range<float>> ranges;
    Patch dummy;
    forEachParam (dummy, [&] (const ParamDef& d, float&) { known.add (d.id); ranges.add ({ d.min, d.max }); });

    // "b=dist" puts an effect in unit B, switches it on and sets its defaults. "b.drive=.4" then sets a control in real units.
    std::array<int, kNumFx> holds; for (int i = 0; i < kNumFx; ++i) holds[(size_t) i] = kDefaultFxOrder[(size_t) i];
    auto control = [&] (int letter, int c, float real)
    {
        const int id = holds[(size_t) letter]; const auto& q = fxType (id).controls[(size_t) c];
        if (id == kDefaultFxOrder[(size_t) letter]) params.setProperty (juce::String (fxType (id).prefix) + q.id, real, nullptr);
        else params.setProperty ("fx_" + juce::String::charToString ((juce::juce_wchar) ('a' + letter)) + "_c" + juce::String (c + 1), q.to01 (real), nullptr);
    };
    auto typeControls = [&] (int letter, int type) { for (int i = 0; i < 3; ++i) control (letter, 8 + i, distInfo (type).def[i]); };

    if (kind == Kind::Shape)
    {
        juce::ValueTree s ("LfoShape"); s.setProperty ("name", called, nullptr); s.setProperty ("points", body, nullptr); tree.appendChild (s, nullptr);
        if (LfoShape::fromString (body).points.size() != (size_t) juce::StringArray::fromTokens (body, " ", {}).size()) complain ("points");
        return tree;
    }
    if (kind == Kind::FilterShape)
    {
        const auto q = FilterShape::builtin (called); if (q == nullptr) { complain ("curve"); return tree; }
        juce::ValueTree s ("FilterShape"); s.setProperty ("name", called, nullptr); s.setProperty ("points", q->toString(), nullptr); tree.appendChild (s, nullptr); return tree;
    }
    // "d.curveA=Vowel_ah" and "j.impulse=Metal_tank" give a unit what it works with. For the preset of a single effect the letter is left out
    auto file = [&] (int letter, const juce::String& what, const juce::String& name)
    {
        const int u = kDefaultFxOrder[(size_t) letter]; auto t = tree.getChildWithProperty ("unit", u); if (! t.isValid()) { t = juce::ValueTree ("UnitFiles"); t.setProperty ("unit", u, nullptr); tree.appendChild (t, nullptr); }
        if (what == "impulse") { if (! samples::impulses().contains (name)) return false; juce::ValueTree s ("Samples"); s.setProperty ("builtin", name, nullptr); t.appendChild (s, nullptr); return true; }
        if (what == "bands") { const auto e = EqSetup::fromString (name); if (e.count() != juce::StringArray::fromTokens (name, ";", {}).size()) return false; juce::ValueTree s ("EqBands"); s.setProperty ("bands", e.toString(), nullptr); t.appendChild (s, nullptr); return true; }
        if (! FilterShape::builtins().contains (name)) return false;
        juce::ValueTree s ("FilterShape"); s.setProperty ("slot", what == "curveB" ? 1 : 0, nullptr); s.setProperty ("name", name, nullptr); t.appendChild (s, nullptr); return true;
    };
    for (const auto& token : juce::StringArray::fromTokens (body, " ", {}))
    {
        if (token.isEmpty()) continue;
        if (const auto k = token.upToFirstOccurrenceOf ("=", false, false), what = k.fromLastOccurrenceOf (".", false, false); (what == "impulse" || what == "curveA" || what == "curveB" || what == "bands") && (kind == Kind::Patch || kind == Kind::FxChainKind || kind == Kind::FxUnit))
        {
            const int letter = k.containsChar ('.') ? k[0] - 'a' : 0;
            if (letter < 0 || letter >= kNumFx || ! file (letter, what, token.fromFirstOccurrenceOf ("=", false, false).replaceCharacter ('_', ' '))) complain (token);
            continue;
        }
        const auto key = token.upToFirstOccurrenceOf ("=", false, false), val = token.fromFirstOccurrenceOf ("=", false, false);
        if (key == "mod")
        {
            const auto bits = juce::StringArray::fromTokens (val, ">:", {});
            const int s = sourceIds.indexOf (bits[0]), d = destIds.indexOf (bits[1]), v = bits.size() > 3 ? sourceIds.indexOf (bits[3]) : 0;
            if (s <= 0 || d <= 0 || v < 0 || std::abs (bits[2].getFloatValue()) > 1) complain (token); else route (s, d, bits[2].getFloatValue(), v);
        }
        else if (const int letter = key.isEmpty() ? -1 : key[0] - 'a'; (kind == Kind::Patch || kind == Kind::FxChainKind) && letter >= 0 && letter < kNumFx && (key.length() == 1 || key[1] == '.'))
        {
            auto& id = holds[(size_t) letter]; const auto k = "fx_" + key.substring (0, 1) + "_";
            if (key.length() == 1)
            {
                id = val == "none" ? (int) fxEmpty : -1;
                const juce::StringArray types { "dist", "eq", "flt", "cho", "fla", "pha", "dly", "rev", "cmp", "wid", "peq" }; if (id < 0) id = types.indexOf (val);
                if (id < 0) { complain (token); id = kDefaultFxOrder[(size_t) letter]; continue; }
                const bool home = id == kDefaultFxOrder[(size_t) letter];
                params.setProperty (k + "type", id == fxEmpty ? 0 : id + 1, nullptr); if (id != fxEmpty) params.setProperty (home ? juce::String (fxType (id).prefix) + "on" : k + "on", 1, nullptr);
                for (int c = 0; c < (int) fxType (id).controls.size(); ++c) control (letter, c, fxType (id).controls[(size_t) c].def);
                if (id == fxDist) typeControls (letter, 0);
                continue;
            }
            const int c = fxType (id).find (key.substring (2)); const float v = val.getFloatValue();
            if (c < 0 || v < fxType (id).controls[(size_t) c].min || v > fxType (id).controls[(size_t) c].max) { complain (token); continue; }
            control (letter, c, v); if (id == fxDist && c == 0) typeControls (letter, (int) v);
        }
        else if (key == "samples" && (kind == Kind::Patch || kind == Kind::Sampler))
        {
            const auto name = val.replaceCharacter ('_', ' '); if (! samples::builtins().contains (name)) complain (token);
            juce::ValueTree s ("Samples"); s.setProperty ("builtin", name, nullptr); tree.appendChild (s, nullptr);
        }
        else if (key.startsWith ("shape") && key.length() == 6 && kind == Kind::Patch)
        {
            const auto name = val.replaceCharacter ('_', ' '); const factory::Def* found = nullptr; for (const auto& d : factory::shapes) if (name == d.name) found = &d;
            if (found == nullptr) { complain (token); continue; }
            const int lfo = key.getLastCharacter() - '1'; juce::ValueTree s ("LfoShape"); s.setProperty ("lfo", lfo, nullptr); s.setProperty ("name", name, nullptr); s.setProperty ("points", found->body, nullptr); tree.appendChild (s, nullptr);
            params.setProperty ("l" + juce::String (lfo + 1) + "_shape", kDrawnShape, nullptr);
        }
        else if (key == "order") tree.setProperty ("fxOrder", val.replaceCharacter (',', ' '), nullptr);
        else if (const int lane = kind == Kind::Seq ? laneTokens.indexOf (key) : -1; lane >= 0)
        {
            juce::StringArray cells;
            if (lane == laneOn && val.containsAnyOf ("x.")) for (auto c : val) cells.add (c == 'x' ? "1" : "0");
            else cells = juce::StringArray::fromTokens (val, ",", {});
            juce::StringArray full;
            for (int i = 0; i < kMaxSteps; ++i) full.add (cells[i % cells.size()]);
            pattern.setProperty (laneInfo (lane).id, full.joinIntoString (" "), nullptr);
        }
        else if (known.contains (key) && (kind == Kind::FxUnit || Processor::inScope (kind, key, unit)))
        {
            const float v = val.getFloatValue();
            if (const auto r = ranges[known.indexOf (key)]; v < r.getStart() || v > r.getEnd()) complain (token + " is out of range");
            params.setProperty (key, v, nullptr);
            if (key == "fx_dist_type" && (int) v > dtCrush) typeControls (0, (int) v);         // the newer types have controls of their own
        }
        else if (const int c = kind == Kind::FxUnit && key.startsWith ("fx_peq_") ? fxType (fxParam).find (key.substring (7)) : -1; c >= 0)           // it has no parameters of its own name: whichever unit it is loaded into has them
        {
            const float v = val.getFloatValue(); const auto& t = fxType (fxParam).controls[(size_t) c]; if (v < t.min || v > t.max) complain (token + " is out of range");
            params.setProperty (key, v, nullptr);
        }
        else complain (token);
    }
    if (kind == Kind::Patch && ! body.contains ("mod=m"))
    {
        // A patch that does not assign the macros itself gets the same four performance macros as the others. Drums swap the last two for grit and tuning.
        const bool drum = category.startsWith (kPercussion), hasUnison = body.contains ("o1_uni") || body.contains ("o2_uni");
        route (12, dCut1, 0.45f, 0);
        route (13, dRevMix, 0.5f, 0);
        if (drum) { route (14, body.contains ("fx_dist_on=1") ? dDist : dDrive1, 0.45f, 0); route (15, dPitch, 0.5f, 0); }
        else      { route (14, hasUnison ? dDetune : dDrive1, 0.45f, 0);                     route (15, dDelayMix, 0.5f, 0); }
    }
    tree.appendChild (params, nullptr);
    tree.appendChild (pattern, nullptr);
    return tree;
}

juce::String PresetBank::extension (Kind) { return ".hrt"; }
juce::String PresetBank::oldExtension (Kind k)
{
    switch (k)
    {
        case Kind::Osc:         return ".htosc";
        case Kind::FxChainKind: return ".htfx";
        case Kind::FxUnit:      return ".htunit";
        case Kind::Core:        return ".htcore";
        case Kind::Sampler:     return ".htsmp";
        case Kind::Shape:       return ".htlfo";
        case Kind::FilterShape: return ".htcurve";            // new in version 14: there never was such a file, but the library is arranged under these names
        case Kind::Seq:         return ".htseq";
        case Kind::Patch: case Kind::Session:
        default:                return ".htpatch";
    }
}

juce::File PresetBank::folder (Kind k, const juce::String& unit)
{
    auto root = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    root = root.getChildFile ("Application Support");
   #endif
    root = root.getChildFile ("HypertranceSynth").getChildFile ("Presets");
    switch (k)
    {
        case Kind::Osc:         return root.getChildFile ("Oscillators");
        case Kind::FxChainKind: return root.getChildFile ("Effect chains");
        case Kind::FxUnit:      return root.getChildFile ("Effects").getChildFile (unit.upToFirstOccurrenceOf ("@", false, false).trimCharactersAtEnd ("_"));
        case Kind::Core:        return root.getChildFile ("Engine Core");
        case Kind::Sampler:     return root.getChildFile ("Sampler");
        case Kind::Shape:       return root.getChildFile ("LFO shapes");
        case Kind::FilterShape: return root.getChildFile ("Filter shapes");
        case Kind::Seq:         return root.getChildFile ("Sequences");
        case Kind::Patch: case Kind::Session:
        default:                return root.getChildFile ("Patches");
    }
}

std::vector<PresetInfo> PresetBank::list (Kind kind, const juce::String& unit) const
{
    std::vector<PresetInfo> out;
    const auto [defs, n] = bank (kind);
    for (int i = 0; i < n; ++i)
    {
        if (kind == Kind::FxUnit && unit.upToFirstOccurrenceOf ("@", false, false) != defs[i].category) continue;
        PresetInfo p;
        p.name = defs[i].name;
        p.category = p.home = kind == Kind::FxUnit ? "Factory" : defs[i].category;
        p.author = "Factory";
        p.tags = juce::StringArray::fromTokens (defs[i].tags, ",", {});
        p.factoryIndex = i;
        out.push_back (p);
    }
    // Files in the present format first. One in the old format is hidden while there is a newer one of the same name in the same place
    juce::StringArray taken; auto files = folder (kind, unit).findChildFiles (juce::File::findFiles, true, "*" + extension (kind)); for (const auto& f : files) taken.add (f.getParentDirectory().getChildFile (f.getFileNameWithoutExtension()).getFullPathName());
    for (const auto& f : folder (kind, unit).findChildFiles (juce::File::findFiles, true, "*" + oldExtension (kind))) if (! taken.contains (f.getParentDirectory().getChildFile (f.getFileNameWithoutExtension()).getFullPathName())) files.add (f);
    files.sort();
    for (const auto& f : files)
        if (auto xml = f.getSize() < 1024 * 1024 && kind != Kind::Sampler ? juce::parseXML (f) : juce::XmlDocument (f).getDocumentElement (true))          // of a large file, with samples in it, only the head
        {
            PresetInfo p;
            p.name = f.getFileNameWithoutExtension();
            p.category = p.home = xml->getStringAttribute ("category", "User");
            p.author = "User";
            p.tags = juce::StringArray::fromTokens (xml->getStringAttribute ("tags"), ",", {});
            p.tags.trim();
            p.tags.removeEmptyStrings();
            p.file = f;
            if (const auto* params = xml->getChildByName ("Params"); kind == Kind::Patch && params != nullptr && xml->getChildByName ("Pattern") != nullptr)
                p.hasPattern = xml->getBoolAttribute ("withSequence") || params->getDoubleAttribute ("seq_mode") > 0.5;        // before version 3 every patch had a pattern, used or not
            out.push_back (p);
        }
    const auto& shelf = organiser.shelf (shelfOf (kind, unit));
    for (auto& p : out) if (const auto at = shelf.place.find (p.key()); at != shelf.place.end()) p.category = at->second;
    return arranged (kind, "All", std::move (out), unit);
}

// ------------------------------------------------- The person's arrangement
juce::String PresetBank::shelfOf (Kind k, const juce::String& unit) { return oldExtension (k).substring (1) + (k == Kind::FxUnit ? "/" + unit.upToFirstOccurrenceOf ("@", false, false) : juce::String()); }

juce::StringArray PresetBank::factoryCategories (Kind kind, const juce::String& unit)
{
    juce::StringArray out; const auto [defs, n] = bank (kind); juce::ignoreUnused (unit);
    if (kind == Kind::FxUnit) return { "Factory" };
    for (int i = 0; i < n; ++i)
    {
        const juce::String c (defs[i].category), parent = c.upToFirstOccurrenceOf ("/", false, false); out.addIfNotAlreadyThere (parent);
        if (parent != c && ! out.contains (c)) { int at = out.indexOf (parent) + 1; while (at < out.size() && out[at].startsWith (parent + "/")) ++at; out.insert (at, c); }        // each group's members together below it
    }
    int next = out.indexOf (juce::String (kPercussion) + "Kicks"); for (const char* c : { "Techno kicks", "Hard kicks" }) if (const int at = out.indexOf (juce::String (kPercussion) + c); at > next && next >= 0) out.move (at, ++next);      // added later, but they belong beside the other kicks
    return out;
}
bool PresetBank::isFactoryCategory (Kind k, const juce::String& name, const juce::String& unit) { return factoryCategories (k, unit).contains (name, true); }
juce::StringArray PresetBank::categories (Kind kind, const juce::String& unit) const
{
    auto out = factoryCategories (kind, unit); out.addArray (organiser.shelf (shelfOf (kind, unit)).categories);
    for (const auto& p : list (kind, unit)) if (p.category != "User") out.addIfNotAlreadyThere (p.category, true);                  // written into a preset by hand
    return out;
}
juce::Result PresetBank::checkName (Kind kind, const juce::String& name, const juce::String& unit) const
{
    if (name.isEmpty()) return juce::Result::fail ("A category needs a name.");
    if (name.length() > 40) return juce::Result::fail ("That name is too long.");
    if (name.containsAnyOf ("/\\\"<>")) return juce::Result::fail ("A name cannot contain / \\ \" < or >.");
    if (juce::StringArray { "All", "Favourites", "Favorites", "User" }.contains (name, true) || categories (kind, unit).contains (name, true)) return juce::Result::fail ("There is already a category called " + name + ".");
    return juce::Result::ok();
}
juce::Result PresetBank::addCategory (Kind kind, const juce::String& raw, const juce::String& unit)
{
    const auto name = raw.trim(); if (const auto r = checkName (kind, name, unit); r.failed()) return r;
    return organiser.change (shelfOf (kind, unit), [&] (Organiser::Shelf& s) { s.categories.add (name); }) ? juce::Result::ok() : juce::Result::fail ("Could not write the arrangement.");
}
juce::Result PresetBank::renameCategory (Kind kind, const juce::String& old, const juce::String& raw, const juce::String& unit)
{
    const auto name = raw.trim(); if (name == old) return juce::Result::ok();
    if (isFactoryCategory (kind, old, unit)) return juce::Result::fail ("The factory's categories keep their names.");
    if (! name.equalsIgnoreCase (old)) { if (const auto r = checkName (kind, name, unit); r.failed()) return r; } else if (name.isEmpty()) return juce::Result::fail ("A category needs a name.");
    juce::StringArray members; for (const auto& p : list (kind, unit)) if (p.category == old) members.add (p.key());
    return organiser.change (shelfOf (kind, unit), [&] (Organiser::Shelf& s)
    {
        if (const int i = s.categories.indexOf (old); i >= 0) s.categories.set (i, name); else s.categories.add (name);
        for (const auto& k : members) s.place[k] = name;
        if (auto o = s.order.extract (old); ! o.empty()) { o.key() = name; s.order.insert (std::move (o)); }
    }) ? juce::Result::ok() : juce::Result::fail ("Could not write the arrangement.");
}
juce::Result PresetBank::removeCategory (Kind kind, const juce::String& name, const juce::String& unit)
{
    if (isFactoryCategory (kind, name, unit)) return juce::Result::fail ("The factory's categories cannot be deleted.");
    std::vector<PresetInfo> members; for (const auto& p : list (kind, unit)) if (p.category == name) members.push_back (p);
    return organiser.change (shelfOf (kind, unit), [&] (Organiser::Shelf& s)
    {
        s.categories.removeString (name); s.order.erase (name);
        for (const auto& p : members) if (p.isFactory() || (p.home != name && p.home != "User")) s.place.erase (p.key()); else s.place[p.key()] = "User";
        for (auto it = s.place.begin(); it != s.place.end();) it = it->second == name ? s.place.erase (it) : std::next (it);                     // of presets that are not here at the moment
    }) ? juce::Result::ok() : juce::Result::fail ("Could not write the arrangement.");
}
juce::Result PresetBank::move (Kind kind, const PresetInfo& p, const juce::String& to, const juce::String& unit)
{
    if (p.isFactory() && to == "User") return juce::Result::fail ("Factory presets cannot go to User. It shows what you have made.");
    return organiser.change (shelfOf (kind, unit), [&] (Organiser::Shelf& s) { if (to == p.home || to.isEmpty()) s.place.erase (p.key()); else s.place[p.key()] = to; for (auto& [view, list_] : s.order) if (view != "All" && view != "User" && view != "Favourites" && view != to && ! to.startsWith (view + "/")) list_.removeString (p.key()); })
        ? juce::Result::ok() : juce::Result::fail ("Could not write the arrangement.");
}
bool PresetBank::hasOrder (Kind kind, const juce::String& view, const juce::String& unit) const { const auto& s = organiser.shelf (shelfOf (kind, unit)); return s.order.count (view) > 0; }
void PresetBank::setOrder (Kind kind, const juce::String& view, const juce::StringArray& keys, const juce::String& unit)
{
    organiser.change (shelfOf (kind, unit), [&] (Organiser::Shelf& s) { if (keys.isEmpty()) s.order.erase (view); else s.order[view] = keys; });
}
std::vector<PresetInfo> PresetBank::arranged (Kind kind, const juce::String& view, std::vector<PresetInfo> all, const juce::String& unit) const
{
    const auto& s = organiser.shelf (shelfOf (kind, unit)); const auto o = s.order.find (view); if (o == s.order.end()) return all;
    std::map<juce::String, int> rank; for (int i = 0; i < o->second.size(); ++i) rank[o->second[i]] = i;
    auto at = [&rank] (const PresetInfo& p) { const auto r = rank.find (p.key()); return r == rank.end() ? 1 << 30 : r->second; };                      // new ones come last
    std::stable_sort (all.begin(), all.end(), [&at] (const PresetInfo& a, const PresetInfo& b) { return at (a) < at (b); }); return all;
}
void PresetBank::follow (Kind kind, const juce::String& unit, const juce::String& oldKey, const juce::String& newKey) const
{
    organiser.change (shelfOf (kind, unit), [&] (Organiser::Shelf& s)
    {
        if (const auto p = s.place.find (oldKey); p != s.place.end()) { const auto c = p->second; s.place.erase (p); if (newKey.isNotEmpty()) s.place[newKey] = c; }
        for (auto& [view, list_] : s.order) if (const int i = list_.indexOf (oldKey); i >= 0) { if (newKey.isEmpty()) list_.remove (i); else list_.set (i, newKey); }
    });
}

bool PresetBank::load (Kind kind, const PresetInfo& info, const juce::String& unit)
{
    juce::ValueTree tree;
    if (info.isFactory()) tree = factoryTree (kind, info.factoryIndex, unit);
    else { const auto xml = juce::parseXML (info.file); const auto r = readable (xml.get()); trouble = r.failed() ? r.getErrorMessage() : juce::String(); if (r.failed()) return false; tree = juce::ValueTree::fromXml (*xml); }
    if (kind == Kind::Shape) if (auto s = tree.getChildWithName ("LfoShape"); s.isValid()) s.setProperty ("name", info.name, nullptr);
    if (kind == Kind::FilterShape) if (auto s = tree.getChildWithName ("FilterShape"); s.isValid()) s.setProperty ("name", info.name, nullptr);
    if (! tree.hasType ("HypertranceSynth")) return false;

    if (kind == Kind::Patch)
    {
        const bool has = hasPattern (info), clears = ! has && proc.sequenceState().owned;
        proc.beginEdit (has || clears ? Snapshot::everything : Snapshot::sound); proc.loadTree (tree, kind, unit); proc.presetName = info.name;
        if (has) loadSequence (info, tree); else if (clears) proc.clearSequence();
        proc.setSequenceOwned (has); return true;
    }
    proc.beginEdit (kind == Kind::Seq ? Snapshot::sequencer : Snapshot::sound);
    proc.loadTree (tree, kind, unit);
    if (kind == Kind::Seq) proc.markSequenceClean (info.name, SequenceFrom::library);
    return true;
}

int PresetBank::factoryPatternFor (const juce::String& patch)
{
    auto wanted = patch; for (const auto& [name, pattern] : factory::patternFor) if (patch == name) wanted = pattern;
    for (int i = 0; i < factoryCount (Kind::Seq); ++i) if (wanted == factory::seqs[i].name) return i;
    return -1;
}
bool PresetBank::hasPattern (const PresetInfo& patch) const { return patch.isFactory() ? factoryPatternFor (patch.name) >= 0 : patch.hasPattern; }
bool PresetBank::loadSequence (const PresetInfo& patch, const juce::ValueTree& file)
{
    if (! hasPattern (patch)) return false;
    proc.loadTree (patch.isFactory() ? factoryTree (Kind::Seq, factoryPatternFor (patch.name), {}) : file, Kind::Seq); proc.markSequenceClean (patch.name, SequenceFrom::sound); return true;
}
bool PresetBank::loadPattern (const PresetInfo& patch)
{
    juce::ValueTree tree; if (! patch.isFactory()) if (auto xml = juce::parseXML (patch.file)) tree = juce::ValueTree::fromXml (*xml);
    if (! hasPattern (patch) || (! patch.isFactory() && ! tree.isValid())) return false;
    proc.beginEdit (Snapshot::sequencer); return loadSequence (patch, tree);
}

static void putSequence (juce::ValueTree&, const Processor&);
static const juce::StringArray& kindIds() { static const juce::StringArray ids { "patch", "oscillators", "effects", "sequence", "effect", "project", "core", "sampler", "shape", "filterShape" }; return ids; }        // in the order of Kind

// A .hrt file is XML. Its first line says what it is, which layout it has (kStateVersion) and what kind of preset is in it.
static void head (juce::ValueTree& tree, Kind kind, const juce::String& name)
{
    tree.setProperty ("format", "hrt", nullptr); tree.setProperty ("kind", kindIds()[(int) kind], nullptr); tree.setProperty ("name", name, nullptr); if (! tree.hasProperty ("version")) tree.setProperty ("version", kStateVersion, nullptr);
}
juce::Result PresetBank::readable (const juce::XmlElement* xml)
{
    if (xml == nullptr || ! xml->hasTagName ("HypertranceSynth")) return juce::Result::fail ("This is not a preset of this synth, or it is damaged.");
    if (xml->getIntAttribute ("version", 1) > kStateVersion) return juce::Result::fail ("This preset was made with a newer version of the synth.");
    return juce::Result::ok();
}
bool PresetBank::hasOlderCopy (Kind kind, const PresetInfo& p, const juce::String&) const { return ! p.isFactory() && p.file.hasFileExtension (extension (kind)) && p.file.withFileExtension (oldExtension (kind)).existsAsFile(); }
juce::Result PresetBank::sendOut (Kind kind, const PresetInfo& p, const juce::File& to) const
{
    auto xml = juce::parseXML (p.file); if (const auto r = readable (xml.get()); r.failed()) return r;
    auto tree = juce::ValueTree::fromXml (*xml); tree.setProperty ("version", xml->getIntAttribute ("version", 1), nullptr); head (tree, kind, p.name); auto out = tree.createXml();
    return out != nullptr && out->writeTo (to) ? juce::Result::ok() : juce::Result::fail ("Could not write to " + to.getParentDirectory().getFullPathName());
}
juce::Result PresetBank::bringIn (const juce::File& from, juce::String& name, Kind& kind)
{
    auto xml = juce::parseXML (from); if (const auto r = readable (xml.get()); r.failed()) return r;
    int k = kindIds().indexOf (xml->getStringAttribute ("kind")); if (k < 0) for (int i = 0; i < kindIds().size(); ++i) if (i != (int) Kind::Session && from.hasFileExtension (oldExtension ((Kind) i))) { k = i; break; }
    if (k < 0 || k == (int) Kind::Session) return juce::Result::fail ("It is not clear what kind of preset this is.");
    kind = (Kind) k; auto tree = juce::ValueTree::fromXml (*xml); juce::String unit;
    if (kind == Kind::FxUnit) { const auto params = tree.getChildWithName ("Params"); for (int i = 0; i < fxEmpty && unit.isEmpty(); ++i) if (params.getNumProperties() > 0 && params.getPropertyName (0).toString().startsWith (fxType (i).prefix)) unit = fxType (i).prefix; if (unit.isEmpty()) return juce::Result::fail ("It is not clear which effect this preset is for."); }
    const auto dir = folder (kind, unit); if (auto r = dir.createDirectory(); r.failed()) return r;
    const auto base = cleanName (from.getFileNameWithoutExtension()); name = base; if (name.isEmpty()) name = "Preset";
    for (int i = 2; dir.getChildFile (name + extension (kind)).exists() || dir.getChildFile (name + oldExtension (kind)).exists(); ++i) name = base + " " + juce::String (i);      // never over one that is there
    tree.setProperty ("version", xml->getIntAttribute ("version", 1), nullptr); head (tree, kind, name);       // its own layout number stays, so that it is read the way it was meant
    auto out = tree.createXml(); return out != nullptr && out->writeTo (dir.getChildFile (name + extension (kind))) ? juce::Result::ok() : juce::Result::fail ("Could not write to " + dir.getFullPathName());
}
juce::Result PresetBank::save (Kind kind, const juce::String& rawName, const juce::String& category, const juce::String& tags, const juce::String& unit, bool withSequence)
{
    const auto name = cleanName (rawName);
    if (name.isEmpty()) return juce::Result::fail ("Type a name first.");
    auto tree = proc.saveTree (kind, unit); const bool sequence = kind == Kind::Patch && withSequence && ! proc.sequenceEmpty();
    if (sequence) putSequence (tree, proc);
    tree.setProperty ("category", category.trim().isEmpty() ? "User" : category.trim(), nullptr);
    tree.setProperty ("tags", tags, nullptr);
    const auto dir = folder (kind, unit);
    if (auto r = dir.createDirectory(); r.failed()) return r;
    const auto file = dir.getChildFile (name + extension (kind));
    head (tree, kind, name);
    auto xml = tree.createXml();
    if (xml == nullptr || ! xml->writeTo (file)) return juce::Result::fail ("Could not write to " + dir.getFullPathName());
    {   // it goes where the category says, also if one of this name was somewhere else before
        const auto c = category.trim(), k = "U/" + name;
        organiser.change (shelfOf (kind, unit), [&] (Organiser::Shelf& s) { s.place.erase (k); if (c.isNotEmpty() && c != "User" && ! isFactoryCategory (kind, c, unit)) s.categories.addIfNotAlreadyThere (c, true); });
    }
    if (kind == Kind::Patch) { proc.presetName = name; proc.markClean(); proc.setSequenceOwned (sequence); if (sequence) proc.markSequenceClean (name, SequenceFrom::sound); }
    if (kind == Kind::Seq) proc.markSequenceClean (name, SequenceFrom::library);
    return juce::Result::ok();
}

juce::Result PresetBank::rename (Kind kind, const PresetInfo& p, const juce::String& rawName, const juce::String& unit)
{
    const auto name = cleanName (rawName);
    if (p.isFactory()) return juce::Result::fail ("Factory presets cannot be renamed. Save a copy instead.");
    if (name.isEmpty()) return juce::Result::fail ("Type the new name first.");
    const auto target = p.file.getSiblingFile (name + p.file.getFileExtension());
    if (target == p.file) return juce::Result::ok();
    if (target.exists() || p.file.getSiblingFile (name + extension (kind)).exists() || p.file.getSiblingFile (name + oldExtension (kind)).exists()) return juce::Result::fail ("A preset with that name already exists.");
    if (! p.file.moveFileTo (target)) return juce::Result::fail ("Could not rename the file.");
    const bool star = isFavourite (kind, p.name); follow (kind, unit, p.key(), "U/" + name); if (star) { toggleFavourite (kind, p.name); toggleFavourite (kind, name); }
    const auto from = kind == Kind::Patch ? SequenceFrom::sound : SequenceFrom::library;
    if (kind == Kind::Patch && proc.presetName == p.name) proc.presetName = name;
    if ((kind == Kind::Patch || kind == Kind::Seq) && proc.sequenceState().from == from && proc.sequenceState().name == p.name) proc.renameSequence (name);
    return juce::Result::ok();
}

bool PresetBank::remove (Kind kind, const PresetInfo& p, const juce::String& unit)
{
    if (p.isFactory() || ! p.file.moveToTrash()) return false;
    bool twin = false; for (const auto& q : list (kind, unit)) twin = twin || q.name == p.name;          // a factory preset of the same name keeps the star
    follow (kind, unit, p.key(), {}); if (! twin && isFavourite (kind, p.name)) toggleFavourite (kind, p.name);
    return true;
}

int PresetBank::numberOf (const juce::String& patch) const
{
    for (int i = 0; i < factoryCount (Kind::Patch); ++i) if (patch == factory::patches[i].name) return i + 1;
    return 0;
}

bool PresetBank::step (int delta)
{
    const auto all = list (Kind::Patch);
    int at = -1;
    for (int i = 0; i < (int) all.size(); ++i) if (all[(size_t) i].name == proc.presetName) { at = i; break; }
    const int n = (int) all.size();
    const int next = at < 0 ? (delta > 0 ? 0 : n - 1) : (at + delta + n) % n;
    return load (Kind::Patch, all[(size_t) next]);
}

bool PresetBank::stepPattern (int delta)
{
    const auto all = list (Kind::Seq); const int n = (int) all.size(); if (n == 0) return false;
    const auto& now = proc.sequenceState(); int at = -1;
    if (now.from == SequenceFrom::library) for (int i = 0; i < n; ++i) if (all[(size_t) i].name == now.name) { at = i; break; }
    if (now.from == SequenceFrom::sound) if (const int k = factoryPatternFor (now.name); k >= 0) for (int i = 0; i < n; ++i) if (all[(size_t) i].factoryIndex == k) { at = i; break; }
    return load (Kind::Seq, all[(size_t) (at < 0 ? (delta > 0 ? 0 : n - 1) : (at + delta + n) % n)]);
}
static void putSequence (juce::ValueTree& tree, const Processor& proc)      // in the form that versions 1 and 2 used, so that a pattern preset and a patch read the same way
{
    const auto seq = proc.saveTree (Kind::Seq); auto params = tree.getChildWithName ("Params"); const auto more = seq.getChildWithName ("Params");
    for (int i = 0; i < more.getNumProperties(); ++i) params.setProperty (more.getPropertyName (i), more[more.getPropertyName (i)], nullptr);
    if (const auto old = tree.getChildWithName ("Pattern"); old.isValid()) tree.removeChild (old, nullptr);
    tree.appendChild (seq.getChildWithName ("Pattern").createCopy(), nullptr); tree.setProperty ("withSequence", true, nullptr);
}
juce::Result PresetBank::storeSequence (const PresetInfo& p)
{
    if (p.isFactory()) return juce::Result::fail ("Factory sounds cannot be changed.");
    if (proc.sequenceEmpty()) return juce::Result::fail ("There are no notes to keep.");
    auto xml = juce::parseXML (p.file); auto tree = xml != nullptr ? juce::ValueTree::fromXml (*xml) : juce::ValueTree(); if (! tree.hasType ("HypertranceSynth")) return juce::Result::fail ("That file could not be read.");
    putSequence (tree, proc); head (tree, Kind::Patch, p.name); xml = tree.createXml(); if (xml == nullptr || ! xml->writeTo (p.file.withFileExtension (extension (Kind::Patch)))) return juce::Result::fail ("Could not write the file.");
    if (p.name == proc.presetName) { proc.setSequenceOwned (true); proc.markSequenceClean (p.name, SequenceFrom::sound); }
    return juce::Result::ok();
}

static juce::String favouriteKey (Kind k) { return "favourites" + PresetBank::oldExtension (k).replaceCharacter ('.', '_'); }

bool PresetBank::isFavourite (Kind k, const juce::String& name) const
{
    return juce::StringArray::fromLines (proc.settings().getValue (favouriteKey (k))).contains (name);
}
void PresetBank::toggleFavourite (Kind k, const juce::String& name)
{
    auto all = juce::StringArray::fromLines (proc.settings().getValue (favouriteKey (k)));
    if (all.contains (name)) all.removeString (name); else all.add (name);
    all.removeEmptyStrings();
    proc.settings().setValue (favouriteKey (k), all.joinIntoString ("\n"));
    proc.settings().saveIfNeeded();
}
} // namespace ht
