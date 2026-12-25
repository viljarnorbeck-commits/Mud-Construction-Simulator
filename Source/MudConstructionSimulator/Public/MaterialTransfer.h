#pragma once

#include "Earthwork.h"

namespace MaterialTransfer
{
// A loader's lift linkage describes an arc. Its horizontal projection during
// a pure raise/lower is not a new bite. Only forward drive and rollback can
// feed the mouth, and both are bounded by the actual path of the cutting edge.
inline double LoaderStroke(double EdgeAdvance, double Driven, double Rollback)
{
    return std::clamp(EdgeAdvance, 0., std::max(0., Driven) + std::max(0., Rollback));
}

// All distances in metres. Only travel into the mouth can gather soil.
inline double BucketBite(double Width, double Depth, double Travel, double OpenFraction,
    double Free, double FlowLimit)
{
    const double Swept = Width * std::max(0., Depth) * std::max(0., Travel);
    return std::max(0., std::min({Free, FlowLimit, Swept * std::clamp(OpenFraction, 0., 1.)}));
}

// Bulk discharge through an open tailgate in m3/s. A deep head keeps material
// flowing at shallower angles. Damp cohesive fines can leave a heel until the
// operator raises the bed further. Use the mixture, not the largest constituent.
inline double BedFlow(const Earthwork::Load& Cargo, double Capacity, double Wetness, double Pitch)
{
    const double Volume = Cargo.Volume();
    if (Volume <= 0. || Capacity <= 0.) return 0.;
    const double Wet = std::clamp(Wetness, 0., 1.);
    const double Head = std::sqrt(std::clamp(Volume / Capacity, 0., 1.));
    double Repose = 0., Adhesion = 0.;
    for (size_t I = 0; I < Earthwork::MaterialCount; ++I)
    {
        const auto& P = Earthwork::MaterialTable[I];
        const double Fraction = Cargo.Volumes[I] / Volume;
        Repose += Fraction * (P.DryRepose + Wet * (P.WetRepose - P.DryRepose));
        Adhesion += Fraction * P.Cohesion * Wet;
    }
    // Sliding against the liner requires less tilt than bulk failure in a pile.
    const double Start = std::clamp(.62 * Repose + 42. * Adhesion + 5. * (1. - Head), 20., 36.);
    const double Opening = std::clamp((Pitch - Start) / 10., 0., 1.);
    return 8. * (.55 + .65 * Head) * std::sqrt(Opening) / (1. + 2.5 * Adhesion);
}
}
