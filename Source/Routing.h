// Every modulation route is one set of plugin parameters: mxN_src, _via, _dst, _amt and _pol.
// The cables, the router and the knob menus all edit routes through these functions, so
// there is exactly one source of truth and it is the one the audio engine reads.
#pragma once
#include "PluginProcessor.h"

namespace ht::routing
{
struct Route
{
    int src = 0, via = 0, dst = 0, pol = 0;
    float amt = 0;
    bool active() const    { return src > 0 && dst > 0; }
    bool isBipolar() const { return pol == bipolar || (pol == asSource && sourceIsBipolar (src)); }
};

juce::String id (int slot, const char* field);            // slot counts from 0
Route get (const Processor&, int slot);
int count (const Processor&);
int find (const Processor&, int src, int dst);            // slot that joins the two, or -1
int freeSlot (const Processor&);                          // -1 when all routes are in use

// Each of these is one undo step.
enum class Result { ok, duplicate, full, invalid };
Result connect (Processor&, int src, int dst, int& slot, float amount = 0.25f);
Result reroute (Processor&, int slot, int src, int dst);
void disconnect (Processor&, int slot);
void invert (Processor&, int slot);
void togglePolarity (Processor&, int slot);

juce::String percent (float amount);                      // "+25%"
juce::String range (int dst, float amount);               // "+3.0 st", "+2.0 oct", or empty
juce::String describe (const Processor&, const Route&);                   // "LFO 1 > Cutoff 1  +25% (+2.0 oct)"
} // namespace ht::routing
