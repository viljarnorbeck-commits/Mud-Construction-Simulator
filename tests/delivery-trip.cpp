#include "DeliveryTrip.h"
#include <cassert>

namespace
{
struct Point
{
    double X,Y;
    Point(double XValue, double YValue) : X(XValue), Y(YValue) {}
};
const Point Yard(0,0), Target(100,0);
const double StepSeconds = 1./60.;

struct TestTrip : DeliveryTrip::Journey<Point>
{
    using Journey::Resume;
    auto Snapshot() const { return State; }
    TestTrip()
    {
        std::vector<Point> Route;
        for (int I=0; I<=100; ++I) Route.emplace_back(I,0.);
        Configure(Route,Route.front(),16.,Route.back(),8.,6.,14.);
    }
};

Earthwork::Load GravelLoad(double Volume)
{
    Earthwork::Load Result;
    Result.Add(Earthwork::Material::Gravel,Volume);
    return Result;
}

void Travel(TestTrip& Trip,int Start,int End,double Offset=0.)
{
    const int Direction = Start < End ? 1 : -1;
    for (int I=5*Start; I!=5*End; I+=Direction)
        Trip.Drive({I/5.,Offset},{(I+Direction)/5.,Offset},Direction*.2,StepSeconds,false);
}
}

int main()
{
    TestTrip T;
    T.Pickup({17,0},GravelLoad(8.));
    Earthwork::Load Dirt; Dirt.Add(Earthwork::Material::Soil,12.);
    T.Pickup(Yard,Dirt);
    assert(!T.EnRoute() && T.LoadedM3()==0.);
    T.Pickup(Yard,GravelLoad(6.5));
    assert(T.EnRoute() && !T.AtDestination());
    T.Drive(Yard,Target,.2,StepSeconds,false);
    assert(!T.EnRoute() && T.LoadedM3()==0.);
    T.Pickup(Yard,GravelLoad(6.5));
    T.Drive({74,0},{74.2,0},.2,StepSeconds,false);
    assert(!T.EnRoute());
    T.Pickup(Yard,GravelLoad(6.5));
    T.Drive(Yard,{.1,0},.1,StepSeconds,true);
    assert(!T.EnRoute());
    // Missing a gate by a metre does not count. A legal alternative does.
    T.Pickup({0,15},GravelLoad(6.5));
    Travel(T,0,100,15.);
    assert(!T.AtDestination() && T.NextGate().X==17.);
    T.Reset();
    T.Pickup({0,12},GravelLoad(6.5));
    Travel(T,0,40,12.);
    const double Gate = T.NextGate().X;
    Travel(T,40,10,12.);
    assert(T.NextGate().X==Gate);
    Travel(T,10,100,12.);
    assert(T.AtDestination() && !T.Complete());
    // Only the original 6.5 m3 of an 8 m3 mixed-gravel payload is eligible.
    const auto Mark = T.Release({100,12},8.,GravelLoad(4.));
    const auto Saved = T.Snapshot();
    assert(T.InFlightM3()==3.25 && T.LoadedM3()==3.25 && T.DeliveredM3()==0.);
    TestTrip Restored;
    assert(!Restored.Resume(Saved,Yard,4.) && !Restored.Resume(Saved,{100,12},2.));
    assert(Restored.Resume(Saved,{100,12},4.));
    T = Restored;
    const Point Outside(109.,0.);
    T.Resolve(Mark,.125); // caught on another bed
    T.Resolve(Mark,.125,&Outside);
    T.Resolve(Mark,3.75,&Target);
    assert(!T.Complete() && !T.NeedsRetry() && T.DeliveredM3()<3.25);
    const auto Last = T.Release({100,12},4.,GravelLoad(4.));
    T.Resolve(Last,4.,&Target);
    const double Delivered = T.DeliveredM3();
    T.Resolve(Last,4.,&Target);
    assert(T.Complete() && T.DeliveredM3()==Delivered && Delivered<6.5);

    T.Reset();
    T.Pickup(Yard,GravelLoad(6.));
    Travel(T,0,35);
    assert(T.Release({35,0},6.,GravelLoad(.5)).Trip==0);
    T.Pickup({35,0},GravelLoad(.5));
    Travel(T,35,100);
    assert(T.NeedsRetry() && !T.AtDestination());
    T.Reset();
    T.Pickup(Yard,GravelLoad(6.));
    Travel(T,0,100);
    const auto Attempt = T.Release(Target,6.,GravelLoad(6.));
    T.Resolve(Attempt,5.5,&Target);
    T.Resolve(Attempt,.5,&Outside);
    assert(T.NeedsRetry());
    Travel(T,100,0);
    T.Pickup(Yard,GravelLoad(6.));
    assert(T.DeliveredM3()==0. && !T.NeedsRetry());
    Travel(T,0,100);
    const auto Retry = T.Release(Target,6.,GravelLoad(6.));
    T.Resolve(Attempt,6.,&Target);
    assert(!T.Complete() && T.InFlightM3()==6.);
    T.Resolve(Retry,6.,&Target);
    assert(T.Complete());
}
