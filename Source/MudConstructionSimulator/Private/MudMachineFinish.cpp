#include "MudMachine.h"
#include "MudTerrain.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Dom/JsonObject.h"

// Rendering state only. It never contributes to the cargo or soil ledger.
void AMudMachine::BindFinish()
{
    using namespace MachineFinish;
    TInlineComponentArray<UMeshComponent*> Parts(this);
    for(auto* Mesh:Parts)
    {
        bool Eligible=false,Tread=false,Liner=false;
        for(int32 I=0;I<Mesh->GetNumMaterials();++I)
        {
            auto* Mat=Mesh->GetMaterial(I);
            if(!Mat)continue;
            const auto NameId=Mat->GetFName();
            if(NameId==TEXT("WorkLens") || NameId==TEXT("TailLens") || NameId==TEXT("MarkerLens") ||
                NameId==TEXT("CabLCD") || NameId==TEXT("CabTellTale"))
                LampSurfaces.AddUnique(Mesh);
            Tread|=NameId==TEXT("Tyre");
            Liner|=NameId==TEXT("BedLiner");
            Eligible|=NameId==TEXT("Tyre")||NameId==TEXT("Rubber")||NameId==TEXT("Chassis")||
                NameId==TEXT("Amber")||NameId==TEXT("Ochre")||NameId==TEXT("Teal")||
                NameId==TEXT("WornSteel")||NameId==TEXT("CuttingEdge")||NameId==TEXT("Steel")||
                NameId==TEXT("BedLiner")||NameId==TEXT("DozerMouldboard");
        }
        if(!Eligible)continue;
        // Protected cab controls, glass, rams and payload use their own finishes.
        if(DriverSeat&&Mesh->IsAttachedTo(DriverSeat->GetAttachParent()))continue;
        if(const auto* Static=Cast<UStaticMeshComponent>(Mesh))
        {
            FVector Size=Static->GetComponentScale().GetAbs();
            if(const auto* Instances=Cast<UInstancedStaticMeshComponent>(Static))
            {
                FTransform First;
                if(Instances->GetInstanceTransform(0,First,true))Size=First.GetScale3D().GetAbs();
            }
            const double Area=FMath::Max3(Size.X*Size.Y,Size.Y*Size.Z,Size.Z*Size.X);
            Mesh->SetCustomPrimitiveDataFloat(4,float(FMath::Clamp(FMath::Sqrt(Area),.045,5.)-1));
        }
        int32 Group=INDEX_NONE;
        for(const auto& Wheel:Wheels)
            if(Mesh->IsAttachedTo(Wheel.Hub)){Group=Wheel.LateralM<0?Left:Right;break;}
        for(const auto& Track:Tracks)
            if(Mesh==Track.Shoes||Mesh==Track.Grousers) Group=Track.LateralM<0?Left:Right;
        if(Group==INDEX_NONE)
        {
            auto* Contact=TipBed?TipBed.Get():Tool.Get();
            if(Contact&&Mesh->IsAttachedTo(Contact))Group=Implement;
            else if(GetActorTransform().InverseTransformPosition(Mesh->Bounds.Origin).Z<133 &&
                !(BoomPivot&&Mesh->IsAttachedTo(BoomPivot)))Group=Lower;
        }
        if(Group==INDEX_NONE)continue;
        float Exposure=1.f;
        if(Group==Left||Group==Right)
        {
            // Tread blocks and shoes see the contact patch. The hub and rollers
            // see splash and dust, but their paint stays visible in deep clay.
            const bool Shoe=Tracks.ContainsByPredicate([Mesh](const auto& T){return T.Shoes==Mesh||T.Grousers==Mesh;});
            if(!Tread&&!Shoe)Exposure=.48f;
        }
        else if(Group==Implement&&TipBed&&!Liner)
        {
            // The outside of a tipped bed does not carry the load.
            Exposure=TruckTailgate&&Mesh->IsAttachedTo(TruckTailgate)?.56f:.29f;
        }
        FinishGroups[Group].Parts.Add({Mesh,Exposure});
    }
    ApplyFinish();
}

void AMudMachine::ApplyFinish()
{
    for(int32 I=0;I<MachineFinish::Count;++I)
    {
        auto& Group=FinishGroups[I];
        const auto& L=Finish[I];
        const FVector State(L.Soil,L.Wet,L.Dust);
        if(State.Equals(Group.Last,.006))continue;
        for(const auto& PartData:Group.Parts)
            PartData.Mesh->SetCustomPrimitiveDataVector3(0,State*PartData.Exposure);
        Group.Last=State;
    }
}

void AMudMachine::RoadFinish(const AMudTerrain& Terrain,double Dt,double Distance)
{
    using namespace MachineFinish;
    FinishTime+=Dt;
    FinishDistance+=Distance;
    if(FinishTime<.10 && FinishDistance<.35)return;
    for(auto& L:Finish)L.Dry(FinishTime);
    const auto Sample=[&](FVector2D XY,double Across,double Depth,double Share)
    {
        const double WaterLevel=FMath::Clamp(Terrain.WaterDepth(XY)/.32,0.,1.);
        const auto Type=Terrain.Surface(XY);
        const double Moisture=FMath::Max(Terrain.Wetness(XY),WaterLevel);
        const double Dose=(FinishDistance*(.19+FMath::Min(Depth,.45)*1.5)+WaterLevel*FinishTime*.6)*Share;
        Finish[Across<0?Left:Right].Contact(Type,Moisture,Dose,WaterLevel);
        Finish[Lower].Contact(Type,Moisture,Dose*(.074+.15*Moisture),WaterLevel*.33);
    };
    if(FinishDistance>.0001||Water>.005)
    {
        if(Tracks.Num())
        {
            const FVector2D Along=FVector2D(GetActorForwardVector()).GetSafeNormal();
            const FVector2D Across(-Along.Y,Along.X);
            for(const auto& Track:Tracks)
                for(double Offset:{-1.3,0.,1.3})
                    Sample(Position+Along*Offset+Across*Track.LateralM,Track.LateralM,Track.Soil.Sink,1./3);
        }
        else
            for(const auto& Wheel:Wheels)
                Sample(FVector2D(Wheel.Hub->GetComponentLocation())*.01,Wheel.LateralM,Wheel.Soil.Sink,2./Wheels.Num());
    }
    FinishTime=FinishDistance=0;
    ApplyFinish();
}

void AMudMachine::SaveFinish(FJsonObject& Row) const
{
    TArray<TSharedPtr<FJsonValue>> Data;
    for(const auto& L:Finish)
        for(double V:{L.Soil,L.Wet,L.Dust})Data.Add(MakeShared<FJsonValueNumber>(V));
    Row.SetArrayField(TEXT("surfaceFilm"),Data);
}

bool AMudMachine::ReadFinish(const FJsonObject& Row,MachineFinish::State& Out)
{
    MachineFinish::State Saved{};
    if(Row.HasField(TEXT("surfaceFilm")))
    {
        const TArray<TSharedPtr<FJsonValue>>* Data=nullptr;
        if(!Row.TryGetArrayField(TEXT("surfaceFilm"),Data)||Data->Num()!=3*MachineFinish::Count)return false;
        int32 Index=0;
        for(auto& L:Saved)
            for(double* V:{&L.Soil,&L.Wet,&L.Dust})
            {
                const auto& Value=(*Data)[Index++];
                if(!Value.IsValid()||!Value->TryGetNumber(*V)||!FMath::IsFinite(*V)||*V<0||*V>1)return false;
            }
    }
    Out=Saved;
    return true;
}

void AMudMachine::RestoreFinish(const MachineFinish::State& Saved)
{
    Finish=Saved;
    FinishTime=FinishDistance=0;
    for(auto& Group:FinishGroups)Group.Last=FVector(-1.);
    ApplyFinish();
}

void AMudMachine::AgeFinish(double Dt)
{
    FinishTime+=Dt;
    if(FinishTime<.5)return;
    for(auto& L:Finish)L.Dry(FinishTime);
    FinishTime=0;
    ApplyFinish();
}

void AMudMachine::SoilTool(const Earthwork::Load& Load,double Moisture)
{
    if(Load.Volume()<=Earthwork::Epsilon)return;
    const auto Type=Load.DominantMaterial();
    Finish[MachineFinish::Implement].Contact(Type,Moisture,Load.Volume()*(TipBed?.24:.74));
    ApplyFinish();
}
