// Convolution without added delay: every output sample is the exact sum over the whole impulse response.
//
// The first 64 taps are multiplied directly. The rest is cut into partitions that are multiplied as spectra, small ones near
// the start and large ones further out: 64 samples up to tap 1024, 512 up to tap 8192, 4096 beyond. The two larger sizes
// lie two blocks back, which leaves a whole block of time for their sums. That work is spread over the block, so a long
// response costs a steady trickle rather than a spike every so often.
#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <vector>

namespace ht
{
// Of real signals. The spectrum is held as separate real and imaginary parts, size / 2 + 1 of each.
class RealFft
{
public:
    explicit RealFft (int size);                           // a power of two, 8 or more
    static const RealFft& of (int size);                   // shared. Made on first use, so ask for it off the audio thread first
    const int size;
    void forward (const float* x, float* re, float* im, float* work) const noexcept;       // work: 2 * size
    void inverse (const float* re, const float* im, float* x, float* work) const noexcept; // forward and back gives the input again
private:
    int half; std::vector<float> c, s, rc, rs;
    void turn (float* re, float* im, float* re2, float* im2, bool back) const noexcept;    // in place; the second pair is scratch
};

// The spectra of one impulse response.
struct Kernel
{
    static constexpr int kHead = 64, kLevels = 3;
    static constexpr int block[kLevels] = { 64, 512, 4096 }, from[kLevels] = { 64, 1024, 8192 };
    int taps = 0, parts[kLevels] = {}, capacity[kLevels] = {};
    float head[kHead] = {};
    std::vector<float> re[kLevels], im[kLevels];           // [part * (block + 1) + bin]
    void reserve (int mostTaps);                           // allocates, and prepares the transforms
    void setHead (const float* h, int n) noexcept;         // then build every part, in any order
    void setPart (int level, int part, const float* h, int n, float* work) noexcept;       // work: 6 * block of that level + 8
    void set (const float* h, int n, std::vector<float>& work);                            // all of it at once; for off the audio thread
    static int partsFor (int level, int taps) noexcept;
};

// The running state for one channel. Feed it blocks of any size.
class Convolver
{
public:
    void prepare (int mostTaps);                           // allocates
    void reset() noexcept;                                 // quick however long the response is
    // Adds nothing: writes to the outputs. What comes from the taps before `split` goes to `early`, the rest to `late`. The split falls on
    // a boundary between 512-sample partitions. A new kernel is faded in over 512 samples; the old one must stay until uses() says no.
    void process (const float* in, float* early, float* late, int n, const Kernel*, int split) noexcept;
    bool uses (const Kernel* k) const noexcept;
private:
    struct Level
    {
        int parts = 0, now = 0, filled = 0, at = 0, job = -1, faded = 0;          // now: the newest spectrum in the ring. job: progress of the sum being worked out
        const Kernel* kernel = nullptr; const Kernel* before = nullptr;
        std::vector<float> in, re, im, sum, out[2], next[2];           // sum: early re, im, late re, im, and the same with the kernel before
    } level[Kernel::kLevels];
    float line[2 * Kernel::kHead * 2] = {}; int pos = 0, tick = 0; const Kernel* headKernel = nullptr; const Kernel* headBefore = nullptr; int headFade = 0; static constexpr int kFade = 512;
    std::vector<float> work;
    void transform (Level&, int l) noexcept;
    void gather (Level&, int l, int first, int last, int split) noexcept;
    void finish (Level&, int l) noexcept;
};
} // namespace ht
