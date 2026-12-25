#include "DozerRig.h"
#include "TrackGround.h"
#include "RunningGear.h"
#include "TerrainPassage.h"
#include <cassert>
#include <iostream>
using namespace DozerRig;
static double Distance(Point A,Point B){return std::sqrt(std::pow(A.X-B.X,2)+std::pow(A.Y-B.Y,2)+std::pow(A.Z-B.Z,2));}
// A 1-Lipschitz distance function sampled along the shorter ram. Subtract
// half the sample spacing to bound the continuous minimum from below.
static double Gap(Point A,Point B,Point C,Point D)
{
    const Point V{D.X-C.X,D.Y-C.Y,D.Z-C.Z};
    double Bound=1.e6;
    for(int I=0;I<=64;++I)
    {
        const double T=I/64.;
        const Point P{A.X+(B.X-A.X)*T,A.Y+(B.Y-A.Y)*T,A.Z+(B.Z-A.Z)*T};
        const double U=std::clamp(((P.X-C.X)*V.X+(P.Y-C.Y)*V.Y+(P.Z-C.Z)*V.Z)/(V.X*V.X+V.Y*V.Y+V.Z*V.Z),0.,1.);
        Bound=std::min(Bound,Distance(P,{C.X+V.X*U,C.Y+V.Y*U,C.Z+V.Z*U}));
    }
    return Bound-Distance(A,B)/128.;
}
static Point Frame(double Lift,Point P)
{
    const auto N=Neutral(Lift);const double S=(N.Z+Pin.Z-Pivot.Z)/PushLength,C=std::sqrt(1-S*S);
    return {Pivot.X+C*P.X-S*P.Z,Pivot.Y+P.Y,Pivot.Z+S*P.X+C*P.Z};
}
static Point InBlade(Point P,double Lift,double Yaw,double Tilt)
{
    const auto O=Origin(Lift,Yaw,Tilt);P={P.X-O.X,P.Y-O.Y,P.Z-O.Z};
    P=Pitch(P,-FrameAngle(Lift));
    const double A=Yaw*Pi/180,B=Tilt*Pi/180;
    const double X=P.X*std::cos(A)+P.Y*std::sin(A),Y=-P.X*std::sin(A)+P.Y*std::cos(A);
    return {X,Y*std::cos(B)-P.Z*std::sin(B),Y*std::sin(B)+P.Z*std::cos(B)};
}
static double PanelBack(double Z,double Y)
{
    return FaceX(Z,Y)-Thickness;
}
int main()
{
    static_assert(StripWidth*StripCount>3.43999 && StripWidth*StripCount<3.44001);
    for(int I=0;I<StripCount;++I)
    {
        const auto A=StripEdge(I),B=StripEdge(StripCount-1-I);
        assert(std::abs(A.X-B.X)<1e-10 && std::abs(A.Y+B.Y)<1e-10 && A.Z==B.Z);
    }
    int Poses=0;
    double MinGap=1.e6;
    for(double Lift=MinLift;Lift<=MaxLift+.001;Lift+=.07)for(double Yaw=-25;Yaw<=25;Yaw+=1)for(double Tilt=-8;Tilt<=8;Tilt+=1)
    {
        const auto O=Origin(Lift,Yaw,Tilt),R=BladeRotate(Pin,Lift,Yaw,Tilt);
        assert(Distance({O.X+R.X,O.Y+R.Y,O.Z+R.Z},Frame(Lift,{PushLength,0,0}))<1e-8);
        // C-frame beam corners remain behind the moldboard, even at full yaw/tilt.
        for(double X:{0.,PushLength-100,PushLength-72})for(double Y:{-166.5,166.5})for(double Z:{-17.,20.})
        {
            const auto P=InBlade(Frame(Lift,{X,Y,Z}),Lift,Yaw,Tilt);
            if(P.Z>-26.5&&P.Z<94&&std::abs(P.Y)<172)assert(P.X<PanelBack(P.Z,P.Y)-1);
        }
        for(double Side:{-1.,1.})
        {
            const Point Base=Frame(Lift,DozerRig::Side(AngleBase,Side));
            const auto Q=BladeRotate(DozerRig::Side(AngleEnd,Side),Lift,Yaw,0),N=Neutral(Lift);
            const Point End{N.X+Pin.X+Q.X,N.Y+Pin.Y+Q.Y,N.Z+Pin.Z+Q.Z};
            assert(Distance(Base,End)>AngleBarrel&&Distance(Base,End)<AngleBarrel*1.95);
            const auto Foot=DozerRig::Side(LiftBase,Side),Head=Frame(Lift,DozerRig::Side(LiftEnd,Side));
            // Include the gland collars, not just the bare rod axes.
            MinGap=std::min(MinGap,Gap(Base,End,Foot,Head)-1.13*(9+7));
            assert(MinGap>1);
            // Sample the cylinder axis with its barrel radius against the real curved panel.
            for(int I=0;I<=30;++I) {
                const double T=I/30.;const auto P=InBlade({Base.X+(End.X-Base.X)*T,Base.Y+(End.Y-Base.Y)*T,Base.Z+(End.Z-Base.Z)*T},Lift,Yaw,Tilt);
                if(P.Z>-26.5&&P.Z<94&&std::abs(P.Y)<172)assert(P.X+7<PanelBack(P.Z,P.Y));
            }
        }
        const auto N=Neutral(Lift),BaseOffset=BladeRotate(RollBase,Lift,Yaw,0),EndOffset=BladeRotate(RollEnd,Lift,Yaw,Tilt);
        const Point TiltBase{N.X+Pin.X+BaseOffset.X,N.Y+Pin.Y+BaseOffset.Y,N.Z+Pin.Z+BaseOffset.Z};
        const Point TiltEnd{O.X+EndOffset.X,O.Y+EndOffset.Y,O.Z+EndOffset.Z};
        assert(Distance(TiltBase,TiltEnd)>RollBarrel&&Distance(TiltBase,TiltEnd)<RollBarrel*1.95);
        for(double Side:{-1.,1.}) {
            const auto Foot=DozerRig::Side(LiftBase,Side),Head=Frame(Lift,DozerRig::Side(LiftEnd,Side));
            assert(Gap(TiltBase,TiltEnd,Foot,Head)>1.13*(6.5+9));
            assert(Distance(Foot,Head)>LiftBarrel&&Distance(Foot,Head)<LiftBarrel*1.95);
            for(int I=0;I<=30;++I) {
                const double T=I/30.;
                const auto P=InBlade({Foot.X+(Head.X-Foot.X)*T,Foot.Y+(Head.Y-Foot.Y)*T,Foot.Z+(Head.Z-Foot.Z)*T},Lift,Yaw,Tilt);
                if(P.Z>-26.5&&P.Z<94&&std::abs(P.Y)<HalfBlade)assert(P.X+8<PanelBack(P.Z,P.Y));
            }
            for(int I=0;I<=20;++I) {
                const double T=I/20.;const auto P=Frame(Lift,{PushLength-80+80*T,Side*PushHalfWidth*(1-T),0});
                assert(P.X-12>205||P.Z-20>90); // Fork is ahead of, or above, the front idler.
                const auto Q=InBlade(P,Lift,Yaw,Tilt);
                if(Q.Z>-26.5&&Q.Z<94&&std::abs(Q.Y)<172)assert(Q.X+9<PanelBack(Q.Z,Q.Y));
            }
        }
        for(int I=0;I<=30;++I) {
            const double T=I/30.;const auto P=InBlade({TiltBase.X+(TiltEnd.X-TiltBase.X)*T,TiltBase.Y+(TiltEnd.Y-TiltBase.Y)*T,TiltBase.Z+(TiltEnd.Z-TiltBase.Z)*T},Lift,Yaw,Tilt);
            if(P.Z>-26.5&&P.Z<94&&std::abs(P.Y)<172)assert(P.X+6.5<PanelBack(P.Z,P.Y));
        }
        ++Poses;
    }
    const auto Flat=[](double,double){return 0.;};
    assert(std::abs(TrackGround::Fit(Flat,1.65,.405,1.1,.305).Height)<1e-9);
    const auto Mound=[](double X,double Y){return .65*std::exp(-X*X/1.2)*std::exp(-std::pow(std::abs(Y)-1.1,2)/.1);};
    const auto S=TrackGround::Fit(Mound,1.65,.405,1.1,.305);assert(S.Height>.6);
    const auto Between=[](double X,double Y){return .9*std::exp(-X*X)*std::exp(-Y*Y/.02);};
    assert(TrackGround::Fit(Between,1.65,.405,1.1,.305).Height<.001); // Centre rock is still a belly obstacle.
    const auto Plane=[](double X,double Y){return .2*X+.1*Y;};
    assert(TerrainPassage::BellyPenetration(Plane,-2.235,2.6,1.14,.36,.86)==0);
    const double Light=DraftKN(Earthwork::Material::Soil,.1,3.44,.12,1,0);
    const double Deep=DraftKN(Earthwork::Material::Soil,.1,3.44,.6,1,0);
    const double Huge=DraftKN(Earthwork::Material::Soil,.1,3.44,1.5,12,0);
    assert(Light>0&&Deep>Light*2&&Huge>19*4.8);
    assert(DraftKN(Earthwork::Material::Rock,.1,3.44,.6,1,0)>Deep);
    const Earthwork::Layer Loose{Earthwork::Material::Soil,1,0,true};
    const Earthwork::Layer Packed{Earthwork::Material::Soil,1,.85,true};
    const Earthwork::Layer Fixed{Earthwork::Material::Rock,1,0,false};
    const Earthwork::Layer Stone{Earthwork::Material::Rock,1,0,true};
    assert(StripDraftKN(Packed,.2,.3,25)>StripDraftKN(Loose,.2,.3,25));
    assert(StripDraftKN(Fixed,.2,.15,0)>StripDraftKN(Stone,.2,.15,0));
    assert(StripDraftKN(Fixed,.2,-.01,0)==0);
    // The drivetrain can stall before the first cut. Pressure must mobilise
    // some loose material once, with a finite, frame-rate independent limit.
    constexpr double Dt=1./60;
    assert(CutBudget(Dt,0,0)==0 && CutBudget(Dt,-.02,0)==0);
    assert(CutBudget(Dt,.03*Dt,0)>Earthwork::Epsilon);
    double Pressed=0;
    for(int Hz:{30,60,120})
    {
        BladeContact Face;
        const double Step=1./Hz;
        assert(Face.Press(Step,0,105)==0);
        Face.PullKN=85;
        assert(Face.Press(Step,0,Huge)==0);
        assert(Face.Press(Step,-.01,105)==0);
        Face.WedgeKN=86;
        assert(Face.Press(Step,0,105)==0);
        Face.WedgeKN=0;
        double Displaced=0;
        for(int I=0;I<Hz*12;++I)
            Displaced+=StripCount*CutBudget(Step,0,Face.Press(Step,0,105));
        assert(Displaced>.2&&Displaced<.61&&Face.Press(Step,0,105)==0);
        if(Pressed>0)assert(std::abs(Displaced-Pressed)<1e-9);
        Pressed=Displaced;
        Face.PullKN=0;Face.Press(Step,0,105);Face.PullKN=85;
        assert(Face.Press(Step,0,105)==0); // throttle cycling cannot excavate
        Face.Press(Step,.02,105);
        assert(Face.Press(Step,0,105)>0);
    }
    // Reproduce a locked blade with slightly more passive resistance than
    // available pull. Releasing loose volume lowers the face pressure and
    // should restore motion without reducing the drivetrain force limit.
    const auto Breakaway=[Dt](bool Yield)
    {
        RunningGear::SoilDrivetrain Gear;
        BladeContact Face;
        double V=0,Position=0,Depth=.85;
        for(int I=0;I<180;++I)
        {
            const double Draft=DraftKN(Earthwork::Material::Soil,.1,3.44,Depth,0,0);
            Face.PullKN=19*Gear.EnginePull(1,true);
            V=Gear.Advance(V,1,2.35,.85,0,.405,1,0,true,false,Dt,Draft/19);
            const double Motion=V*Dt;
            Position+=Motion;
            const double Stroke=Yield?Face.Press(Dt,Motion,Draft):0;
            const double Cut=StripCount*CutBudget(Dt,Motion,Stroke);
            Depth=std::max(0.,Depth-Cut/3.44);
        }
        return Position;
    };
    const double Locked=Breakaway(false),Released=Breakaway(true);
    std::cout<<"Blade on loose bank: rigid "<<Locked<<" m, yielding "<<Released
        <<" m; finite press "<<Pressed<<" m3 at 30/60/120 Hz\n";
    assert(Locked<1e-6&&Released>.5);
    RunningGear::SoilDrivetrain Small,Large,Dry;double SpeedSmall=0,SpeedLarge=0,SpeedDry=0;
    for(int I=0;I<600;++I) {
        SpeedSmall=Small.Advance(SpeedSmall,1,2.35,.85,0,.405,1,0,true,false,1./60,Light/19);
        SpeedLarge=Large.Advance(SpeedLarge,1,2.35,.25,0,.405,1,0,true,false,1./60,Huge/19);
        SpeedDry=Dry.Advance(SpeedDry,1,2.35,.85,0,.405,1,0,true,false,1./60,Huge/19);
    }
    assert(SpeedSmall>.5);assert(SpeedLarge<.01);assert(Large.WheelSpeed>SpeedLarge+1);
    assert(SpeedDry<.01&&Dry.WheelSpeed<1); // High grip can stall the drivetrain rather than spin.
    std::cout<<"Minimum lift/angle ram gap bound "<<MinGap<<" cm\n";
    std::cout<<Poses<<" PAT poses: fixed hinge, frame/panel clearance and hydraulic envelope passed; distributed track support and centre rock passed; small draft "<<Light<<" kN, deep "<<Deep<<" kN, overload "<<Huge<<" kN with bandspin\n";
}
