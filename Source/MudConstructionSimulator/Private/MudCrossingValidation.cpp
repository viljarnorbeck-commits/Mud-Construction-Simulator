#include "MudGameMode.h"
#include "MudMachine.h"
#include "MudTerrain.h"
#include "LoaderValidation.h"
#include "Dom/JsonObject.h"

// Real Valley terrain, production driving, loading, grading and disk persistence.
// Bulk excavation/fill is accelerated through the same column ledger as the tools.
bool AMudOperator::VerifyBuiltCrossing()
{
    using namespace Earthwork;
    if (Terrain->Fords.IsEmpty() || Terrain->Piles.Num() < 3 || Fleet.Num() != 5) return false;
    constexpr double Dt = 1. / 60.;
    // Leave space for trees and boulders on opposing banks. The marker centreline runs into two mature trees
    // on the exit bank. Keep their real collisions enabled on both runs.
    const FVector2D Ford(FMath::RoundToDouble(Terrain->Fords.Last().X),
        FMath::RoundToDouble(Terrain->Fords.Last().Y)-1.);
    const auto At = [&](double X, double Y=0.) { return Ford + FVector2D(X,Y); };
    const auto Start=At(-26,-.25);
    auto* Truck = Fleet[3];
    auto* Dozer = Fleet[0];
    const auto Park = [&](AMudMachine* V, FVector2D P)
    {
        V->StopWork();
        V->Position=P;
        V->Heading=0;
        V->RolledSide=0;
        V->UpdatePose(*Terrain);
    };
    const auto Balance = [&]()
    {
        double Mass=Terrain->MaterialBalance();
        for (auto* Vehicle : Fleet) Mass+=Vehicle->Cargo.Mass();
        return Mass;
    };
    const auto Step = [&](AMudMachine* V,double Power)
    {
        V->Drive(Dt,Power,0,Power==0,*Terrain,Fleet);
        V->Work(Dt,0,0,*Terrain,Fleet);
        Terrain->AdvancePours(Dt);
        Terrain->AdvanceSoil(Dt);
    };
    const auto Traverse = [&]()
    {
        Park(Truck,Start);
        for (int I=0; I<2700 && Truck->Position.X<At(32).X; ++I) Step(Truck,1);
        UE_LOG(LogTemp,Display,TEXT("Crossing end X %.3f speed %.3f grip %.3f water %.3f"),
            Truck->Position.X,Truck->Speed,Truck->Grip,Truck->Water);
        Truck->Halt();
        return Truck->Position.X-Start.X;
    };
    const auto Original=Terrain->SaveTerrain();
    const FMudPile& Source=Terrain->Piles[2];
    const auto Payload = [&](){ return Terrain->DrawFromPile(Source,Source.Center,Truck->Capacity()*.8); };
    Truck->Cargo=Payload();
    const auto Reference=Truck->Cargo;
    const double Before=Traverse();
    UE_LOG(LogTemp,Display,TEXT("Crossing raw %.3f m, load %.4f m3"),Before,Reference.Volume());
    if (Before>=58 || Reference.Volume()<10 || !Terrain->RestoreTerrain(Original)) return false;
    Truck->Cargo={};
    if (!RunLoaderValidation(*Terrain,Fleet,true)) return false;
    const double Loaded=Truck->Cargo.Volume(), Initial=Balance();
    if(FMath::Abs(Initial)>.001) return false;
    const double OldBed=Terrain->MeshHeight(Ford);
    const double Bank=FMath::Min(Terrain->Height(At(-32)),Terrain->Height(At(32)));
    const double Crown=FMath::Max(Terrain->Height(Ford)+Terrain->WaterDepth(Ford)+.55,Bank-4.5);
    // Cut the approaches. Batter shoulders into existing banks rather than
    // extruding a rectangular platform. Keep every tonne, including excess.
    Earthwork::Load Spoil;
    const auto Target = [&](int X)
    {
        return FMath::Lerp(Crown,Bank,FMath::Abs(X)/32.);
    };
    for(int X=-32;X<=32;++X)
        for(int Y=-17;Y<=17;++Y)
            Spoil.Receive(Terrain->Excavate(At(X,Y),.49,80.,Target(X)+.58*FMath::Max(0,FMath::Abs(Y)-4)));
    const double Cut=Spoil.Volume();
    double Need=0;
    const auto FillDepth = [&](int X,int Y)
    {
        return FMath::Max(0.,Target(X)-.52*FMath::Max(0,FMath::Abs(Y)-4)-Terrain->Height(At(X,Y)));
    };
    for(int X=-32;X<=32;++X)
        for(int Y=-17;Y<=17;++Y) Need+=FillDepth(X,Y);
    // Harvest in shallow lifts. Stopping halfway across a pile must not
    // leave a vertical cut or consume the subsoil beneath the depot.
    for(int Lift=0; Lift<24 && Spoil.Volume()<Need; ++Lift)
    {
        for(const FMudPile& Pile : Terrain->Piles)
        {
            if(!IsAggregate(Pile.Material)) continue;
            const int R=FMath::CeilToInt(Pile.Radius);
            for(int X=-R;X<=R && Spoil.Volume()<Need;++X)
                for(int Y=-R;Y<=R && Spoil.Volume()<Need;++Y)
                {
                    const FVector2D Offset(X,Y);
                    const double Depth=Pile.Height*(1.-Offset.Size()/Pile.Radius)-Lift*.4;
                    if(Depth<=0) continue;
                    const auto P=Pile.Center+Offset;
                    Spoil.Receive(Terrain->Excavate(P,.49,80,Terrain->Height(P)-FMath::Min(.4,Depth)));
                }
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Crossing cut %.3f m3, available %.3f, required %.3f"),Cut,Spoil.Volume(),Need);
    if(Spoil.Volume()+.001<Need) return false;
    for(int X=-32;X<=32;++X)
        for(int Y=-17;Y<=17;++Y) Terrain->Deposit(At(X,Y),.49,Spoil.Take(FillDepth(X,Y)));
    Terrain->Deposit(Source.Center+FVector2D(25,0),4,Spoil);
    // Stage at the access road, then drive the loaded truck to the unfinished
    // surface, unload through the tipper and spread with the D6.
    Park(Truck,Start);
    for(int I=0; I<720 && Truck->Position.X<At(-10).X; ++I) Step(Truck,.65);
    const double Haul=Truck->Position.X-Start.X;
    Truck->Halt();
    const FVector2D Dump(Truck->ToolPoint());
    Truck->ToggleUnload();
    for(int I=0;I<420;++I) Step(Truck,0);
    Terrain->SettlePours();
    const double Tipped=Loaded-Truck->Cargo.Volume();
    Park(Truck,At(-52,15));
    Park(Dozer,Dump-FVector2D(7,0));
    if(!Dozer->bGrade) Dozer->ChangeGroup();
    Dozer->ToggleTool();
    double Graded=0;
    for(int I=0;I<480 && Dozer->Position.X<Dump.X+5;++I)
    {
        Step(Dozer,.8);
        Graded+=Dozer->GetLastWorkVolume();
    }
    Dozer->Halt();
    if(Dozer->Cargo.Volume()>Epsilon) Dozer->ToggleUnload();
    for(int I=0;I<120;++I) Step(Dozer,0);
    Park(Dozer,At(-48,-14));
    Terrain->SettlePours();
    Truck->Cargo.Receive(Payload());
    Active=3;
    Park(Truck,Start);
    const double Built=Terrain->MeshHeight(Ford);
    const double Error=FMath::Abs(Balance()-Initial);
    UE_LOG(LogTemp,Display,TEXT("Crossing hauled %.3f m tipped %.4f m3 graded %.4f m3 bed %.3f -> %.3f mass error %.9f t"),
        Haul,Tipped,Graded,OldBed,Built,Error);
    Truck->SetWorkLights(true);
    // Leave the parked hauler mid-lift. It must not snap back to zero on load.
    auto* Hauler=Fleet[2];
    Hauler->Bed={17.,21.,true};
    Hauler->UpdatePose(*Terrain);
    Dozer->BladeContact.Compressed=.07;
    Dozer->BladeLift=.51;
    Dozer->BladeDatum=Built;
    if(!WriteProgress()) return false;
    Hauler->Bed={};
    Dozer->StopWork();
    // Invalidate both vehicle and road so a no-op restore cannot pass.
    Truck->Cargo={};
    Truck->Position=At(-55);
    Truck->SetWorkLights(false);
    Active=INDEX_NONE;
    if(!Terrain->RestoreTerrain(Original) || !RestoreProgress()) return false;
    const double RestoreError=FMath::Abs(Balance()-Initial);
    const bool Restored=Active==3 && Truck->WorkLightsOn() && Truck->Position.Equals(Start,.001) &&
        Hauler->Bed.Manual && Hauler->Bed.ManualTarget==21. && Hauler->BedAngle()==17. &&
        FMath::IsNearlyEqual(Dozer->BladeContact.Compressed,.07) && FMath::IsNearlyEqual(Dozer->BladeLift,.51) &&
        FMath::IsNearlyEqual(Dozer->BladeDatum.Get(-1.),Built) &&
        FMath::Abs(Terrain->MeshHeight(Ford)-Built)<.001 && RestoreError<.001;
    const double After=Traverse();
    const double FinalError=FMath::Abs(Balance()-Initial);
    bool Retained=true;
    for(size_t I=0;I<MaterialCount;++I)
        Retained &= FMath::Abs(Truck->Cargo.Volumes[I]-Reference.Volumes[I])<.00001;
    UE_LOG(LogTemp,Display,TEXT("Crossing restored %d delta %.9f t, travel %.3f -> %.3f m retained %d roll %d final error %.9f t"),
        Restored,RestoreError,Before,After,Retained,Truck->RolledSide,FinalError);
    return Cut>0 && Haul>8 && Tipped>.5 && Graded>.001 && Built>OldBed+1 && Restored &&
        After>=58 && After>Before+10 && Retained && Truck->RolledSide==0 && Error<.001 && FinalError<.001;
}
