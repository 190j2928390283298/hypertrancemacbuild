#include "Presets.h"
#include "FactoryPresets.h"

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
                                      "corex", "corey", "core", "coretune" };
    const juce::StringArray laneTokens { "on", "notes", "vel", "gate", "prob", "rat", "smod" };

    juce::String cleanName (const juce::String& s) { return juce::File::createLegalFileName (s.trim()).substring (0, 60); }
}

int PresetBank::factoryCount (Kind k) { return bank (k).second; }

juce::ValueTree PresetBank::factoryTree (Kind kind, int index, const juce::String& unit, juce::StringArray* problems)
{
    const auto& def = bank (kind).first[index];
    juce::ValueTree tree ("HypertranceSynth"), params ("Params"), pattern ("Pattern");
    int slot = 1;
    auto complain = [&] (const juce::String& t) { if (problems != nullptr) problems->add (juce::String (def.name) + ": " + t); };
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

    const juce::String body (def.body);
    for (const auto& token : juce::StringArray::fromTokens (body, " ", {}))
    {
        if (token.isEmpty()) continue;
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
                const juce::StringArray types { "dist", "eq", "flt", "cho", "fla", "pha", "dly", "rev", "cmp", "wid" }; if (id < 0) id = types.indexOf (val);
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
        else complain (token);
    }
    if (kind == Kind::Patch)
    {
        // Every factory patch offers the same four performance macros. Drums swap the last two for grit and tuning.
        const bool drum = juce::String (def.category).startsWith (kPercussion), hasUnison = body.contains ("o1_uni") || body.contains ("o2_uni");
        route (12, dCut1, 0.45f, 0);
        route (13, dRevMix, 0.5f, 0);
        if (drum) { route (14, body.contains ("fx_dist_on=1") ? dDist : dDrive1, 0.45f, 0); route (15, dPitch, 0.5f, 0); }
        else      { route (14, hasUnison ? dDetune : dDrive1, 0.45f, 0);                     route (15, dDelayMix, 0.5f, 0); }
    }
    tree.appendChild (params, nullptr);
    tree.appendChild (pattern, nullptr);
    return tree;
}

juce::String PresetBank::extension (Kind k)
{
    switch (k)
    {
        case Kind::Osc:         return ".htosc";
        case Kind::FxChainKind: return ".htfx";
        case Kind::FxUnit:      return ".htunit";
        case Kind::Core:        return ".htcore";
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
        p.category = kind == Kind::FxUnit ? "Factory" : defs[i].category;
        p.author = "Factory";
        p.tags = juce::StringArray::fromTokens (defs[i].tags, ",", {});
        p.factoryIndex = i;
        out.push_back (p);
    }
    for (const auto& f : folder (kind, unit).findChildFiles (juce::File::findFiles, true, "*" + extension (kind)))
        if (auto xml = juce::parseXML (f))
        {
            PresetInfo p;
            p.name = f.getFileNameWithoutExtension();
            p.category = xml->getStringAttribute ("category", "User");
            p.author = "User";
            p.tags = juce::StringArray::fromTokens (xml->getStringAttribute ("tags"), ",", {});
            p.tags.trim();
            p.tags.removeEmptyStrings();
            p.file = f;
            if (const auto* params = xml->getChildByName ("Params"); kind == Kind::Patch && params != nullptr && xml->getChildByName ("Pattern") != nullptr)
                p.hasPattern = params->getDoubleAttribute ("seq_mode") > 0.5;
            out.push_back (p);
        }
    return out;
}

bool PresetBank::load (Kind kind, const PresetInfo& info, const juce::String& unit)
{
    juce::ValueTree tree;
    if (info.isFactory()) tree = factoryTree (kind, info.factoryIndex, unit);
    else if (auto xml = juce::parseXML (info.file)) tree = juce::ValueTree::fromXml (*xml);
    if (! tree.hasType ("HypertranceSynth")) return false;

    proc.beginEdit (kind != Kind::Seq);
    proc.loadTree (tree, kind, unit);
    if (kind == Kind::Patch) proc.presetName = info.name;
    return true;
}

PresetInfo PresetBank::patternNamed (const juce::String& name) const
{
    auto wanted = name;
    for (const auto& [patch, pattern] : factory::patternFor) if (name == patch) wanted = pattern;
    for (const auto& s : list (Kind::Seq)) if (s.name == wanted) return s;
    return {};
}
bool PresetBank::hasPattern (const PresetInfo& patch) const { return patch.hasPattern || patternNamed (patch.name).name.isNotEmpty(); }
bool PresetBank::loadPattern (const PresetInfo& patch)
{
    if (patch.hasPattern) return load (Kind::Seq, patch);         // the old file holds everything a sequencer preset does
    const auto s = patternNamed (patch.name);
    return s.name.isNotEmpty() && load (Kind::Seq, s);
}

juce::Result PresetBank::save (Kind kind, const juce::String& rawName, const juce::String& category, const juce::String& tags, const juce::String& unit)
{
    const auto name = cleanName (rawName);
    if (name.isEmpty()) return juce::Result::fail ("Type a name first.");
    auto tree = proc.saveTree (kind, unit);
    tree.setProperty ("category", category.trim().isEmpty() ? "User" : category.trim(), nullptr);
    tree.setProperty ("tags", tags, nullptr);
    const auto dir = folder (kind, unit);
    if (auto r = dir.createDirectory(); r.failed()) return r;
    const auto file = dir.getChildFile (name + extension (kind));
    auto xml = tree.createXml();
    if (xml == nullptr || ! xml->writeTo (file)) return juce::Result::fail ("Could not write to " + dir.getFullPathName());
    if (kind == Kind::Patch) { proc.presetName = name; proc.markClean(); }
    return juce::Result::ok();
}

juce::Result PresetBank::rename (const PresetInfo& p, const juce::String& rawName)
{
    const auto name = cleanName (rawName);
    if (p.isFactory()) return juce::Result::fail ("Factory presets cannot be renamed. Save a copy instead.");
    if (name.isEmpty()) return juce::Result::fail ("Type the new name first.");
    const auto target = p.file.getSiblingFile (name + p.file.getFileExtension());
    if (target == p.file) return juce::Result::ok();
    if (target.exists()) return juce::Result::fail ("A preset with that name already exists.");
    return p.file.moveFileTo (target) ? juce::Result::ok() : juce::Result::fail ("Could not rename the file.");
}

bool PresetBank::remove (const PresetInfo& p) { return ! p.isFactory() && p.file.moveToTrash(); }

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

static juce::String favouriteKey (Kind k) { return "favourites" + PresetBank::extension (k).replaceCharacter ('.', '_'); }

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
