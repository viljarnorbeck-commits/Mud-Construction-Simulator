#pragma once

#include "Earthwork.h"

// A label on a real packet. It contains no material of its own.
struct FDeliveryMark
{
    int Trip = 0;
    double GravelFraction = 0;
};

namespace DeliveryTrip
{
inline double Gravel(const Earthwork::Load& Cargo)
{
    return Cargo.Volumes[static_cast<size_t>(Earthwork::Material::Gravel)];
}

template<class Point>
class Journey
{
protected:
    struct Evidence
    {
        int Trip = 1, Gate = 0;
        Point Last{0.,0.};
        double OnBoard = 0., Falling = 0., Landed = 0.;
        bool Departed = false;
    } State;

    std::vector<Point> Gates;
    Point Yard{0.,0.}, Target{0.,0.};
    double YardRadius = 0., TargetRadius = 0., Minimum = 0., Width = 0.;
    static constexpr double Tolerance = 1.e-6;
    static double Distance(Point A, Point B) { return std::hypot(A.X - B.X, A.Y - B.Y); }

    bool Resume(const Evidence& Saved, Point Truck, double Volume)
    {
        if (Saved.Trip <= 0 || Saved.Gate < 0 || Saved.Gate > int(Gates.size()) ||
            Saved.OnBoard < 0 || Saved.OnBoard > Volume + Tolerance || Saved.Falling < 0 || Saved.Landed < 0 ||
            Saved.OnBoard + Saved.Falling + Saved.Landed > 24. + Tolerance ||
            (Saved.Gate && !Saved.Departed) ||
            ((Saved.Falling > 0 || Saved.Landed > 0) && Saved.Gate != int(Gates.size())) ||
            ((Saved.Departed || Saved.OnBoard > 0) && Distance(Truck,Saved.Last) > .01)) return false;
        State = Saved;
        return true;
    }

public:
    template<class Path>
    void Configure(const Path& Route, Point Depot, double LoadRadius, Point Drop, double DropRadius,
        double RequiredM3, double CorridorM)
    {
        Yard = Depot; Target = Drop; YardRadius = LoadRadius; TargetRadius = DropRadius;
        Minimum = RequiredM3; Width = CorridorM;
        Gates.clear();
        // The first witness lies beyond every legal pickup position. The
        // last is at the entrance to the delivery zone so a driver can reverse in.
        Point Last = Depot;
        for (const Point& P : Route)
        {
            if (Distance(P,Drop) <= DropRadius + 3.) break;
            if (Distance(P,Last) < (Gates.empty() ? LoadRadius + 1. : 12.)) continue;
            Last = P;
            Gates.push_back(P);
        }
        Gates.push_back(Drop);
        Reset();
    }

    void Reset()
    {
        const int Next = State.Trip == INT32_MAX ? 1 : State.Trip + 1;
        State = {};
        State.Trip = Next;
    }

    double LoadedM3() const { return State.OnBoard; }
    double DeliveredM3() const { return State.Landed; }
    double InFlightM3() const { return State.Falling; }
    bool EnRoute() const { return !Gates.empty() && !NeedsRetry() && (State.Departed || State.OnBoard + Tolerance >= Minimum); }
    bool AtDestination() const { return State.Departed && State.Gate == int(Gates.size()) && !NeedsRetry(); }
    bool Complete() const { return AtDestination() && State.Landed + Tolerance >= Minimum; }
    bool NeedsRetry() const
    {
        return State.Departed && State.OnBoard + State.Falling + State.Landed + Tolerance < Minimum;
    }
    Point NextGate() const
    {
        if (AtDestination() && !NeedsRetry()) return Target;
        if (State.OnBoard + Tolerance < Minimum || Gates.empty()) return Yard;
        return Gates[State.Gate];
    }

    void Pickup(Point Truck, const Earthwork::Load& Added)
    {
        if (Gates.empty() || Complete() || Distance(Truck,Yard) > YardRadius || Gravel(Added) <= 0.) return;
        if (State.Departed)
        {
            // A second run cannot add to a previous partial delivery.
            const double Remaining = State.OnBoard;
            Reset();
            State.OnBoard = Remaining;
        }
        State.Last = Truck;
        State.OnBoard += Gravel(Added);
    }

    // Called only by FMX Drive, after resolution of all obstacles and slip.
    void Drive(Point From, Point To, double Driven, double Dt, bool Rolled)
    {
        if (Complete()) { State.Last = To; return; }
        if (Gates.empty() || (!State.Departed && State.OnBoard <= 0.)) return;
        if (Rolled || Distance(From,State.Last) > .01 || Distance(From,To) > 24. * Dt + .001)
        {
            Reset();
            return;
        }
        State.Last = To;
        if (Driven <= 0. || State.OnBoard + Tolerance < Minimum || AtDestination()) return;
        State.Departed = true;
        const Point& P = Gates[State.Gate];
        const Point& Prev = State.Gate ? Gates[State.Gate - 1] : Yard;
        const double Len = Distance(P,Prev);
        if (Len <= 0.) return;
        const double Shift = State.Gate + 1 == int(Gates.size()) ? TargetRadius : 0.;
        const auto Along = [&](Point X)
        {
            return ((X.X-P.X)*(P.X-Prev.X) + (X.Y-P.Y)*(P.Y-Prev.Y)) / Len + Shift;
        };
        const double A = Along(From), B = Along(To);
        if (B <= A || A > 0. || B < 0.) return;
        const double T = -A / (B-A);
        const Point Hit(From.X + T*(To.X-From.X), From.Y + T*(To.Y-From.Y));
        if (Distance(P,Hit) <= std::hypot(Width,Shift)) ++State.Gate;
    }

    FDeliveryMark Release(Point Truck, double BeforeGravel, const Earthwork::Load& Released)
    {
        if (BeforeGravel <= 0. || State.OnBoard <= 0.) return {};
        const bool Qualified = AtDestination() && !Complete() && Distance(Truck,State.Last) <= .01;
        const double Ratio = std::clamp(State.OnBoard / BeforeGravel, 0., 1.);
        const double Amount = Ratio * Gravel(Released);
        State.OnBoard = std::max(0.,State.OnBoard - Amount);
        if (!Qualified || Amount <= 0.) return {};
        State.Falling += Amount;
        return {State.Trip,Ratio};
    }

    // Each share is resolved exactly once, when a receiving bed catches it
    // or when a particular terrain cell accepts it. Never credit spray or FX.
    void Resolve(FDeliveryMark Mark, double GravelM3, const Point* Cell = nullptr)
    {
        if (Mark.Trip != State.Trip || GravelM3 <= 0.) return;
        const double Amount = std::min(State.Falling,GravelM3 * Mark.GravelFraction);
        State.Falling -= Amount;
        if (Cell && Distance(*Cell,Target) <= TargetRadius) State.Landed += Amount;
    }
};
}
