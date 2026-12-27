#include "Routing.h"

namespace ht::routing
{
juce::String id (int slot, const char* field) { return "mx" + juce::String (slot + 1) + "_" + field; }

Route get (const Processor& p, int slot)
{
    if (slot < 0 || slot >= kNumMatrix) return {};
    const auto& q = p.routeParams[slot];
    return { (int) q[0]->load(), (int) q[1]->load(), (int) q[2]->load(), (int) q[3]->load(), q[4]->load() };
}

int count (const Processor& p) { int n = 0; for (int i = 0; i < kNumMatrix; ++i) n += get (p, i).active(); return n; }

int find (const Processor& p, int src, int dst)
{
    for (int i = 0; i < kNumMatrix; ++i) if (const auto r = get (p, i); r.src == src && r.dst == dst) return i;
    return -1;
}

int freeSlot (const Processor& p)
{
    for (int i = 0; i < kNumMatrix; ++i) if (const auto r = get (p, i); r.src == 0 && r.dst == 0) return i;
    for (int i = 0; i < kNumMatrix; ++i) if (! get (p, i).active()) return i;        // half-filled routes do nothing, so they can be reused
    return -1;
}

static bool valid (int src, int dst) { return src > 0 && src < choices::sources().size() && dst > 0 && dst < (int) kNumDests; }

Result connect (Processor& p, int src, int dst, int& slot, float amount)
{
    if (! valid (src, dst)) return Result::invalid;
    if (slot = find (p, src, dst); slot >= 0) return Result::duplicate;
    if (slot = freeSlot (p); slot < 0) return Result::full;
    p.beginEdit();
    p.setValue (id (slot, "via"), 0);
    p.setValue (id (slot, "pol"), 0);
    p.setValue (id (slot, "amt"), amount);
    p.setValue (id (slot, "dst"), (float) dst);
    p.setValue (id (slot, "src"), (float) src);
    return Result::ok;
}

Result reroute (Processor& p, int slot, int src, int dst)
{
    if (! valid (src, dst) || slot < 0) return Result::invalid;
    if (const int other = find (p, src, dst); other >= 0) return other == slot ? Result::ok : Result::duplicate;
    p.beginEdit();
    p.setValue (id (slot, "src"), (float) src);
    p.setValue (id (slot, "dst"), (float) dst);
    return Result::ok;
}

void disconnect (Processor& p, int slot)
{
    if (slot < 0) return;
    p.beginEdit();
    for (auto* f : { "src", "dst", "via", "amt", "pol" }) p.setValue (id (slot, f), 0);
}

void invert (Processor& p, int slot)
{
    if (slot < 0) return;
    p.beginEdit();
    p.setValue (id (slot, "amt"), -get (p, slot).amt);
}

void togglePolarity (Processor& p, int slot)
{
    if (slot < 0) return;
    const auto r = get (p, slot);
    const bool wanted = ! r.isBipolar();
    p.beginEdit();
    p.setValue (id (slot, "pol"), (float) (wanted == sourceIsBipolar (r.src) ? asSource : wanted ? bipolar : unipolar));
}

juce::String percent (float a) { const int v = juce::roundToInt (a * 100); return (v > 0 ? "+" : "") + juce::String (v) + "%"; }

juce::String range (int dst, float a)
{
    auto text = [] (float v, const char* unit) { return (v > 0 ? "+" : "") + juce::String (v, std::abs (v) < 1 ? 2 : 1) + " " + unit; };
    switch (dst)                                          // the same scaling the engine applies
    {
        case dPitch: case dPitch1: case dPitch2:             return text (a * std::abs (a) * 48.0f, "st");
        case dCut1: case dCut2: case dCut12: case dFxCut:    return text (a * 8.0f, "oct");
        case dLfo1: case dLfo2: case dLfo3:                            return text (a * 4.0f, "oct");
        default: return {};
    }
}

juce::String describe (const Processor& p, const Route& r)
{
    const auto span = range (r.dst, r.amt);
    return choices::sources()[r.src] + " > " + p.destName (r.dst) + "  " + percent (r.amt) + (span.isEmpty() ? juce::String() : " (" + span + ")")
         + (r.via > 0 ? ", via " + choices::sources()[r.via] : juce::String());
}
} // namespace ht::routing
