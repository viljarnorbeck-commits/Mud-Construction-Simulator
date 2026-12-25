#include "MudGameMode.h"
#include "MudMachine.h"
#include "MudTerrain.h"
#include "Dom/JsonObject.h"

// Isolated Valley runs. Time and input go through the same accumulator and
// Step as live play. Fixtures modify terrain through the production ledger.
bool AMudOperator::VerifyMachineDynamics()
{
    using namespace Earthwork;
    constexpr double PositionTolerance=.02, SpeedTolerance=.02, VolumeTolerance=.001;
    constexpr double Dt=MachineMotion::StepClock::Interval;
    if(Fleet.Num()!=5)return false;
    const auto Original=Terrain->SaveTerrain();
    const auto Pits=Terrain->Pits;
    const FVector2D Start(Terrain->Start.X-18.,Terrain->Start.Y-18.);
    const double Z=Terrain->Height(Start);
    const auto Prepare=[&](Material Type,double Grade,double Cross,bool Wet)
    {
        if(!Terrain->RestoreTerrain(Original))return false;
        Terrain->Pits=Pits;
        if(Wet)Terrain->Pits.Add({Start,FVector2D(80.,80.)});
        for(int X=-8;X<=31;++X)for(int Y=-7;Y<=7;++Y)
        {
            const FVector2D P=Start+FVector2D(X,Y);
            const double Target=Z+X*Grade+Y*Cross;
            Terrain->Excavate(P,.49,1000.,Target-.65);
            Earthwork::Load Top; Top.Add(Type,FMath::Max(0.,Target-Terrain->Height(P)));
            Terrain->Deposit(P,.49,Top);
        }
        for(int I=0;I<Fleet.Num();++I)
        {
            auto* V=Fleet[I];
            V->StopWork(); V->Cargo={}; V->CargoWet=0; V->BedImpact={.5,0};
            V->RolledSide=0; V->RollProgress=0; V->Heading=0;
            V->Blade=V->BladeYaw=V->BucketTilt=0; V->bGrade=false;
            V->Position=Active==I?Start:Start+FVector2D(-55.,I*9.);
            V->UpdatePose(*Terrain);
        }
        Clock={};
        return true;
    };

    Active=3;
    auto* Truck=Fleet[Active];
    bool Passed=true;
    double DrySpeed[2]{},Braking[2]{};
    for(int Site=0;Site<3;++Site)for(int Loaded=0;Loaded<2;++Loaded)
    {
        if(!Prepare(Site==2?Material::Clay:Material::Gravel,Site==1?.09:0.,0.,Site==2))return false;
        if(Loaded)Truck->Cargo.Add(Material::Gravel,16.);
        Truck->UpdatePose(*Terrain);
        const double Initial=Terrain->MaterialBalance()+Truck->Cargo.Mass();
        for(int I=0;I<120;++I)Step(Dt,{1.});
        const double Speed=Truck->Speed, Sink=Truck->AxleSink;
        if(Site==0)DrySpeed[Loaded]=Speed;
        const double Travel=Truck->Position.X-Start.X;
        UE_LOG(LogTemp,Display,TEXT("Dynamics site %d loaded %d distance %.3f speed %.3f | %s"),
            Site,Loaded,Travel,Speed,*Truck->ContactReport());
        Passed&=FMath::IsFinite(Speed) && Truck->RolledSide==0 &&
            (Site==0?Travel>1.:Site==1?Speed<DrySpeed[Loaded] && Travel>.05:Sink>.05 && Speed<DrySpeed[Loaded]) &&
            FMath::Abs(Terrain->MaterialBalance()+Truck->Cargo.Mass()-Initial)<1.e-5;
        if(Site==0)
        {
            // Same initial speed, independent of the acceleration test.
            Truck->Speed=Truck->Drivetrain.WheelSpeed=4.;
            MachineMotion::Controls Stop; Stop.Brake=true;
            const double From=Truck->Position.X;
            for(int I=0;I<100;++I)Step(Dt,Stop);
            Braking[Loaded]=Truck->Position.X-From;
            Passed&=FMath::Abs(Truck->Speed)<.01;
        }
    }
    Passed&=DrySpeed[0]>DrySpeed[1] && Braking[1]>Braking[0]+.1;
    UE_LOG(LogTemp,Display,TEXT("Dynamics braking from 4m/s %.3f loaded %.3f mobility %d"),Braking[0],Braking[1],Passed);

    // A single short impulse must not flip a truck. On a bank the high
    // load's moment is sustained, well before the first parcel leaves.
    for(int Raised=0;Raised<2;++Raised)
    {
        if(!Prepare(Material::Gravel,0.,.61,false))return false;
        Truck->Cargo.Add(Material::Gravel,18.);
        Truck->Bed.Angle=Raised?47.:0.;
        Truck->UpdatePose(*Terrain);
        double Jump=0;
        // Hold the test load fixed to isolate roll response from discharge.
        for(int I=0;I<100;++I)
        {
            const double Prev=Truck->GetActorLocation().Z;
            Truck->Drive(Dt,0,0,true,*Terrain,Fleet);
            Jump=FMath::Max(Jump,FMath::Abs(Truck->GetActorLocation().Z-Prev));
        }
        UE_LOG(LogTemp,Display,TEXT("Dynamics bank raised %d side %d peak vertical step %.3f cm"),Raised,Truck->RolledSide,Jump);
        Passed&=(Raised?Truck->RolledSide==-1:Truck->RolledSide==0) && Jump<6.;
    }

    Active=0;
    auto* D=Fleet[Active];
    struct Outcome {FVector2D End; double Speed,Volume,Mass,Height;};
    Outcome Reference{};
    for(int Rate:{60,30,120,0})
    {
        if(!Prepare(Material::Soil,0.,0.,false))return false;
        Earthwork::Load Heap; Heap.Add(Material::Soil,2.);
        Terrain->Deposit(Start+FVector2D(6.,0.),1.8,Heap);
        const double Initial=Terrain->MaterialBalance();
        D->ToggleTool();
        double Moved=0;
        int Count=0;
        // 120 time units per second. The irregular run inserts 100 ms
        // frames without moving any control transition across a frame.
        for(int I=0;I<600;)
        {
            const int Span=Rate?120/Rate:((I%60)==0?12:2);
            MachineMotion::Controls Input;
            Input.Throttle=I<120?0.:I<420?.85:I<480?0.:-.65;
            Input.Steering=I>=240 && I<300?.14:0.;
            Input.A=I>=420 && I<480?1.:0.;
            Clock.Advance(Span/120.,Input,[&](double Interval,const MachineMotion::Controls& Controls)
            {
                Step(Interval,Controls); Moved+=D->GetLastWorkVolume(); ++Count;
            });
            I+=Span;
        }
        const Outcome Result{D->Position,D->Speed,Moved,Terrain->MaterialBalance()+D->Cargo.Mass()-Initial,
            Terrain->Height(Start+FVector2D(6.,0.))};
        if(Rate==60)Reference=Result;
        const double Error=FVector2D::Distance(Result.End,Reference.End);
        UE_LOG(LogTemp,Display,TEXT("Dynamics rate %d steps %d travel %.5f m moved %.6f m3 position error %.7f mass %.9f t"),
            Rate,Count,Result.End.X-Start.X,Moved,Error,Result.Mass);
        Passed&=Count==300 && Moved>.05 && Result.End.X>Start.X+.25 && Error<PositionTolerance &&
            FMath::Abs(Result.Speed-Reference.Speed)<SpeedTolerance &&
            FMath::Abs(Moved-Reference.Volume)<VolumeTolerance && FMath::Abs(Result.Mass)<1.e-5 &&
            FMath::Abs(Result.Height-Reference.Height)<.002;
    }
    UE_LOG(LogTemp,Display,TEXT("Dynamics validation passed %d"),Passed);
    return Passed;
}
