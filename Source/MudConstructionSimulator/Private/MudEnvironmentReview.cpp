#include "MudMaterialReview.h"
#include "MudMachine.h"
#include "MudTerrain.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

// Separate short drives in the seeded Valley. Only the review actor runs this sequence.
void AMudMaterialReview::ReviewEnvironment()
{
    static const TCHAR* Names[]={TEXT("yard"),TEXT("depot"),TEXT("forest"),TEXT("cab"),
        TEXT("branches"),TEXT("rock"),TEXT("grass"),TEXT("cut"),TEXT("fallen"),
        TEXT("creek"),TEXT("approach"),TEXT("shore"),TEXT("dug"),TEXT("filled"),TEXT("river"),TEXT("source"),
        TEXT("cover"),TEXT("grove"),TEXT("caustics-off"),TEXT("caustics"),TEXT("caustics-motion")};
    constexpr int32 Frames=12;
    constexpr double Dt=1./60;
    const int32 Stage=(Frame-1)/Frames,Local=(Frame-1)%Frames;
    if(Stage>=UE_ARRAY_COUNT(Names))
    {
        UE_LOG(LogTemp,Display,TEXT("Environment review complete: %d"),bEnvironmentPassed);
        FPlatformMisc::RequestExit(false);return;
    }
    auto Check=[&](bool Ok,const TCHAR* What)
    {
        if(!Ok){bEnvironmentPassed=false;UE_LOG(LogTemp,Error,TEXT("Environment check failed: %s"),What);}
    };
    auto Drive=[&](AMudMachine* M,FVector2D Start,double Yaw,int32 Steps)
    {
        M->Halt();M->StopWork();M->Position=Start;M->Heading=Yaw;M->UpdatePose(*Terrain);
        for(int32 I=0;I<Steps;++I)
        {
            M->Drive(Dt,.56,0,false,*Terrain,Fleet);
            M->Work(Dt,0,0,*Terrain,Fleet);
            Terrain->AdvanceSoil(Dt);
        }
        Center=M->Position;
        const double Distance=FVector2D::Distance(Start,Center);
        UE_LOG(LogTemp,Display,TEXT("Environment review %s drove %.2fm to %.2f %.2f"),Names[Stage],Distance,Center.X,Center.Y);
        Check(Distance>.3,Names[Stage]);
        const FVector Focus(0,0,2.1);
        View(Focus-FRotator(-27,Yaw-55,0).Vector()*12,Focus);
    };
    auto* Truck=Fleet[3];
    if(Local==0)
    {
        Camera->SetFieldOfView(68.f);
        if(Stage==0)
        {
            Center={127,1631};View({11,-7,4.2},{0,0,1.35});
            ReviewTree=Terrain->Trees.IndexOfByPredicate([](const auto& T){return T.XY.Equals({211,1673},.1);});
            Check(ReviewTree>=0,TEXT("forest sample"));
        }
        if(Stage==1)
        {
            Drive(Truck,{143,1544},90,175);
            View({9,-10,5.5},{-5,3,1.9});
        }
        if(Stage==2)Drive(Truck,{193,1670},0,175);
        if(Stage==3)Camera->SetFieldOfView(80.f);
        if(Stage==4)
        {
            Center={201,1677};View({5,1.6,1.75},{0,0,3.8});
            if(Terrain->Trees.IsValidIndex(ReviewTree))
            {
                auto& T=Terrain->Trees[ReviewTree];
                for(int32 I=0;I<100&&!T.bFallen;++I)Terrain->PushTrees(T.XY,.1,{1,0},35000,1,Dt);
            }
        }
        if(Stage==5)
        {
            Center={237,1623};View({-5,-4,1.75},{0,0,.4});
            Check(Terrain->HitsTree(Center,.25,false),TEXT("boulder contact"));
        }
        if(Stage==6||Stage==16)
        {
            const FVector2D Target=Stage==6?FVector2D(151,1666):FVector2D(167,1666);
            ReviewPlant=INDEX_NONE;
            double Best=1.e10;
            for(int32 I=0;I<Terrain->Plants.Num();++I)
            {
                const auto& Plant=Terrain->Plants[I];
                const FVector2D P=FVector2D(Plant.Transform.GetLocation())*.01;
                const double D=FVector2D::DistSquared(P,Target);
                if(!Plant.bHidden && D<Best){ReviewPlant=I;Best=D;Center=P;}
            }
            Check(ReviewPlant>=0,TEXT("grass sample"));
            View({-3.4,-1.7,1.1},{0,0,.05});
            if(Stage==16&&ReviewPlant>=0)
            {
                View({-4,-3,2.1},{0,0,.24});
                Earthwork::Load Cover;Cover.Add(Earthwork::Material::Gravel,4.);
                Terrain->Deposit(Center,2.3,Cover);
            }
        }
        if(Stage==17)Center={201,1677};
        if(Stage==18)
        {
            // Same receiver and frozen wave normals for all three shots. Leave a
            // muddy strip and a dry lip beside the clear test bed, in partial shade.
            const auto Ford=Terrain->Fords.Last();
            Center=FVector2D(FMath::RoundToInt(Ford.X),FMath::RoundToInt(Ford.Y));
            for(int32 Y=-5;Y<=6;++Y)
                for(int32 X=-6;X<=6;++X)
                {
                    const FVector2D P=Center+FVector2D(X,Y);
                    const double Depth=X<=-3?-.15:.28+.052*FMath::Sin(2.*X+Y);
                    const double Amount=Terrain->WaterLevel(P)-Depth-Terrain->Heights[Terrain->Index(int32(P.X),int32(P.Y))];
                    if(Amount<=0)continue;
                    Earthwork::Load Mass;
                    Mass.Add(X>=2?Earthwork::Material::Clay:Earthwork::Material::Gravel,Amount);
                    Terrain->Deposit(P,.2,Mass);
                }
            Truck->Halt();Truck->Position=Center+FVector2D(0,3.8);
            Truck->Heading=0;Truck->UpdatePose(*Terrain);
            auto* Still=UMaterialInstanceDynamic::Create(Terrain->WaterMeshes[0]->GetMaterial(0),this);
            Still->SetScalarParameterValue(TEXT("WaveRate"),0);
            for(const auto& Mesh:Terrain->WaterMeshes)Mesh->SetMaterial(0,Still);
            View({-1.,-2.6,4.1},{0,0,.15});
        }
        // Keep the same world-space camera for both grass shots.
        if(Stage==7)Terrain->Excavate(Center,2.5,15,Terrain->Height(Center)-.55);
        if(Stage==8&&Terrain->Trees.IsValidIndex(ReviewTree))
        {
            auto& T=Terrain->Trees[ReviewTree];
            Check(T.bFallen&&T.Body&&FMath::Abs(T.Body->GetUpVector().Z)<.5,TEXT("fallen tree"));
            Center=T.Body?FVector2D(T.Body->GetComponentLocation())*.01:T.XY;
            View({-3,8,4.5},{0,0,.8});
        }
        if(Stage==9)
        {
            Center={652,1319.16574};View({-8,-2,3.7},{5,0,.35});
            int32 Edges=0,Open=0;
            double MaxDepth=0;
            for(const auto& Row:Terrain->Creek)
                MaxDepth=FMath::Max(MaxDepth,Row.Z-Terrain->Height(Row.XY));
            for(int32 I=0;I<Terrain->WaterMeshes.Num();++I)
            {
                const auto* Section=Terrain->WaterMeshes[I]->GetProcMeshSection(0);
                if(!Section)continue;
                const int32 Count=Terrain->WaterPatches[I].bCreek?21:53;
                for(int32 J=0;J<Section->ProcVertexBuffer.Num();++J)
                    if(J%Count==0||J%Count==Count-1)
                    {
                        const auto& V=Section->ProcVertexBuffer[J];
                        ++Edges;
                        if(V.Position.Z*.01>Terrain->Height(FVector2D(V.Position)*.01)+.001)++Open;
                    }
            }
            UE_LOG(LogTemp,Display,TEXT("Environment review edge samples %d, open %d, creek maximum %.3fm"),Edges,Open,MaxDepth);
            Check(Edges>0&&!Open&&MaxDepth<.91,TEXT("water edge or hanging tributary"));
        }
        if(Stage==10)Drive(Truck,{948,1558},0,94);
        if(Stage==15)
        {
            Center=Terrain->Creek[2].XY;
            View({-13,-8,6},{3,0,.3});
        }
        if(Stage>=11&&Stage<=14)
        {
            // Clear the work area between the driving and shore sequences.
            if(Stage==11){Truck->Halt();Truck->Position={143,1544};Truck->UpdatePose(*Terrain);}
            Center=Terrain->Fords.Last();
            const double Level=Terrain->WaterLevel(Center);
            const FVector2D Bank=Center-FVector2D(14,0),Fill=Center-FVector2D(11,0);
            if(Stage==11)Check(Terrain->WaterDepth(Bank)<.01,TEXT("dry bank"));
            if(Stage==12)Terrain->Excavate(Bank,3.,70,Level-1.6);
            if(Stage==13)
            {
                Check(Terrain->WaterDepth(Fill)>.1,TEXT("submerged bed"));
                Earthwork::Load Load;Load.Add(Earthwork::Material::Gravel,40.);
                Terrain->Deposit(Fill,3.7,Load);
            }
            const double Z=Level-Terrain->Height(Center);
            View({-6,7,Z+5.0},{-12,0,Z});
            if(Stage==14)View({-14,-6,Terrain->Height(Bank-FVector2D(0,6))-Terrain->Height(Center)+1.55},{0,8,1.7});
        }
        for(int32 I=0;I<48;++I)Terrain->UpdateTiles(Center);
        Camera->NotifyCameraCut();
        if(Stage>=18)
        {
            const bool Attached=Terrain->BedSun && Terrain->CausticSun &&
                Terrain->CausticSun->LightFunctionMaterial==Terrain->BedSun && Terrain->ChannelAtlas;
            Check(Attached,TEXT("caustic light function attached to sun"));
            if(Attached)
            {
                Terrain->BedSun->SetScalarParameterValue(TEXT("Strength"),Stage==18?0.f:.24f);
                const int32 At=(int32(Center.Y)-Terrain->AtlasOrigin.Y)*Terrain->AtlasSize+
                    int32(Center.X)-Terrain->AtlasOrigin.X;
                const auto& Grid=Terrain->AtlasSamples;
                const double Depth=Terrain->WaterDepth(Center);
                Check(Grid.IsValidIndex(At+3) && Grid[At].Y<.2 && Grid[At+3].Y>.85 &&
                    Depth>.1 && Depth<.6 && FMath::Abs(Grid[At].X-Terrain->WaterLevel(Center))<.001 &&
                    Terrain->WaterDepth(Center-FVector2D(4,0))<.001,TEXT("clear, turbid and dry receivers"));
                UE_LOG(LogTemp,Display,TEXT("Environment review %s bed depth %.3fm"),Names[Stage],Depth);
            }
        }
        if((Stage==7||Stage==16)&&Terrain->Plants.IsValidIndex(ReviewPlant))
        {
            FTransform Pose;
            const bool Hidden=Terrain->Plants[ReviewPlant].bHidden&&
                Terrain->Meadow->GetInstanceTransform(ReviewPlant,Pose)&&Pose.GetScale3D().X<.01;
            UE_LOG(LogTemp,Display,TEXT("Environment review %s grass hidden %d at %.2f %.2f"),Names[Stage],Hidden,Center.X,Center.Y);
            Check(Hidden,TEXT("grass on cut or new fill"));
        }
        if(Stage>=11&&Stage<=13)
        {
            const FVector2D Probe=Center-FVector2D(Stage==13?11:14,0);
            double Dist=1.e10,Depth=0,Error=1.e10;
            for(const auto& Mesh : Terrain->WaterMeshes)
                if(const auto* Section=Mesh->GetProcMeshSection(0))
                    for(const auto& V:Section->ProcVertexBuffer)
                    {
                        const FVector2D P=FVector2D(V.Position)*.01;
                        const double D=FVector2D::Distance(P,Probe);
                        if(D>=Dist)continue;
                        Dist=D;Depth=V.UV1.X;
                        Error=FMath::Abs(Depth-(V.Position.Z*.01-Terrain->Height(P)));
                    }
            UE_LOG(LogTemp,Display,TEXT("Environment review %s depth %.3f, signed mesh depth %.3f, error %.6f"),
                Names[Stage],Terrain->WaterDepth(Probe),Depth,Error);
            Check(Dist<1. && Error<.001,TEXT("bed depth in water mesh"));
            if(Stage==12)Check(Terrain->WaterDepth(Probe)>.2&&Depth>.1,TEXT("flooded cut"));
            if(Stage==13)Check(Terrain->WaterDepth(Probe)<.01&&Depth<0,TEXT("exposed gravel"));
        }
    }
    if(Stage==3)
    {
        Truck->Drive(Dt,.35,0,false,*Terrain,Fleet);
        Center=Truck->Position;
        Truck->UpdateCabInstruments();
        const FTransform Seat=Truck->CabView();
        Camera->SetWorldLocationAndRotation(Seat.GetLocation(),Seat.GetRotation()*FRotator(-6,0,0).Quaternion());
        if(Local==5)FScreenshotRequest::RequestScreenshot(Folder/TEXT("cab-a.png"),false,false);
    }
    if(Stage==17)
    {
        const double Distance=39.+Local*1.65;
        View({-Distance,-6.,12.},{0,0,3.8});
        if(Local==5)FScreenshotRequest::RequestScreenshot(Folder/TEXT("grove-a.png"),false,false);
    }
    Terrain->UpdateTiles(Center);
    Terrain->UpdateEnvironment(Center,Dt);
    if(Local==9)FScreenshotRequest::RequestScreenshot(Folder/(FString(Names[Stage])+TEXT(".png")),false,false);
}
