#pragma once
#include "SoilDraft.h"
#include <cmath>
#include <algorithm>
#include <array>

namespace DozerRig
{
constexpr double Pi=3.14159265358979323846;
constexpr double PushLength=420,PushHalfWidth=156,HalfBlade=172,MaxYaw=25,MaxTilt=8;
constexpr double MinLift=-.28,MaxLift=1.05;
struct Point { double X,Y,Z; };
constexpr Point Pivot{-115,0,51},Pin{-40,0,55};
// Centimetres. Lift terminates on the C-frame, yaw on the crosshead,
// roll on the blade. No yaw cylinder follows the blade's independent roll.
constexpr Point LiftBase{100,110,195},LiftEnd{PushLength-74,70,9};
constexpr Point AngleBase{PushLength-112,PushHalfWidth,32},AngleEnd{-22,84,28};
constexpr Point RollBase{-15,8,50},RollEnd{-39,-55,92};
constexpr double LiftBarrel=119,AngleBarrel=94,RollBarrel=51,Thickness=8;
constexpr Point Side(Point P,double Sign){return {P.X,P.Y*Sign,P.Z};}
inline double FrameAngle(double Lift){return std::asin(std::clamp((Lift*100+Pin.Z-Pivot.Z)/PushLength,-1.,1.));}
inline Point Pitch(Point P,double Angle){return {P.X*std::cos(Angle)-P.Z*std::sin(Angle),P.Y,P.X*std::sin(Angle)+P.Z*std::cos(Angle)};}
inline Point Rotate(Point P,double Yaw,double Tilt)
{
    const double A=Yaw*Pi/180,B=Tilt*Pi/180;
    const double Y=P.Y*std::cos(B)+P.Z*std::sin(B),Z=-P.Y*std::sin(B)+P.Z*std::cos(B);
    return {P.X*std::cos(A)-Y*std::sin(A),P.X*std::sin(A)+Y*std::cos(A),Z};
}
inline Point Neutral(double Lift)
{
    const double Z=Lift*100,Rise=Z+Pin.Z-Pivot.Z;
    return {Pivot.X+std::sqrt(std::max(0.,PushLength*PushLength-Rise*Rise))-Pin.X,0,Z};
}
inline Point BladeRotate(Point P,double Lift,double Yaw,double Tilt){return Pitch(Rotate(P,Yaw,Tilt),FrameAngle(Lift));}
inline Point Origin(double Lift,double Yaw,double Tilt)
{
    const auto N=Neutral(Lift),R=BladeRotate(Pin,Lift,Yaw,Tilt);
    return {N.X+Pin.X-R.X,N.Y+Pin.Y-R.Y,N.Z+Pin.Z-R.Z};
}
inline double Wing(double Across) { return std::max(0.,std::abs(Across)-117.)*.5; }
inline Point Edge(double Across) { return {12+Wing(Across),Across,-26.5}; }
// Draft and excavation share the centres of these strips on the visible lip.
constexpr int StripCount=12;
constexpr double StripWidth=2*HalfBlade/(100*StripCount); // metres
inline Point StripEdge(int I) { return Edge(HalfBlade*((2.*I+1)/StripCount-1)); }

inline double StripDraftKN(const Earthwork::Layer& Surface,double Wet,double Depth,double Yaw)
{
    const double Passive=SoilDraft::DraftKN(Surface.Type,Wet,StripWidth,Depth,0,Yaw);
    // Intact rock bears against the steel instead of flowing. Broken aggregate
    // is still diggable. Packing stiffens soil without increasing its mass.
    if(Surface.Type==Earthwork::Material::Rock&&!Surface.Loose)
        return Passive+std::max(0.,Depth)*StripWidth*1600.;
    return Passive*(1+.65*Surface.Packing);
}

struct BladeContact
{
    double PullKN=0, WedgeKN=0;
    double Compressed=0; // m, displacement already mobilised at this face

    // At breakaway the tracks can press a finite thickness of soil ahead of
    // the edge before the chassis moves. Neither elapsed time nor track spin
    // can replenish it. Only actual travel brings new ground to the blade.
    double Press(double Dt,double Travel,double DraftKN)
    {
        Compressed=std::max(0.,Compressed-std::abs(Travel));
        const double FaceKN=DraftKN-WedgeKN, Available=PullKN-WedgeKN;
        if(Dt<=0||Travel<0||FaceKN<=0||Available<=0||FaceKN<.75*Available)return 0;
        const double Limit=.16*std::clamp((Available/FaceKN-.45)/.55,0.,1.);
        const double Stroke=std::max(0.,std::min(Limit-Compressed,.16*Dt-Travel));
        Compressed+=Stroke;
        return Stroke;
    }
};

inline double CutBudget(double Dt,double ForwardTravel,double PressureTravel)
{
    // Reference m3 per strip. The cut plane and material resistance further
    // limit this budget. A reverse stroke or an idle blade excavates nothing.
    return std::min(5.*Dt,3.8*(std::max(0.,ForwardTravel)+PressureTravel))/StripCount;
}
struct ProfilePoint {double X,Z;};
inline constexpr std::array<ProfilePoint,7> Profile{{{12,-26.5},{0,-11},{-9,8},{-16,30},{-15,52},{-6,74},{13,94}}};
inline double FaceX(double Z,double Y){
    for(size_t I=1;I<Profile.size();++I)if(Z<=Profile[I].Z)
        return Profile[I-1].X+(Profile[I].X-Profile[I-1].X)*std::clamp((Z-Profile[I-1].Z)/(Profile[I].Z-Profile[I-1].Z),0.,1.)+Wing(Y);
    return Profile.back().X+Wing(Y);
}
using SoilDraft::DraftKN;
}
