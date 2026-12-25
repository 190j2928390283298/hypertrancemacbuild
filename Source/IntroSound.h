// Procedural sound design for the opening animation. The cue times are shared
// with ui/Intro.cpp so picture and sound stay in sync.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>

namespace ht::intro
{
constexpr double kBoot = 0.0, kFlight = 0.95, kImpact = 2.50, kDoors = 4.25, kEnd = 5.15, kSoundLength = 6.2;

juce::AudioBuffer<float> renderSound (double sampleRate);
}
