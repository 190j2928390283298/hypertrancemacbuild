// Whose keyboard is it? The host's, unless something in this window is being typed into.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace ht
{
void giveKeyboardToHost (juce::Component& editor);        // safe to call at any time, also when the host has it already
}
