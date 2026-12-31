# Hypertrance Synth

A wavetable synthesizer plugin for hypertrance and hard trance, written in C++20 with JUCE 8. It builds as VST3, as AU on macOS, and as a standalone app.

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
| Set an exact value | Right-click a knob, then **Type a value**. A second right-click closes the menu |
| Reset a control | Double-click it (you can change what a double-click does in **Options**) |
| Reshape the whole sound | **Core** tab: switch Engine Core on and drag across the sphere |
| Change the effect in a unit | **Effects** tab: the menu in the title bar of each window |
| Modulate something | On the **Matrix** tab, choose a source and a target on a free row, then drag the amount |
| Modulate a knob by dragging | Drag the label of an LFO, an envelope or a macro, such as **L1** or **not used**, onto the knob. A macro's label is the line under its knob, or its name. The small tags on knobs can be dragged too. For a knob on another page, wait over that page's button on the way. Esc gives up |
| Modulate a knob without leaving the page | Right-click it, then **Modulate with**. **Show in Matrix** jumps to its rows |
| Assign a hardware knob | Right-click, then **MIDI learn**, and move the hardware control |
| Send one source past the effects | **Core + FX** in the title of an oscillator or the sampler, **FX** beside the sub and the noise. A click changes it to **Direct out** |
| Use a recorded space as a reverb | Drop a WAV or MP3 on a **Reverb** in the **Effects** tab |
| Turn a sound into a filter | Drop a WAV or MP3 on a **Filter** in the **Effects** tab |
| Import a wavetable | Drop a WAV on an oscillator display, or press **Edit** |
| Reorder effects | Drag a window by its title bar |
| Send a pattern to the DAW | Drag **Drag MIDI to DAW** onto a track |
| Play notes from the computer keyboard | Switch on **Type to play**, left of the piano. A to ; are the white keys, W to P the black ones |
| Set how far the wheel bends | Beside the wheel, drag the upper number up or the lower number down for more, up to 12 semitones each, or click it for a list. Right-click sets both |
| Bend by an exact amount | Watch the number beside the pitch wheel, in semitones. Hold Shift while dragging for fine control |
| Replay the intro | Click the HYPERTRANCE logo |
| Turn the intro or its sound off, change the window size, tune the synth, set up MIDI and CPU use | **Options** |

### What the lights mean

The lit ring around a knob shows its value. If something modulates the knob, a colored band lies on the ring, from the lowest to the highest value it can reach, and a tag below names the source: **L1** to **L3** for the LFOs, **E1** to **E3** for the envelopes, **M1** to **M4** for the macros.

While nothing plays, the band is dark and still: the knob is assigned. While a note sounds, light runs along the band from the knob's own setting to where the value is now, with a tail behind it and a second pointer on the cap: the knob is being moved. Every LFO and envelope has a color of its own, the same on its window, its cables and the knobs it moves. Rest the mouse on an LFO or envelope and its knobs are framed. Rest it on a knob and the windows that move it are framed. **Options** has a quieter version.

An oscillator or sampler that is switched off goes completely dark and says **OFF**. Click its display to switch it on. If it is on but nothing comes out, it stays lit and says why, for example **Level is 0**. Oscillator 2 can be off and still drive FM or Ring; then it says so.

### Drawing LFO shapes

Points, lines and curve handles can be dragged on the main page, right on the picture of the LFO. **Edit** opens the same drawing in a large editor with more tools. A standard shape becomes a drawing the first time you change it.

| To do this | Do this |
| --- | --- |
| Add or remove a point | Double-click |
| Move a point | Drag it. It snaps to the grid; hold Alt for free movement |
| Bend a line | Drag the line |
| Shape a curve exactly | Drag its two handles, each on its own |
| Change how two points are joined | Select the first one, then **Line**, **Curve**, **Smooth** or **Hold**. With no point selected, this changes them all |
| Draw a gate or a stepped pattern | **Paint steps**, then drag across. **Grid** sets how many steps |
| Run once per note, like an envelope | **Once** |
| Keep a shape for other sounds | Type a name and press **Save shape**. It then appears in the shape menu of every LFO |

The shape is stored with the sound and the project. So are the two **Grid** menus, across and up, which every LFO has for itself. In sounds from before version 16 they start at 8.

### Sampler

The third sound source, next to the oscillators. Choose one of its own instruments from the menu, or drop audio files, a folder or an `.sfz` instrument on the waveform. It reads WAV, AIFF, FLAC, Ogg and MP3.

- **One-shot** plays to the end, however briefly you press the key.
- **Hold loop** repeats the part between the two violet markers until you let go. **X-fade** hides the seam.
- **Granular** builds a texture from many short pieces. **Position** chooses where they come from, **Spray** how far they scatter, and **Scan** (in the editor) how fast the position travels.

**Keytracking on** means the pitch follows the keys, and a zone's root key plays it as it was recorded. Click it for **Fixed pitch**: then every key plays the sample at its own pitch, for kicks, loops and chops. The **Key track** knob in the editor can also stop halfway.

Drag the markers on the waveform to set the start, end and loop. Click anywhere else to move the starting position. The sampler has its own unison, apart from that of the oscillators.

**Edit** opens the full sampler. At the bottom left is its **volume envelope**. It follows envelope 1, like the oscillators, until you drag a handle or a fader there; from then on the sampler has its own. In **One-shot** mode the release fades out the end of the sample, unless **Stop when the key is let go** is on.

Its map shows which sample answers to which keys and velocities: drag the edges or the middle of a block, and the marker on the keys for the root. Several files dropped at once are spread around the notes in their names, such as `Piano C3.wav`. Files without a note get a key each from C3 up. Files with the same note become velocity layers. On the large waveform, the mouse wheel zooms.

Samples are copied into the project up to 24 MB. Above that, the project remembers where the files are, and the zone says so if one is missing. **Options > Oscillators** changes this.

Eleven of its settings are modulation targets, under **LFO 3 and sampler** in the menus and in the last column of the patch bay.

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

### Direct Out

Oscillator 1, oscillator 2, the sub, the noise and the sampler each choose their own way out. **Core + FX** is the usual path. **Direct out** skips Engine Core and every effect and joins the output just before the master volume. The source's own controls, the amp envelope, velocity and the two voice filters still shape it, so close neither filter if you want the source untouched. FM, sync and ring between the oscillators work as before, wherever each of them goes. You can switch while a note sounds, automate it, and it is saved with the sound.

### Effects in any unit

The rack has ten units, A to J. Each can hold any effect, the same effect can be used several times, and a unit can be empty. The number in the title bar is the place in the signal, the letter in the display is the unit. When you change a unit's effect and change back, its settings return.

Every knob of every effect can be modulated. The LFOs and envelopes stay at the bottom of this page, in the same place as on the **Oscillators** page, so drag a label straight onto a knob. In the menus the targets are sorted by unit and named after the effect that is in it. The older targets (Dist drive, FX cutoff, Delay mix, Reverb mix, Width) move every effect of that kind.

The **Compressor** has three modes. **Classic** is one compressor for the whole sound. **Multiband** has one each for lows, mids and highs. **OTT** also lifts what is quiet in each band; **Depth** is all of it in one knob. **Bands** shows the controls of each band: how firmly it is compressed, its level, and where the bands meet. Those two points can also be dragged in the display, which shows what each band is doing.

### The Filter effect

The menu in the card has eighteen types: low-pass and high-pass at 12, 24 and 48 dB, band-pass, notch, peak, all-pass, ladder, two combs, and four that do more:

- **Vowel** speaks. **Morph** moves from vowel to vowel.
- **Morph** holds four filters of your choice, set in the four small menus. The **Morph** knob passes smoothly through them.
- **Bands** has eight bands to raise or lower. Drag them in the display, or press **Bands** for knobs that can be modulated. **Freq** moves them all together, **Reso** makes them narrow and **Depth** scales them, down to nothing or up to twice as much.
- **Shape** filters with a curve of any form. It holds two, A and B, and **Morph** moves between them. **Shift** slides the curve up and down the spectrum, **Depth** sets how strong it is and **Smooth** rounds it off.

Press **Edit** on a Shape filter to draw a curve, lift or lower a region, smooth it, or import one from a recording. An import measures the average spectrum of the file, compares it with pink noise, and keeps the result as a curve: the audio itself is not stored. Your curves can be saved under a name and used in any project.

### The Parametric EQ

It is in the effect menu of every unit, below the simple three-band **EQ**, which is unchanged. It has up to twelve bands. The card shows the curve and the knobs of one band. **Edit** opens the large graph over the cards; the LFOs and envelopes stay in reach below it, so their labels can be dragged onto the knobs of a band.

| To do this | Do this |
| --- | --- |
| Add a band | Double-click the graph. Near the left edge it becomes a high pass, near the right edge a low pass |
| Set frequency and gain | Drag the point. Hold Shift to move slowly, Alt to keep to one direction |
| Set the width (Q) | Turn the mouse wheel over the point, or drag the brackets on either side of it |
| Remove a band | Double-click its point, or press Delete |
| Everything else | Right-click a point |

- **Type** is bell, low shelf, high shelf, high pass, low pass, notch, band pass or tilt. **Slope** goes from 6 to 96 dB per octave, depending on the type.
- **Works on** limits a band to the left, right, middle or side part of the sound.
- **Bypass** takes one band out. **Solo** plays only what it works on, until you close the editor.
- **Dynamic** lets the loudness of a band move its gain. **Dynamics** below 0 dB tames what is loud, above 0 dB it brings it out. With **Auto** the threshold follows the usual level, so only what stands out is moved.
- **Spectrum** shows the sound behind the curve: before the EQ, after it, or both. It is only worked out while the editor is open.
- **Scale** turns all gains up or down together, **Output** is the level after the EQ, and **Mix** blends it with the dry sound.

Frequency, gain, Q and dynamics of every band are modulation targets, and so are Scale, Output and Mix. While something moves them, the thin line is the curve as you set it and the bright one the curve at this moment.

The filters have no delay. With a very high Q and a lot of gain near the top of the hearing range, their shape differs from that of an analog filter. The graph always shows the real one.

### The Reverb effect

**Classic** is the reverb of the earlier versions, unchanged. **Room**, **Hall**, **Plate**, **Chamber** and **Spring** each work in their own way, and so do **Shimmer**, **Gated**, **Bloom** and **Cloud**. One knob changes its name and its job with the type: Distance in a room, Tension in a spring, Scatter in a cloud.

**Convolution** plays the sound through an impulse response, a recording of how a space or an object answers a click. There are ten built-in ones, made by the synth. Import your own from the menu, or drop a file on the card. Up to 12 seconds are used, at any sample rate, in mono or stereo. Drag the two markers in the display to trim it. **Early/tail** balances the first reflections against the rest. **Normalize** evens out the level of quiet and loud recordings, and **Reverse** plays the response backward. The menu can also play it on its own, replace it and remove it.

The impulse response is saved with the sound, or only its location, as set in **Options** for samples. If a file cannot be found, the card says so, the dry sound plays on, and you can choose the file again.

**EQ** on the card shows three bands with their two crossover points, the width and the output level. They shape the reverb alone, in every type. The dry sound is not touched.

### Distortions


There are seventeen kinds of distortion. The knobs change with the kind. All are matched in level, so switching compares the character and not the volume. Oversampling is set for each unit, up to 8x.

### Settings

**Options** opens a window of its own. Each group says where its settings are kept: on this computer, with the sound, or with the project. **Starting sound** makes the present sound the one that Init and every new instance begin with.

### Projects and presets from versions 1 to 14

They sound as before, with one exception below. Every source starts on **Core + FX**, the reverb on **Classic**, and the filter on the type it had. The ten effects are still where they were, under their old parameter names, and count as units A to J. Presets and projects saved with this version cannot be read correctly by older versions if they use anything new.

Two things to know. Old projects open with the sequencer on **Continue**, which is how it always worked; new instances start on **Retrigger**. And the sequencer now has up to 64 steps instead of 32: if your DAW automates **Steps** itself, set that automation again.

Presets are now saved as `.hrt` files, whatever they are for. Files from earlier versions (`.htpatch`, `.htseq` and so on) are listed and load as before, and are never changed: saving under the same name makes a new `.hrt` file beside the old one. While both are there, the list shows the new one.

Version 13 centers three things that leaned to one side: an even number of unison voices, the Engine Core, and **Noise width** between 0 and 100 %. Projects and presets of yours that use them are centered too, which is the one way in which they sound different from before.

Many built-in sounds were replaced in version 12. Projects are not affected, because a project keeps its own copy of the sound.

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

The cables lie in front of everything else on the page. Clicks go through them to the buttons and sockets below.

Cables and router columns are two views of the same 16 routes, so a change in one shows in the other. The light moving along a cable is the real output of its source.

### Sequencer

It plays while you hold a key, and follows the host's tempo. **Latch** keeps it running after you let go. The switch in its title turns it on. Off, the page is dark, says **OFF**, and its notes cannot be edited; the pattern is kept. On but waiting for a key, it is lit and the lamp says **On. Hold a key to play**.

**A new note** decides what happens when you press a key while the pattern runs. **Continue** goes on from where the song is, so when the song repeats a part, the pattern does too. **Retrigger** starts at step 1 with every new note and then plays through to its end, whatever the song does. In FL Studio's pattern mode, with a sequence longer than the FL pattern, use **Retrigger**. The keys of one chord count as one note.

| To do this | Do this |
| --- | --- |
| Add a note | Click an empty place |
| Hear a note | Click it. While you drag it up or down you hear each pitch it passes. **Hear notes** switches this off |
| Move a note | Drag it, up and down or to another step |
| Make it longer or shorter | Drag its right end. It snaps to quarter steps; hold Alt for any length |
| Erase | Right-click a note, or hold the right button and drag across several |
| See the other pitches | Mouse wheel, or the scroll bar. There are 64, from 32 semitones below the key you hold to 31 above |
| Zoom in or out along the steps | Ctrl (or Cmd) and the mouse wheel. The step under the mouse stays there |
| Move the view | Hold the middle button and drag, in any direction. Or Shift and the wheel, or the thin bar under the notes |
| Use more steps | **Steps**, up to 64 |
| Step through the saved patterns | The arrows beside the pattern's name. The name opens the list |
| Save | **Save**. Beside the name it says **Saved**, **Edited, not saved** or **Not saved** |

**Pattern data** shows the same steps as tracker rows. Click a row number to switch the step, drag a value up or down to change it, and double-click to reset it.

### Sounds and sequences

A sound can have a sequence of its own. Such sounds have a small mark in the browser; all Arp sounds are among them.

- Loading a sound that has a sequence loads both.
- Going from there to a sound without one empties the sequencer.
- A pattern you are working on that belongs to no sound stays while you try sounds without a sequence.
- Saving a sound saves the sequence with it. **With its MIDI sequence** in the browser switches that off. **Keep with sound** on the Sequencer page puts the present sequence into a sound you saved before.

Undo brings back the sound and the sequence together.

**Ctrl+Z** undoes, **Ctrl+Shift+Z** or **Ctrl+Y** redoes (**Cmd** on a Mac). In a DAW these keys belong to the plugin while your last click was in its window, and to the DAW after a click anywhere else. Every other shortcut stays with the DAW. Each edit of a pattern is a step of its own, and undoing it changes the notes and nothing else: not the switch that turned the sequencer on, not the zoom, not the playhead.

### Arranging presets

Right-click a preset for **Rename**, **Export a copy**, **Delete** and **Move to**, and a category for **New**, **Rename** and **Delete**. Drag a preset up or down to change the order, or onto a category to move it there. This works for the built-in presets too: their files are never changed, only where they are shown, and **Move back** returns them. Built-in presets and categories cannot be renamed or deleted. Deleting a category of yours deletes no presets; they return to where they came from.

**Import** copies preset files from anywhere into your library, in the new format or an old one. You can also drop them on the browser.

The arrangement is kept in `Presets/Organisation.xml` and is the same in every project.

### Percussion

The **Percussion** category holds kicks, techno kicks, hard kicks, snares, claps, hi-hats, and toms and perc, all made by the synth engine. Middle C (C4 on the on-screen keyboard) plays each one as designed, and other keys retune it. They are one-shots, so a short note plays the whole hit. Macro 1 sets the tone, Macro 2 the reverb on sounds that use it, Macro 3 the grit and Macro 4 the tuning.

The kicks use the macros differently: Macro 1 is the click, Macro 2 adds to the drop, Macro 3 is the drive and Macro 4 the tuning. To build your own, start from one of them. Oscillator 1 is a sine. LFO 1 runs once and draws its fall in pitch, LFO 2 runs once and draws its volume, and both shapes can be opened and changed with **Edit** (more are under **Kicks** in the shape menu). The sampler adds the click. For a hard kick, a first distortion is followed by an EQ that takes the low end down and lifts part of the middle, a second distortion, and an EQ that puts the low end back. The middle EQ decides most of its character. **Notes taking over a voice > Start fresh**, in **Options > Voices**, makes every hit begin the same.

The **Drums** patterns are made for one drum each. Use one instance of the plugin per drum, or drag the pattern to a track in your DAW.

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
| `Source/dsp/` | Audio engine. No interface code. `Core.*` is Engine Core, `Distortion.cpp` the distortions, `FilterFx.*` the Filter effect, `ParamEq.*` the Parametric EQ, `FilterShape.*` its curves, `Reverbs.*` the reverbs, `Convolver.*` the convolution, `Effects.*` the rack, `Sampler.*` the sampler, `LfoShape.h` the drawn shapes |
| `Source/Samples.*` | Reading sample files, spreading them over the keys, storing them, and the instruments made by the synth |
| `Source/PluginProcessor.*` | Host connection, saved state, undo, MIDI learn |
| `Source/ui/HostKeys.*` | Gives the computer keyboard back to the DAW, all but the Undo keys (`KeyHook.h` on Windows) |
| `Source/Routing.*` | Connecting, moving and removing modulation routes. Every view uses it |
| `Source/Presets.*`, `FactoryPresets.h` | Preset files, the built-in sounds and the built-in patterns |
| `Source/Organiser.*` | Your categories and the order of presets |
| `Source/IntroSound.*` | Intro sound effects, generated in code |
| `Source/ui/` | Interface, one file per tab, plus `SamplerPanel.*`, `SampleEditor.*`, `LfoEditor.*`, `CurveEditor.*` (filter curves and impulse responses), `EqEditor.*` (the Parametric EQ), `Menu.*` (the right-click menus), `Patcher.*` (dragging a source onto a knob) and `Halo.*` (light that reaches past its control). `Rope.*` is the cable physics. `Theme.h` documents the design system. `Skin.*` draws everything. `Motion.*` is the animation, `Light.h` the reflections and glows |
| `Assets/` | Fonts and rendered artwork embedded in the plugin |
| `Artwork/` | Scripts that made them: `make_font.py` (bitmap font), `render.py` and `finish.py` (chrome artwork, needs Blender's `bpy` module). Not needed to build |
| `Tests/` | Test runner, built by CMake. `Version8.h` checks Engine Core, the rack, the distortions and the settings, `Version9.h` the sampler, the drawn LFOs and the displays, `Version10.h` the sequencer, the handles, the menus, the arrangement of presets and the kicks, `Version11.h` to `Version16.h` what those versions changed |

To add a parameter, add a field and one line in `Params.h`. It then appears in the host, presets and undo automatically.

User presets are stored in `HypertranceSynth/Presets` inside your user application data folder. **Options > General > Open preset folder** takes you there.

## Before you release it

- MP3 files are read with the decoder in JUCE, which is switched on by `JUCE_USE_MP3AUDIOFORMAT`. JUCE asks you to check for yourself whether you need a license for MP3. Set it to 0 to leave MP3 out.
- Change the manufacturer and plugin codes (`Hypr`, `Ht99`) and the bundle ID to your own, in both `CMakeLists.txt` and the `.jucer` file. Changing them later breaks saved projects.
- "Hypertrance" is also the name of nuphory's collective and sample packs, so consider a different product name.
- Check which JUCE license applies to you.
- Orbitron is under the SIL Open Font License. Keep `Assets/OFL-Orbitron.txt` with it. The Hyper Pixel font and all artwork were made for this project.
