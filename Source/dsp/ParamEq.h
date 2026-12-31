// The parametric EQ: twelve bands in a row. What can be modulated (frequency, gain, Q, dynamics) are controls of the unit, see
// FxSpec.h. What a band is (its type, slope, place in the stereo image and how its dynamics react) is in an EqSetup.
#pragma once
#include "Effects.h"

namespace ht
{
enum EqType { eqBell, eqLowShelf, eqHighShelf, eqHighPass, eqLowPass, eqNotch, eqBandPass, eqTilt, kNumEqTypes };
enum EqPlace { epStereo, epLeft, epRight, epMid, epSide, kNumEqPlaces };
struct EqTypeInfo { const char* name; const char* help; bool gain, q; std::vector<int> slopes; };        // slopes: in dB per octave; none if there is nothing to choose
const EqTypeInfo& eqTypeInfo (int type);
inline juce::StringArray eqTypeNames()  { juce::StringArray n; for (int i = 0; i < kNumEqTypes; ++i) n.add (eqTypeInfo (i).name); return n; }
inline juce::StringArray eqPlaceNames() { return { "Stereo", "Left", "Right", "Mid", "Side" }; }

struct EqBand
{
    bool used = false, on = true, automatic = false;       // automatic: the threshold follows the usual level of the band
    int type = eqBell, slope = 12, place = epStereo;
    float threshold = -30, attack = 10, release = 120;     // of the dynamics: dB and milliseconds
    bool operator== (const EqBand& o) const
    {
        return used == o.used && on == o.on && automatic == o.automatic && type == o.type && slope == o.slope && place == o.place
            && juce::approximatelyEqual (threshold, o.threshold) && juce::approximatelyEqual (attack, o.attack) && juce::approximatelyEqual (release, o.release);
    }
};
struct EqSetup
{
    using Ptr = std::shared_ptr<const EqSetup>;
    std::array<EqBand, kEqBands> band;
    bool operator== (const EqSetup& o) const { return band == o.band; }
    int count() const { int n = 0; for (const auto& b : band) n += b.used; return n; }
    int unused() const { for (int i = 0; i < kEqBands; ++i) if (! band[(size_t) i].used) return i; return -1; }      // the first free one, or -1
    void tidy();                                           // brings everything into range
    juce::String toString() const;                         // the bands in use, one after another. Empty if there are none
    static EqSetup fromString (const juce::String&);       // whatever is missing or unreadable takes its default
};
struct EqAsset : FxAsset
{
    explicit EqAsset (EqSetup::Ptr s) : FxAsset (fxParam), setup (std::move (s)) {}
    EqSetup::Ptr setup;
};

// One second-order section, as a plain difference equation
struct EqSection { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; double power (double sin2) const; };        // power: |H|^2, for the squared sine of half the frequency

// The sections of a band. They follow the analog curve up to the highest frequencies instead of narrowing there. Gives how many
constexpr int kMostEqSections = 8;
int designEqBand (int type, int slope, double hz, double q, double gainDb, double sampleRate, EqSection* out);

// The curve of an EQ, for drawing. Controls as for ParamEq::process()
class EqCurve
{
public:
    void set (const EqSetup&, const float* controls, double sampleRate, const float* moved = nullptr);          // moved: what the dynamics add to each band, in dB
    float band (int, float hz) const;                      // in dB
    float total (float hz, bool second) const;             // second: what the right and the side get, instead of the left and the mid. With output, without mix
    bool differs() const { return split; }                 // are the two different?
private:
    struct Band { int count = 0, place = 0; EqSection s[kMostEqSections]; }; std::array<Band, kEqBands> bands; double rate = 48000; float out = 0; bool split = false;
    double sin2 (float hz) const { const double s = std::sin (juce::MathConstants<double>::pi * juce::jmin ((double) hz, rate * 0.499) / rate); return s * s; }
};

class ParamEq : public FxUnit
{
public:
    ParamEq();
    ~ParamEq() override;
    void prepare (float) override;
    void reset() override;
    void process (float*, float*, int, const float* c, double, int) override;
    void take (FxAsset::Ptr) override;
    void solo (int) override;
    float bandGain (int) const override;
    int numBands() const override { return kEqBands; }
private:
    struct Impl; std::unique_ptr<Impl> impl;
};
} // namespace ht
