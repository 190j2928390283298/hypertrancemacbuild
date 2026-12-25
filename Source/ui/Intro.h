// Opening animation. draw() is a pure function of time, so frames can be
// rendered offline; the cue times come from IntroSound.h.
#pragma once
#include "../IntroSound.h"
#include "Theme.h"

namespace ht
{
class Intro : public juce::Component
{
public:
    // onReveal fires when the doors start to open, onFinished when the overlay can go.
    Intro (std::function<void()> onSkip, std::function<void()> onFinished);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override       { skip(); }
    bool keyPressed (const juce::KeyPress&) override        { skip(); return true; }
    static void draw (juce::Graphics&, float width, float height, double time);

private:
    std::function<void()> onSkip, onFinished;
    double startMs = 0, now = 0;
    bool skipped = false;
    juce::VBlankAttachment vblank;
    void advance();
    void skip();
    static void scene (juce::Graphics&, float, float, double);
};
} // namespace ht
