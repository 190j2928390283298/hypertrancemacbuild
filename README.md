# Hypertrance Synth

A wavetable synthesiser plugin for hypertrance and hard trance, written in C++20 with JUCE 8. It builds as VST3, as AU on macOS, and as a standalone app.

## Build

You need JUCE 8.0.14, the version this was built and tested with. Earlier JUCE 8 releases may be missing newer calls the code uses.

### With Projucer

1. Open `HypertranceSynth.jucer`.
2. If modules show as missing, set your JUCE folder in Projucer under **File > Global Paths**.
3. Choose the Visual Studio 2022, Visual Studio 2026 or Xcode exporter, then press **Save and Open in IDE**.
4. Build the **Release** configuration of the VST3 target. Debug builds use far more CPU.

### With CMake

```
cmake -B build -DCMAKE_BUILD_TYPE=Release -DJUCE_PATH=/path/to/JUCE
cmake --build build --config Release
```

Leave out `JUCE_PATH` and CMake downloads JUCE itself. The plugin lands in `build/HypertranceSynth_artefacts/Release/VST3`.

### For Mac, without a Mac

`.github/workflows/build-mac.yml` builds the plugin on one of GitHub's Macs, for both Apple silicon and Intel. Put the contents of this folder in a GitHub repository, open the **Actions** tab, choose **Build for Mac** and press **Run workflow**. When it finishes, the download is under **Artifacts**, with instructions for installing it.

GitHub is sometimes short of Macs. `codemagic.yaml` does the same on codemagic.io, straight from the same repository, and also runs Apple's Audio Unit check.

### Install

Copy `Hypertrance Synth.vst3` to:

- Windows: `C:\Program Files\Common Files\VST3`
- macOS: `~/Library/Audio/Plug-Ins/VST3`

Then rescan plugins in your DAW.

## Using it

| To do this | Do this |
| --- | --- |
| Set an exact value | Right-click a knob, then **Type a value** |
| Reset a control | Double-click it (you can change what a double-click does in **Options**) |
| Reshape the whole sound | **Core** tab: switch Engine Core on and drag across the sphere |
| Change the effect in a unit | **Effects** tab: the menu in the title bar of each window |
| Modulate something | On the **Matrix** tab, choose a source and a target on a free row, then drag the amount |
| Modulate a knob without leaving the page | Right-click it, then **Modulate with**. **Show in Matrix** jumps to its rows |
| Assign a hardware knob | Right-click, then **MIDI learn**, and move the hardware control |
| Import a wavetable | Drop a WAV on an oscillator display, or press **Edit** |
| Reorder effects | Drag a window by its title bar |
| Send a pattern to the DAW | Drag **Drag MIDI to DAW** onto a track |
| Play notes from the computer keyboard | Switch on **Type to play**, left of the piano. A to ; are the white keys, W to P the black ones |
| Bend by an exact amount | Watch the number beside the pitch wheel, in semitones. Hold Shift while dragging for fine control |
| Replay the intro | Click the HYPERTRANCE logo |
| Turn the intro or its sound off, change the window size, tune the synth, set up MIDI and CPU use | **Options** |

The lit ring around a knob shows its value. A second colour (violet) shows how far modulation can move it, and the brightest mark shows where it is now.

### The computer keyboard

The keyboard belongs to your DAW. Clicking knobs, buttons, menus or the piano never takes it, so shortcuts and your DAW's own virtual keyboard keep working. Only these use keys, and only after you click them: text boxes, the preset list (arrow keys), an open panel (Escape) and the cables (Delete and arrow keys). Any key they do not use goes on to the DAW.

**Type to play** is off by default in a DAW and on in the standalone app. While it is on, click the plugin window to play. The choice is remembered.

### Engine Core

Sixteen resonators per channel that follow the notes you play. They sit between the filters and the effects, or after the effects if you choose so on the right.

Drag across the sphere. Left to right runs through four characters: **Hollow**, **Vocal**, **Metallic** and **Resonant**. Upwards makes the resonances sharper, louder and more saturated, with more feedback. Hold Shift for fine control; the mouse wheel changes **Amount**. A click on a character's name goes straight to it.

| Control | What it does |
| --- | --- |
| Amount | How far it departs from the plain sound |
| Tune, Follow keys | Move the resonances, or keep them in one place like the body of an instrument |
| Drive | Saturates each resonance on its own, so chords stay clear |
| Feedback | A short delay tuned to the note. Rings, honks and screams |
| Low end | Keeps the untouched bass below about 115 Hz. Turn it up for basses |
| Spread | Tunes the two sides apart |
| Motion | Moves X and Y along a path. The trail on the sphere shows it |

The volume stays about the same wherever you are on the sphere. X, Y, Amount and Tune are targets in the Matrix, and every control can be automated. Switched off, it changes nothing and uses no CPU.

### Effects in any unit

The rack has ten units, A to J. Each can hold any effect, the same effect can be used several times, and a unit can be empty. The number in the title bar is the place in the signal, the letter in the display is the unit. When you change a unit's effect and change back, its settings return.

**FX A main** to **FX J mix** in the Matrix move one unit. The older targets (Dist drive, FX cutoff, Delay mix, Reverb mix, Width) move every effect of that kind.

There are seventeen kinds of distortion. The knobs change with the kind. All are matched in level, so switching compares the character and not the volume. Oversampling is set for each unit, up to 8x.

### Settings

**Options** opens a window of its own. Each group says where its settings are kept: on this computer, with the sound, or with the project. **Starting sound** makes the present sound the one that Init and every new instance begin with.

### Projects and presets from versions 1 to 7

They sound exactly as before. The ten effects are still where they were, under their old parameter names, and count as units A to J. Presets saved with version 8 cannot be read correctly by version 7 if they use anything new.

### The Matrix tab

Each row is one route: a source, an amount and a target. **Direction** switches between swinging both ways around the knob and pushing one way only. **Scaled by** lets a second source, such as the mod wheel, turn the route up and down. **Clear** empties the row. A new route starts at 25%.

The same sixteen routes are on the **Oscillators** tab, as the router. **Cables**, at the top right, shows them as patch cables. The plugin remembers which view you use.

### Patching with cables

| To do this | Do this |
| --- | --- |
| Connect | Drag from an output to an input, or the other way round |
| Set the depth | Drag a cable up or down (Shift for fine), use the Depth knob, the router fader, or the arrow keys |
| Invert | Double-click a cable, or press **Invert** |
| Switch between bipolar and unipolar | **Bipolar / Unipolar** above the cables, or **+/-** and **0/+** in the router |
| Move a plug | Pull it out of its input socket and drop it on another. Grab an output plug by its sleeve |
| Unplug | Drop the plug on empty space, press Delete, or press **Unplug** |
| See what a socket is connected to | Hover over it, or click it to keep its cables lit |
| Pick between overlapping cables | Click the same spot again |

The router also sits on the **Oscillators** tab. It shows routes 1 to 10, and a small **11-16** switch appears in its title bar when any later route is in use.

Cables and router columns are two views of the same 16 routes, so a change in one shows in the other. The light moving along a cable is the real output of its source.

### Sounds and sequences

A patch is only a sound. Loading, saving, randomising or resetting one never touches the sequencer, so a pattern keeps playing while you try sounds.

| To do this | Do this |
| --- | --- |
| Load or save a sequence | **Sequencer** tab, **Pattern presets** |
| Load the sequence written for a patch | Select the patch in the browser and press **Load its pattern**. Every Arp patch has one |
| Use a sequence stored in a patch you saved with an older version | The same button. The old file still holds it |
| Keep both together | Save your project. The host stores the sound and the sequence |

### Percussion

The **Percussion** category holds kicks, snares, claps, hi-hats, and toms and perc, all made by the synth engine. Middle C (C4 on the on-screen keyboard) plays each one as designed, and other keys retune it. They are one-shots, so a short note plays the whole hit. Macro 1 sets the tone, Macro 2 the reverb on sounds that use it, Macro 3 the grit and Macro 4 the tuning.

The **Drums** patterns are made for one drum each. Use one instance of the plugin per drum, or drag the pattern to a track in your DAW.

In the sequencer, **Pattern data** shows the same steps as tracker rows. Click a row number to switch the step, drag a value up or down to change it, and double-click to reset it.

The sequencer and arpeggiator play while you hold a key, and follow the host's tempo and position. Turn on **Latch** to keep them running after you let go.

The intro plays once per DAW session by default. Its sound comes from the plugin's own output, so it stays silent while the transport is running and in offline renders.

## Animation

Controls light up, press in and settle back as you use them, and menus and panels unroll. Only the picture is animated: a control always acts on the click itself. Everything stops when nothing is moving. If you have asked Windows or macOS to reduce motion, or chosen **Reduced** in **Options > Interface**, changes appear at once instead.

Timings are at the top of `Source/ui/Motion.h`. The light itself is drawn by `knobLight`, `faderLight`, `press` and `flash` in `Skin.cpp`.

## Code layout

| Path | Contents |
| --- | --- |
| `Source/Params.h` | Every parameter: ID, name, range, default |
| `Source/FxSpec.h` | Every effect and its controls, and the kinds of distortion |
| `Source/Prefs.*` | Settings of this computer, shared by all instances |
| `Source/dsp/` | Audio engine. No interface code. `Core.*` is Engine Core, `Distortion.cpp` the distortions, `Effects.*` the rack |
| `Source/PluginProcessor.*` | Host connection, saved state, undo, MIDI learn |
| `Source/ui/HostKeys.*` | Gives the computer keyboard back to the DAW |
| `Source/Routing.*` | Connecting, moving and removing modulation routes. Every view uses it |
| `Source/Presets.*`, `FactoryPresets.h` | Preset files, the built-in sounds and the built-in patterns |
| `Source/IntroSound.*` | Intro sound effects, generated in code |
| `Source/ui/` | Interface, one file per tab. `Rope.*` is the cable physics. `Theme.h` documents the design system. `Skin.*` draws everything. `Motion.*` is the animation, `Light.h` the reflections and glows |
| `Assets/` | Fonts and rendered artwork embedded in the plugin |
| `Artwork/` | Scripts that made them: `make_font.py` (bitmap font), `render.py` and `finish.py` (chrome artwork, needs Blender's `bpy` module). Not needed to build |
| `Tests/` | Test runner, built by CMake. `Version8.h` checks Engine Core, the rack, the distortions and the settings |

To add a parameter, add a field and one line in `Params.h`. It then appears in the host, presets and undo automatically.

User presets are stored in `HypertranceSynth/Presets` inside your user application data folder. **Options > General > Open preset folder** takes you there.

## Before you release it

- Change the manufacturer and plugin codes (`Hypr`, `Ht99`) and the bundle ID to your own, in both `CMakeLists.txt` and the `.jucer` file. Changing them later breaks saved projects.
- "Hypertrance" is also the name of nuphory's collective and sample packs, so consider a different product name.
- Check which JUCE licence applies to you.
- Orbitron is under the SIL Open Font License. Keep `Assets/OFL-Orbitron.txt` with it. The Hyper Pixel font and all artwork were made for this project.
