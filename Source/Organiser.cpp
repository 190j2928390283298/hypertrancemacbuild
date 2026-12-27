#include "Organiser.h"
#include "Presets.h"

namespace ht
{
juce::File Organiser::file() { return PresetBank::folder (Kind::Patch).getSiblingFile ("Organisation.xml"); }

void Organiser::read()
{
    const auto f = file(); const auto when = f.getLastModificationTime(); const auto length = f.existsAsFile() ? f.getSize() : 0;
    if (when == stamp && length == size) return;
    stamp = when; size = length; shelves.clear();
    const auto xml = length > 0 ? juce::parseXML (f) : nullptr; if (xml == nullptr) return;
    for (const auto* s : xml->getChildWithTagNameIterator ("Shelf"))
    {
        auto& to = shelves[s->getStringAttribute ("kind")];
        for (const auto* c : s->getChildWithTagNameIterator ("Category")) if (const auto n = c->getStringAttribute ("name").trim(); n.isNotEmpty()) to.categories.addIfNotAlreadyThere (n, true);
        for (const auto* c : s->getChildWithTagNameIterator ("Place")) to.place[c->getStringAttribute ("preset")] = c->getStringAttribute ("in");
        for (const auto* c : s->getChildWithTagNameIterator ("Order")) { auto& list = to.order[c->getStringAttribute ("view")]; for (const auto* p : c->getChildWithTagNameIterator ("Item")) list.add (p->getStringAttribute ("preset")); }
    }
}
bool Organiser::write() const
{
    juce::XmlElement xml ("Organisation"); xml.setAttribute ("version", 1);
    for (const auto& [kind, s] : shelves)
    {
        if (s.categories.isEmpty() && s.place.empty() && s.order.empty()) continue;
        auto* e = xml.createNewChildElement ("Shelf"); e->setAttribute ("kind", kind);
        for (const auto& c : s.categories) e->createNewChildElement ("Category")->setAttribute ("name", c);
        for (const auto& [p, c] : s.place) { auto* q = e->createNewChildElement ("Place"); q->setAttribute ("preset", p); q->setAttribute ("in", c); }
        for (const auto& [v, list] : s.order) { auto* q = e->createNewChildElement ("Order"); q->setAttribute ("view", v); for (const auto& p : list) q->createNewChildElement ("Item")->setAttribute ("preset", p); }
    }
    const auto f = file(); if (f.getParentDirectory().createDirectory().failed()) return false;
    juce::TemporaryFile temp (f); return xml.writeTo (temp.getFile()) && temp.overwriteTargetFileWithTemporary();        // never half a file
}
const Organiser::Shelf& Organiser::shelf (const juce::String& kind) { read(); return shelves[kind]; }
bool Organiser::change (const juce::String& kind, const std::function<void (Shelf&)>& f)
{
    read(); f (shelves[kind]); const bool ok = write(); stamp = file().getLastModificationTime(); size = file().getSize(); return ok;
}
} // namespace ht
