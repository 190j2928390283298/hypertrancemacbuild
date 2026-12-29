// The filter effect: eighteen kinds, from plain slopes to curves taken from recordings.
#pragma once
#include "Convolver.h"
#include "Effects.h"
#include "FilterShape.h"

namespace ht
{
// Shapes A and B for the Shape type.
struct ShapeAsset : FxAsset
{
    ShapeAsset() : FxAsset (fxFilter) {}
    FilterShape::Ptr a, b;                                 // neither is null
};

class FilterFx : public FxUnit
{
public:
    FilterFx();
    ~FilterFx() override;
    void prepare (float) override;
    void reset() override;
    void process (float*, float*, int, const float* c, double, int) override;
    void take (FxAsset::Ptr) override;
    // How much of a steady tone comes through at each frequency, for drawing. c: the controls, as for process()
    static float response (const float* c, const FilterShape* a, const FilterShape* b, float hz, float sampleRate = 48000);
    // The Shape type as it sounds, with Smooth and Reso worked in: FilterShape::kPoints values in dB. For the message thread
    static std::vector<float> shapeResponse (const float* c, const FilterShape::Ptr& a, const FilterShape::Ptr& b);
    static float bandHz (const float* c, int band);        // the center of one of the eight bands
private:
    struct Impl; std::unique_ptr<Impl> impl;
};
} // namespace ht
