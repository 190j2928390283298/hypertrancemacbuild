// One-sentence tooltips, looked up by parameter ID.
#pragma once
#include <juce_core/juce_core.h>

namespace ht
{
inline juce::String helpFor (const juce::String& id)
{
    static const std::map<juce::String, juce::String> exact
    {
        { "sync", "Hard sync: oscillator 2 restarts with every cycle of oscillator 1. Raise the pitch of oscillator 2 to hear it." },
        { "fm", "Oscillator 2 modulates the phase of oscillator 1. Works even when oscillator 2 is switched off." },
        { "ring", "Blends oscillator 1 towards oscillator 1 multiplied by oscillator 2." },
        { "sub_level", "Level of the sub oscillator below the played note." },
        { "sub_oct", "How far below the played note the sub sits." }, { "sub_wave", "Sub waveform." },
        { "noise_level", "Noise level, mixed in before the filters." }, { "noise_colour", "Noise tone, from dull rumble to white." },
        { "analog", "Slow random pitch drift for each voice." },
        { "routing", "Serial runs filter 1 into filter 2. Parallel feeds both and adds the results." },
        { "vel_amp", "How strongly key velocity changes loudness." }, { "volume", "Output level, after the effects." },
        { "voice_mode", "Poly plays chords. Mono retriggers each note. Legato slides between overlapping notes without retriggering." },
        { "polyphony", "Maximum voices. Lower it to save CPU." }, { "glide", "Time to slide from one note to the next." },
        { "bend", "Pitch wheel range in semitones." },
        { "quality", "Oversampling. 2x suits most work; 4x is cleanest for FM, sync and heavy filter drive." },
        { "e3_loop", "Repeats attack, hold and decay while the key is held." },
        { "fx_dly_pp", "Bounces the repeats between left and right." }, { "fx_dly_div", "Delay length in musical time." },
        { "fx_dly_time", "Delay length when Sync is off." }, { "fx_wid_haas", "Delays the right channel for extra width. Check in mono: some notes may thin out." },
        { "fx_wid_width", "0% is mono, 100% unchanged, 200% widest." }, { "fx_rev_damp", "How quickly the highs fade in the tail." },
        { "seq_mode", "Sequencer plays the grid from each held note. Arpeggiator steps through the held chord." },
        { "seq_rate", "Length of one step." }, { "seq_steps", "Steps before the pattern repeats." },
        { "seq_swing", "Delays every second step for a shuffled feel." }, { "seq_dir", "Playback order. As played affects the arpeggiator only." },
        { "seq_oct", "Repeats the pattern over this many octaves." }, { "seq_trans", "Shifts every note, in semitones." },
        { "seq_key", "Root of the scale." }, { "seq_scale", "Moves every note to the nearest one in this scale." },
        { "seq_latch", "Keeps playing after you release the keys." }, { "seq_gate", "Scales the length of every step." },
    };
    if (const auto it = exact.find (id); it != exact.end()) return it->second;

    static const std::pair<const char*, const char*> endings[] =
    {
        { "_table", "Wavetable. Choose User for one you imported or drew." }, { "_pos", "Position in the wavetable. Drag the display up or down, or modulate it." },
        { "_level", "Oscillator level." }, { "_pan", "Left and right placement." }, { "_oct", "Pitch in octaves." }, { "_semi", "Pitch in semitones." },
        { "_fine", "Pitch in cents." }, { "_phase", "Where in the cycle each note starts." }, { "_rand", "Randomises the start phase. Set to 0 for identical, punchy attacks." },
        { "_uni", "Number of stacked voices." }, { "_detune", "Pitch spread between the stacked voices." }, { "_spread", "Stereo width of the stacked voices." },
        { "_blend", "Balance between the centre voice and the detuned sides." },
        { "_cutoff", "Cutoff frequency." }, { "_res", "Emphasis around the cutoff." }, { "_env", "How far envelope 2 moves the cutoff, up or down." },
        { "_key", "Makes the cutoff follow the keyboard." }, { "_drive", "Adds saturation." }, { "_retrig", "Restarts the LFO with every note. When off, all voices share one LFO." },
        { "_div", "Rate in musical time." }, { "_sync", "Follows the host tempo." }, { "_hold", "Time held at full level before the decay." },
        { "_amt", "Modulation amount. The middle is zero." }, { "_via", "Scales the amount with a second source, such as the mod wheel." },
        { "_src", "What does the modulating." }, { "_dst", "What gets modulated." },
        { "_mix", "Balance of dry and processed sound." }, { "_fb", "Feedback." }, { "_depth", "Sweep depth." }, { "_rate", "Speed." },
        { "_thr", "Level where compression starts." }, { "_ratio", "How firmly peaks are reduced." }, { "_att", "How quickly it clamps down." }, { "_rel", "How quickly it lets go." },
        { "_gain", "Level added after compression." }, { "_size", "Room size." }, { "_decay", "Time for the tail to fade by 60 dB." }, { "_tone", "Brightness." },
        { "_a", "Attack: time to reach full level." }, { "_d", "Decay: time to fall to the sustain level." }, { "_s", "Sustain: level while the key is held." },
        { "_r", "Release: time to fade after the key is let go." }, { "_delay", "Wait or fade-in time before it takes effect." },
    };
    for (const auto& [end, help] : endings) if (id.endsWith (end)) return help;
    return {};
}
} // namespace ht
