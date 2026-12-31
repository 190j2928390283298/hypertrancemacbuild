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
        { "ring", "Blends oscillator 1 toward oscillator 1 multiplied by oscillator 2." },
        { "sub_level", "Level of the sub oscillator below the played note." },
        { "sub_oct", "How far below the played note the sub sits." }, { "sub_wave", "Sub waveform." },
        { "noise_level", "Noise level, mixed in before the filters." }, { "noise_colour", "Noise tone, from dull rumble to white." },
        { "o1_out", "Core + FX sends oscillator 1 through Engine Core and the effects. Direct out sends it straight to the output." }, { "o2_out", "Core + FX sends oscillator 2 through Engine Core and the effects. Direct out sends it straight to the output." },
        { "sub_out", "FX sends the sub through Engine Core and the effects. OUT sends it straight to the output." }, { "noise_out", "FX sends the noise through Engine Core and the effects. OUT sends it straight to the output." },
        { "smp_out", "Core + FX sends the sampler through Engine Core and the effects. Direct out sends it straight to the output." },
        { "analog", "Slow random pitch drift for each voice." },
        { "routing", "Serial runs filter 1 into filter 2. Parallel feeds both and adds the results." },
        { "vel_amp", "How strongly key velocity changes loudness." }, { "volume", "Output level, after the effects." },
        { "voice_mode", "Poly plays chords. Mono retriggers each note. Legato slides between overlapping notes without retriggering." },
        { "polyphony", "Maximum voices. Lower it to save CPU." }, { "glide", "Time to slide from one note to the next." },
        { "bend", "Pitch wheel range in semitones." },
        { "quality", "Oversampling. 2x suits most work; 4x is cleanest for FM, sync and heavy filter drive." },
        { "core_on", "Switches Engine Core on. When off it costs nothing and the sound passes through untouched." },
        { "core_x", "Character, from hollow through vocal and metallic to resonant. The same as dragging the sphere sideways." },
        { "core_y", "Strength: sharper resonances, more saturation and feedback, less of the plain sound. The same as dragging the sphere up." },
        { "core_amount", "How far the whole engine departs from the plain sound." }, { "core_mix", "Balance of the plain sound and the engine." },
        { "core_tune", "Moves every resonance up or down, in semitones." }, { "core_track", "At 100% the resonances follow the notes you play. At 0% they stay where they are, like the body of an instrument." },
        { "core_feedback", "Sends the output back through a short delay tuned to the note. Rings, honks and screams at high settings." },
        { "core_drive", "Saturates each resonance on its own, so chords stay clear." }, { "core_body", "Keeps the untouched low end below about 115 Hz. Turn it up for basses." },
        { "core_tone", "Darker to the left, brighter to the right." }, { "core_spread", "Tunes the two sides slightly apart for width." },
        { "core_motion", "Moves X and Y around their setting. The trail on the sphere shows the path." }, { "core_rate", "Speed of the movement." }, { "core_div", "Length of one round in musical time." },
        { "core_sync", "Ties the movement to the host tempo." }, { "core_orbit", "The path of the movement." }, { "core_out", "Level of the engine's output." },
        { "core_place", "Before effects: the effects work on the shaped sound. After effects: the engine also shapes echoes and reverb." },
        { "fx_dist_drive", "How hard the sound is pushed into the distortion." }, { "fx_dist_bias", "Shifts the sound off center before it is distorted, which adds even harmonics." }, { "fx_dist_thr", "Where the distortion starts. Lower values distort quiet parts too; the level is made up afterwards." },
        { "fx_dist_out", "Level after the distortion. The types are already matched to each other." }, { "fx_dist_os", "Oversampling. Higher settings remove harsh digital tones at high Drive and cost more CPU." },
        { "smp_on", "Switches the sampler on. Off, it is silent and costs nothing." },
        { "smp_mode", "One-shot plays the sample to its end, however briefly the key is held. Hold loop repeats a part of it until you let go. Granular builds a texture from many short pieces." },
        { "smp_level", "Level of the sampler, next to both oscillators." }, { "smp_pan", "Left and right placement of the sampler." }, { "smp_oct", "Pitch of the sampler in octaves." }, { "smp_semi", "Pitch of the sampler in semitones." }, { "smp_fine", "Pitch of the sampler in cents." },
        { "smp_track", "At 100% the pitch follows the keys. At 0% every key plays the sample at its own pitch, for drums, chops and loops. The Keytracking switch goes from one to the other." },
        { "smp_pos", "Where a note begins, between the start and end markers. In granular mode, where grains are taken from. Can be modulated." },
        { "smp_xfade", "Blends the end of the loop into its beginning. Turn it up if you hear a click or a bump." }, { "smp_pingpong", "The loop runs forwards, then backwards." }, { "smp_reverse", "Plays the sample from end to start." },
        { "smp_tail", "What happens when the key is let go: the loop keeps repeating while the sound fades, or the rest of the sample plays." },
        { "smp_route", "Through the same filters as the oscillators, or straight to the effects." }, { "smp_layer", "What happens where zones overlap: all of them play, or a different one each time." },
        { "smp_uni", "Stacked voices of the sampler, apart from the unison of the oscillators." }, { "smp_detune", "Pitch spread between the stacked voices." }, { "smp_spread", "Stereo width of the stacked voices." }, { "smp_blend", "Balance between the center voice and the detuned sides." },
        { "smp_uni_pos", "Each stacked voice starts, or takes its grains, somewhere slightly different." }, { "smp_uni_pitch", "A random pitch of its own for each stacked voice, new with every note." },
        { "smp_size", "Length of one grain. Short grains buzz, long ones flow." }, { "smp_dens", "How many grains start each second. More of them make a denser cloud and cost more CPU." }, { "smp_sync", "Starts grains in musical time." }, { "smp_div", "Time between grains, in musical time." },
        { "smp_spray", "How far from the position grains may be taken, at random." }, { "smp_grain_pitch", "Random pitch for each grain, up to two octaves." }, { "smp_grain_pan", "Random place in the stereo picture for each grain." }, { "smp_jitter", "Makes the time between grains uneven." },
        { "smp_window", "How each grain fades in and out. Strike starts suddenly, Swell ends suddenly." }, { "smp_speed", "How fast the position travels through the sample by itself. 0 freezes it, negative values go backwards." }, { "smp_dir", "Whether grains play forwards, backwards or either way at random." },
        { "smp_start", "Where playback starts in the recording." }, { "smp_end", "Where playback ends in the recording." }, { "smp_loop_from", "Start of the part that repeats." }, { "smp_loop_to", "End of the part that repeats." },
        { "l1_phase", "Where in the cycle a note starts." }, { "l1_mode", "Loop repeats. Once runs through one time with each note, like an envelope, and stays at the end. Back and forth turns round at each end." }, { "l1_delay", "Time for the LFO to reach its full strength after a note starts." },
        { "l2_phase", "Where in the cycle a note starts." }, { "l2_mode", "Loop repeats. Once runs through one time with each note, like an envelope, and stays at the end. Back and forth turns round at each end." }, { "l2_delay", "Time for the LFO to reach its full strength after a note starts." },
        { "l3_phase", "Where in the cycle a note starts." }, { "l3_mode", "Loop repeats. Once runs through one time with each note, like an envelope, and stays at the end. Back and forth turns round at each end." }, { "l3_delay", "Time for the LFO to reach its full strength after a note starts." },
        { "e3_loop", "Repeats attack, hold and decay while the key is held." },
        { "fx_dly_pp", "Bounces the repeats between left and right." }, { "fx_dly_div", "Delay length in musical time." },
        { "fx_dly_time", "Delay length when Sync is off." }, { "fx_wid_haas", "Delays the right channel for extra width. Check in mono: some notes may thin out." },
        { "fx_wid_width", "0% is mono, 100% unchanged, 200% widest." }, { "fx_rev_damp", "How quickly the highs fade in the tail." },
        { "fx_peq_scale", "Scales the gain of all bands at once. 0% is flat, 200% twice as much." }, { "fx_peq_out", "Loudness after the EQ." },
        { "fx_rev_type", "The kind of reverb. Each is built in its own way; Convolution uses the recorded sound of a real space or object." }, { "fx_rev_pre", "How long the reverb waits before it begins. Keeps the note itself clear." },
        { "fx_rev_width", "0% is mono, 100% as it is, 200% widest. Only the reverb changes." }, { "fx_rev_out", "Loudness of the reverb. The dry sound is not touched." },
        { "fx_rev_bal", "Between the first reflections and the tail. In the middle both are at full level." }, { "fx_rev_start", "Where in the recording the impulse response begins." }, { "fx_rev_end", "Where it ends. A shorter response is a tighter reverb and costs less." },
        { "fx_rev_norm", "Brings every impulse response to the same loudness. Off: as loud as it was recorded." }, { "fx_rev_rev", "Plays the impulse response backward, so that the reverb swells up." }, { "fx_rev_pitch", "How far Shimmer moves the tail each time around." },
        { "fx_flt_type", "The kind of filter." }, { "fx_flt_morph", "Glides between filters, vowels or shapes. Made to be moved: drag an LFO, an envelope or a macro onto it." }, { "fx_flt_slope", "How steep the filters are." },
        { "fx_flt_depth", "How strongly the curve is applied. 100% is as drawn, 0% leaves the sound alone, 200% doubles it." }, { "fx_flt_smooth", "Rounds off the fine detail of the shape. For a comb: how quickly the highs fade." },
        { "fx_rev_lg", "Lowers or raises the reverb below 250 Hz. The dry sound is not touched." }, { "fx_rev_mg", "Lowers or raises the reverb around 1 kHz. The dry sound is not touched." }, { "fx_rev_hg", "Lowers or raises the reverb above 4 kHz. The dry sound is not touched." },
        { "fx_cmp_mode", "Classic is one compressor for the whole sound. Multiband has one each for lows, mids and highs. OTT also lifts what is quiet in each band, for a dense, bright, in-your-face sound." },
        { "fx_cmp_depth", "How much of the OTT effect there is, in one knob: all bands, up and down together." },
        { "fx_cmp_up", "Lifts what is quiet in each band. Brings out tails and detail." }, { "fx_cmp_down", "Holds down what is loud in each band." },
        { "fx_cmp_lx", "Where the low band ends and the mid band begins." }, { "fx_cmp_hx", "Where the mid band ends and the high band begins." },
        { "fx_cmp_la", "How firmly the low band is compressed. At 0% it is left as it is." }, { "fx_cmp_ma", "How firmly the mid band is compressed. At 0% it is left as it is." }, { "fx_cmp_ha", "How firmly the high band is compressed. At 0% it is left as it is." },
        { "fx_cmp_lg", "Level of the low band after compression." }, { "fx_cmp_mg", "Level of the mid band after compression." }, { "fx_cmp_hg", "Level of the high band after compression." }, { "fx_cmp_out", "Level of the whole result." },
        { "seq_retrig", "Continue: the pattern goes on from where the song is. Retrigger: every new note starts it from the first step." }, { "voice_fresh", "Carry on keeps the wave running when a note takes over a sounding voice. Start fresh begins at the same point every time." }, { "bend_down", "How far the pitch wheel lowers the pitch." },
        { "smp_env", "Whether the sampler follows envelope 1, as the oscillators do, or has a volume envelope of its own." }, { "smp_a", "Attack of the sampler: time to reach full level." }, { "smp_d", "Decay of the sampler: time to fall to the sustain level." }, { "smp_s", "Sustain of the sampler: level while the key is held." }, { "smp_r", "Release of the sampler: time to fade after the key is let go. In One-shot mode, the fade before the end of the sample." }, { "smp_let_go", "The one-shot stops when you let go of the key, with the release time. Off, it plays to the end." },
        { "seq_mode", "Sequencer plays the grid from each held note. Arpeggiator steps through the held chord." },
        { "seq_rate", "Length of one step." }, { "seq_steps", "Steps before the pattern repeats." },
        { "seq_swing", "Delays every second step for a shuffled feel." }, { "seq_dir", "Playback order. As played affects the arpeggiator only." },
        { "seq_oct", "Repeats the pattern over this many octaves." }, { "seq_trans", "Shifts every note, in semitones." },
        { "seq_key", "Root of the scale." }, { "seq_scale", "Moves every note to the nearest one in this scale." },
        { "seq_latch", "Keeps playing after you release the keys." }, { "seq_gate", "Scales the length of every step." },
    };
    if (const auto it = exact.find (id); it != exact.end()) return it->second;
    if (id.startsWith ("fx_peq_") && id.length() > 8 && juce::CharacterFunctions::isDigit (id.getLastCharacter()))          // a band of the parametric EQ
        return id[7] == 'f' ? "Frequency of this band. Drag its point sideways for the same." : id[7] == 'g' ? "How much this band lifts or cuts." : id[7] == 'q' ? "How narrow it is. For a high or low pass and for shelves: the peak at the edge." : "How far the loudness of this band moves its gain. 0 dB: not at all. Below 0 it tames loud passages, above 0 it brings them out.";

    static const std::pair<const char*, const char*> endings[] =
    {
        { "_shape", "Shape of the LFO." }, { "_table", "Wavetable. Choose User for one you imported or drew." }, { "_pos", "Position in the wavetable. Drag the display up or down, or modulate it." },
        { "_level", "Oscillator level." }, { "_pan", "Left and right placement." }, { "_oct", "Pitch in octaves." }, { "_semi", "Pitch in semitones." },
        { "_fine", "Pitch in cents." }, { "_phase", "Where in the cycle each note starts." }, { "_rand", "Randomizes the start phase. Set to 0 for identical, punchy attacks." },
        { "_uni", "Number of stacked voices." }, { "_detune", "Pitch spread between the stacked voices." }, { "_spread", "Stereo width of the stacked voices." },
        { "_blend", "Balance between the center voice and the detuned sides." },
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
