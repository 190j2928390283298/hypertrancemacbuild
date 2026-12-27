#include "Sequencer.h"
#include "Engine.h"

namespace ht
{
int quantiseToScale (int note, int key, int scale)
{
    static const int masks[] = { 0xfff, 0b101010110101, 0b010110101101, 0b100110101101, 0b010110101011,
                                 0b010110110011, 0b011010101101, 0b010010101001 };
    const int mask = masks[juce::jlimit (0, 7, scale)];
    for (int d = 0; d < 7; ++d)
        for (int s : { -d, d })                                  // ties resolve downwards
            if (mask & (1 << (((note + s - key) % 12 + 12) % 12))) return juce::jlimit (0, 127, note + s);
    return note;
}

double Sequencer::stepBeats (int rate)
{
    static const double b[] = { 1, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125 };
    return b[juce::jlimit (0, 5, rate)];
}

void Sequencer::reset()
{
    numEvents = numKeys = arpIndex = 0;
    beat = origin = expected = 0; done = -1.0e9; running = false; sinceRestart = sinceStep = 1.0e9; lastStep = -1;
    mode = Off;
    uiStep = -1;
}

void Sequencer::emitDue (juce::MidiBuffer& out, int from, int to)
{
    const double span = to - from;
    // Note-offs first: a repeated pitch must be released before it sounds again.
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < numEvents;)
        {
            auto& e = events[(size_t) i];
            if (e.wait < span && e.on == (pass == 1))
            {
                const int at = from + juce::jlimit (0, to - from - 1, (int) e.wait);
                out.addEvent (e.on ? juce::MidiMessage::noteOn (1, e.note, e.vel) : juce::MidiMessage::noteOff (1, e.note), at);
                e = events[(size_t) --numEvents];
            }
            else ++i;
        }
    for (int i = 0; i < numEvents; ++i) events[(size_t) i].wait -= span;
}

void Sequencer::releaseAll (juce::MidiBuffer& out, int offset)
{
    for (int i = 0; i < numEvents; ++i) if (! events[(size_t) i].on) out.addEvent (juce::MidiMessage::noteOff (1, events[(size_t) i].note), offset);
    numEvents = 0;
}

void Sequencer::schedule (double wait, int note, float vel, double length)
{
    if (numEvents > (int) events.size() - 2) return;
    events[(size_t) numEvents++] = { wait, note, vel, true };
    events[(size_t) numEvents++] = { wait + length, note, 0, false };
}

void Sequencer::trigger (juce::MidiBuffer& out, juce::int64 k, int offset, double samplesPerBeat, const Patch& p, const Pattern& pat, int onlyKey)
{
    if (numKeys == 0) return;
    const int length = juce::jlimit (1, kMaxSteps, (int) p.seq.steps), dir = (int) p.seq.dir, octaves = juce::jlimit (1, 4, (int) p.seq.octaves);
    const int cycle = k < 0 ? 0 : (int) (k / length);
    int step = (int) (((k % length) + length) % length);

    if (mode == Steps)
    {
        if (dir == 1) step = length - 1 - step;
        else if (dir == 2 && length > 1)
        {
            const int period = 2 * length - 2, x = (int) (((k % period) + period) % period);
            step = x < length ? x : period - x;
        }
        else if (dir == 3) step = rng.nextInt (length);
    }
    uiStep.store (step, std::memory_order_relaxed);

    out.addEvent (juce::MidiMessage::controllerEvent (1, kStepModCC, 64 + juce::roundToInt (pat.get (laneMod, step) * 63.0f)), offset);
    if (pat.get (laneOn, step) < 0.5f || rng.nextFloat() >= pat.get (laneProb, step)) return;   // nextFloat() < 1, so 100% always plays

    const double len = stepBeats ((int) p.seq.rate) * samplesPerBeat;
    const int repeats = juce::jlimit (1, 8, (int) pat.get (laneRatchet, step));
    const double part = len / repeats;
    const float held = pat.get (laneGate, step);                  // in steps. Above 1 the note lasts into the steps after it
    double gate = part * (held > 1.0f ? juce::jmin ((float) kMaxSteps, held * p.seq.gate) : juce::jmin (2.0f, held * p.seq.gate));
    if (repeats > 1)               gate = juce::jmin (gate, part * 0.9);
    else if (gate >= part * 0.995) gate += len * 0.02;            // full gates overlap, so Legato mode can slide

    auto play = [&] (int note, float vel)
    {
        note = quantiseToScale (juce::jlimit (0, 127, note + (int) p.seq.transpose), (int) p.seq.key, (int) p.seq.scale);
        for (int i = 0; i < numEvents;)                           // release this pitch early if it still rings
        {
            auto& e = events[(size_t) i];
            if (! e.on && e.note == note)
            {
                out.addEvent (juce::MidiMessage::noteOff (1, note), offset);
                e = events[(size_t) --numEvents];
            }
            else ++i;
        }
        const float v = juce::jlimit (0.01f, 1.0f, vel * pat.get (laneVel, step));
        for (int r = 0; r < repeats; ++r)
            schedule (r * part, note, v * (1.0f - 0.08f * (float) (r % 2)), gate);
    };

    if (mode == Steps)
    {
        const int shift = (int) pat.get (laneNote, step) + 12 * (cycle % octaves);
        for (int i = 0; i < numKeys; ++i) if (onlyKey < 0 || keys[(size_t) i].note == onlyKey) play (keys[(size_t) i].note + shift, keys[(size_t) i].vel);
        return;
    }

    std::array<Key, 64> order = keys;
    if (dir != 4) std::sort (order.begin(), order.begin() + numKeys, [] (auto& a, auto& b) { return a.note < b.note; });
    const int total = numKeys * octaves;
    int i = arpIndex++ % total;
    if (dir == 1) i = total - 1 - i;
    else if (dir == 2 && total > 1)
    {
        const int period = 2 * total - 2, x = (arpIndex - 1) % period;
        i = x < total ? x : period - x;
    }
    else if (dir == 3) i = rng.nextInt (total);
    play (order[(size_t) (i % numKeys)].note + 12 * (i / numKeys), order[(size_t) (i % numKeys)].vel);
}

void Sequencer::advance (juce::MidiBuffer& out, int from, int to, double bpm, const Patch& p, const Pattern& pat)
{
    if (to <= from) return;
    const double spb = sr * 60.0 / bpm, end = beat + (to - from) / spb, len = stepBeats ((int) p.seq.rate);
    // A step belongs to this stretch when it begins after everything that has had its turn and before the stretch ends, give or
    // take half a sample, or a whole one where the song may jump back between two samples.
    const double slack = edge / spb;
    if (numKeys > 0)
        for (auto k = (juce::int64) std::floor (beat / len) - 1; ; ++k)
        {
            const double start = stepStart (k, len, p.seq.swing);
            if (start >= juce::jmin (end, limit) - slack) break;
            if (start < done || (k == lastStep && sinceStep < 0.5 * len * spb)) continue;
            const int at = juce::jlimit (0, to - from - 1, (int) std::ceil ((start - beat) * spb - 1.0e-4));
            emitDue (out, from, from + at);                       // events count down from the segment start
            trigger (out, k, from + at, spb, p, pat);
            from += at; sinceStep = 0; lastStep = k;
            beat += at / spb;
        }
    emitDue (out, from, to);
    sinceStep += to - from;
    beat = end; done = juce::jmax (done, end - slack);
}

void Sequencer::process (const juce::MidiBuffer& in, juce::MidiBuffer& out, int numSamples,
                         double bpm, double ppq, bool playing, const Patch& p, const Pattern& pat, Loop loop)
{
    const int wanted = (int) p.seq.mode;
    if (wanted != mode)
    {
        numEvents = numKeys = arpIndex = 0;
        out.addEvent (juce::MidiMessage::controllerEvent (1, kStepModCC, 64), 0);
        out.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        mode = wanted;
        uiStep = -1;
    }
    if (mode == Off)
    {
        out.addEvents (in, 0, numSamples, 0); running = false;
        return;
    }
    if (p.seq.latch < 0.5f)                                       // latch switched off: forget released keys
    {
        int kept = 0;
        for (int i = 0; i < numKeys; ++i) if (keys[(size_t) i].down) keys[(size_t) kept++] = keys[(size_t) i];
        numKeys = kept;
    }
    const double spb = sr * 60.0 / bpm;
    const bool restarts = p.seq.retrig > 0.5f;
    edge = playing && ! restarts ? 1.0 : 0.5; const double slack = edge / spb;
    if (! restarts || ! playing) origin = 0;
    if (playing)
    {
        // Is this where the last block ended? Hosts round their positions, some of them coarsely, so a hundredth of a second
        // either way is still the same place. Anything else is a jump: the song was moved, or it repeats a part.
        const double off = ppq - expected; const bool jumped = ! running || std::abs (off) * spb > 0.01 * sr;
        if (jumped && running && restarts)
        {
            // The pattern belongs to the key that started it and not to a place in the song. The song may repeat one bar as
            // often as it likes: the pattern goes on to its end.
            origin += off; beat = ppq - origin;
        }
        else
        {
            beat = ppq - origin;
            if (jumped || beat < done - 0.02 * sr / spb)              // the second: the last block ended on the very sample where the repeat ends
            {
                done = beat - slack;
                // A host that repeats a part may only say so a few samples late. A step it has passed over is still played.
                const double len = stepBeats ((int) p.seq.rate); const auto k = (juce::int64) std::floor (beat / len); const double late = beat - stepStart (k, len, p.seq.swing);
                if (running && numKeys > 0 && late >= 0 && late * spb < 0.02 * sr && late < 0.4 * len && sinceStep > 0.5 * len * spb) done = beat - late - slack;
                // Or it says so a few samples early, when the step at the end of the part has just been played: the one at its beginning is the same moment
                else if (running && sinceStep < 0.02 * sr) for (auto n = k; n <= k + 1; ++n) if (const double start = stepStart (n, len, p.seq.swing); start >= done && sinceStep + (start - beat) * spb < 0.02 * sr) done = start + slack;
            }
        }
    }
    else if (running) done = beat - slack;                         // the song has just stopped and the pattern runs on by itself
    running = playing; expected = ppq + numSamples / spb;
    const bool repeats = playing && ! restarts && loop.to - loop.from > 1.0e-6 && ppq < loop.to; if (repeats && expected > loop.to) expected = loop.from + std::fmod (expected - loop.to, loop.to - loop.from);
    auto forward = [&] (int from, int to)
    {
        // Following the song, with its repeat inside this block
        if (repeats) while (beat + (to - from) / spb > loop.to + slack && beat < loop.to)
        {
            const int at = juce::jlimit (from, to, from + (int) std::ceil ((loop.to - beat) * spb - 1.0e-4)); const double over = beat + (at - from) / spb - loop.to;
            limit = loop.to; advance (out, from, at, bpm, p, pat); limit = 1.0e18; sinceRestart += at - from; beat = loop.from + over; done = loop.from + (sinceStep < 0.005 * sr ? slack : -slack); from = at; lastStep = -1;        // a host that wavers there may have passed this point a moment ago
        }
        advance (out, from, to, bpm, p, pat); sinceRestart += to - from;
    };

    int pos = 0;
    for (const auto meta : in)
    {
        const auto msg = meta.getMessage();
        const int at = juce::jlimit (pos, numSamples, meta.samplePosition);
        if (! msg.isNoteOnOrOff() && ! msg.isAllNotesOff() && ! msg.isAllSoundOff())
        {
            out.addEvent (msg, meta.samplePosition);
            continue;
        }
        forward (pos, at);
        pos = at;

        if (msg.isNoteOn())
        {
            bool anyDown = false;
            for (int i = 0; i < numKeys; ++i) anyDown |= keys[(size_t) i].down;
            if (! anyDown) numKeys = 0;                           // first key of a new chord replaces a latched one
            const bool starting = numKeys == 0;
            const Key key { msg.getNoteNumber(), msg.getFloatVelocity(), true };
            bool found = false;
            for (int i = 0; i < numKeys; ++i) if (keys[(size_t) i].note == key.note) { keys[(size_t) i] = key; found = true; }
            if (! found && numKeys < (int) keys.size()) keys[(size_t) numKeys++] = key;
            if (restarts)
            {
                // Every new note begins the pattern again. Keys of one chord never arrive at quite the same moment: the
                // ones that follow within 30 ms join the first instead of beginning once more.
                if (! starting && ! found && sinceRestart < 0.03 * sr)
                {
                    if (mode == Steps && sinceRestart > 0) { const double len = stepBeats ((int) p.seq.rate); const auto k = (juce::int64) std::floor (beat / len - 1.0e-9); if (pos < numSamples) trigger (out, juce::jmax ((juce::int64) 0, k), pos, spb, p, pat, key.note); }
                }
                else
                {
                    if (pos < numSamples || ! playing) { releaseAll (out, juce::jmin (pos, numSamples - 1)); }
                    if (playing) origin += beat;
                    beat = 0; done = -slack; arpIndex = 0; sinceRestart = 0; lastStep = -1;
                }
            }
            else if (starting)
            {
                arpIndex = 0;
                lastStep = -1;
                if (! playing) { beat = 0; done = -slack; }       // free-running: the pattern starts with the key
                else
                {
                    // A key that lands just after a grid line still plays that step.
                    const double len = stepBeats ((int) p.seq.rate);
                    const auto k = (juce::int64) std::floor (beat / len + 1.0e-9);
                    const double late = beat - stepStart (k, len, p.seq.swing);
                    if (late > 1.0e-9 && late * spb < 0.03 * sr && late < len * 0.4 && pos < numSamples)
                        { trigger (out, k, pos, spb, p, pat); lastStep = k; sinceStep = 0; }
                }
            }
        }
        else if (msg.isNoteOff())
        {
            for (int i = 0; i < numKeys; ++i)
                if (keys[(size_t) i].note == msg.getNoteNumber())
                {
                    if (p.seq.latch > 0.5f) keys[(size_t) i].down = false;
                    else { for (int j = i; j < numKeys - 1; ++j) keys[(size_t) j] = keys[(size_t) j + 1]; --numKeys; }
                    break;
                }
        }
        else
        {
            numKeys = numEvents = 0;
            out.addEvent (msg, meta.samplePosition);
        }
        if (numKeys == 0)                                         // stop: drop queued repeats, let current gates finish
        {
            for (int i = 0; i < numEvents;)
                if (events[(size_t) i].on) events[(size_t) i] = events[(size_t) --numEvents]; else { events[(size_t) i].wait = juce::jmin (events[(size_t) i].wait, 2.03 * stepBeats ((int) p.seq.rate) * spb); ++i; }        // a long note does not outlive the key by more than a moment
            uiStep = -1;
        }
    }
    forward (pos, numSamples);
}

juce::MidiFile Sequencer::exportMidi (const Patch& source, const Pattern& pat, const juce::Array<int>& held, double bpm)
{
    constexpr int ticks = 960, block = 64;
    constexpr double rate = 48000;
    Patch p = source;
    if ((int) p.seq.mode == Off) p.seq.mode = Steps;
    p.seq.latch = 0; p.seq.retrig = 0;

    Sequencer s;
    s.prepare (rate);
    const int length = juce::jlimit (1, kMaxSteps, (int) p.seq.steps);
    const double beats = stepBeats ((int) p.seq.rate) * length * juce::jmax (1, (int) p.seq.octaves);
    const auto total = (int) std::ceil (beats * 60.0 / bpm * rate) - 1;

    juce::MidiMessageSequence track;
    track.addEvent (juce::MidiMessage::tempoMetaEvent ((int) (60000000.0 / bpm)));
    track.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4));
    for (int done = 0; done < total; done += block)
    {
        juce::MidiBuffer in, out;
        if (done == 0) for (int n : held) in.addEvent (juce::MidiMessage::noteOn (1, n, 1.0f), 0);
        const int n = juce::jmin (block, total - done);
        const double ppq = done * bpm / (60.0 * rate);
        s.process (in, out, n, bpm, ppq, true, p, pat);
        for (const auto meta : out)
        {
            auto m = meta.getMessage();
            if (! m.isNoteOnOrOff()) continue;
            m.setTimeStamp ((done + meta.samplePosition) * bpm / (60.0 * rate) * ticks);
            track.addEvent (m);
        }
    }
    for (int i = 0; i < s.numEvents; ++i)                         // close notes that ring past the end
        if (! s.events[(size_t) i].on)
            track.addEvent (juce::MidiMessage::noteOff (1, s.events[(size_t) i].note), beats * ticks);
    track.updateMatchedPairs();

    juce::MidiFile file;
    file.setTicksPerQuarterNote (ticks);
    file.addTrack (track);
    return file;
}
} // namespace ht
