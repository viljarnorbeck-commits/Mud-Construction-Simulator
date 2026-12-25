#include "MudMaterialReview.h"
#include "MudMachine.h"
#include "MudTerrain.h"
#include "LoaderRig.h"
#include "Camera/CameraComponent.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"

namespace
{
// Exercise the exact edits left by the machines, including the shallow
// strip at the ford. Disturb the graded patch before restoring the file
// so that a no-op restore cannot pass the comparison.
bool ReloadWorkSite(AMudTerrain& Ground,const FString& Folder,FVector2D Yard,FVector2D Tip,FVector2D Ford)
{
    const FString File=Folder/TEXT("WorkedTerrain.json");
    const double Mass=Ground.MaterialBalance();
    const auto Sample=[&]()
    {
        TArray<double> Values;
        for(const auto Point:{Yard,Tip,Ford})
            for(int32 X=-18;X<=18;++X)
                for(int32 Y=-9;Y<=9;++Y)
                {
                    const auto P=Point+FVector2D(.5*X,.5*Y);
                    Values.Add(Ground.Height(P));
                    Values.Add(Ground.WaterDepth(P));
                }
        return Values;
    };
    const auto Before=Sample();
    FString Json;
    if(!FJsonSerializer::Serialize(Ground.SaveTerrain(),TJsonWriterFactory<>::Create(&Json)) ||
       !FFileHelper::SaveStringToFile(Json,*File)) return false;
    Earthwork::Load Marker;
    Marker.Add(Earthwork::Material::Gravel,1.);
    Ground.Deposit(Tip,1.,Marker);
    if(Ground.MaterialBalance()<Mass+.1) return false;
    Json.Reset();
    TSharedPtr<FJsonObject> Data;
    if(!FFileHelper::LoadFileToString(Json,*File) ||
       !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Data) ||
       !Ground.RestoreTerrain(Data)) return false;
    const auto After=Sample();
    double Error=0;
    for(int32 I=0;I<Before.Num();++I) Error=FMath::Max(Error,FMath::Abs(Before[I]-After[I]));
    const double Delta=FMath::Abs(Mass-Ground.MaterialBalance());
    UE_LOG(LogTemp,Display,TEXT("Worked terrain reload: %d samples, max error %.8f m, mass delta %.9f t"),
        Before.Num(),Error,Delta);
    return Error<.0001 && Delta<.00001;
}
}

void AMudMaterialReview::ReviewWork()
{
    const TCHAR* Scenes[]={TEXT("Cut"),TEXT("Scoop"),TEXT("Load"),TEXT("Haul"),TEXT("Tip"),TEXT("Grade"),TEXT("Ford")};
    constexpr double Dt=1./60.;
    constexpr int32 Warmup=10, Count=60;
    const int32 Stage=(Frame-1)/(Warmup+Count), Local=(Frame-1)%(Warmup+Count)-Warmup;
    auto* D=Fleet[0]; auto* L=Fleet[4]; auto* H=Fleet[2];
    const FVector2D Yard(163,1640);
    if(Stage>=7)
    {
        const bool Pass=DozerPeak>.15 && LoaderPeak>.2 && ReceivedVolume>LoaderPeak*.98 && TravelLoaded>4 &&
            GradedVolume>.001 && SoilMassError<.001 && H->Cargo.Volume()<.001 && Terrain->Pours.IsEmpty() &&
            ReloadWorkSite(*Terrain,Folder,Yard,DumpSite,Terrain->Fords.Last());
        UE_LOG(LogTemp,Display,TEXT("Work review %s peak %.4f scooped %.4f received %.4f hauled %.3f m graded %.5f mass error %.9f"),
            Pass?TEXT("PASS"):TEXT("FAIL"),DozerPeak,LoaderPeak,ReceivedVolume,TravelLoaded,GradedVolume,SoilMassError);
        FPlatformMisc::RequestExitWithStatus(false,Pass?0:1);return;
    }
    auto* M=Stage==6?Fleet[3]:(Stage==0||Stage==5)?D:(Stage<=2?L:H);
    const auto Park=[&](AMudMachine* Vehicle,FVector2D XY,double Heading)
    {
        Vehicle->StopWork();Vehicle->Position=XY;Vehicle->Heading=Heading;Vehicle->UpdatePose(*Terrain);
    };
    if(Local==-Warmup)
    {
        if(Stage==0)
        {
            for(int32 I=0;I<Fleet.Num();++I)
            {
                Fleet[I]->Cargo={};
                Park(Fleet[I],Yard+FVector2D(-32,15+I*8),0);
            }
            Park(D,Yard-FVector2D(6.6,0),0);
            D->BladeYaw=16;D->BucketTilt=5;D->ToggleTool();
            Earthwork::Load Pile;Pile.Add(Earthwork::Material::Gravel,5);Pile.Add(Earthwork::Material::Soil,2);
            Terrain->Deposit(Yard,1.42,Pile);
            SoilMass=Terrain->MaterialBalance();
            for(int32 I=0;I<40;++I) Terrain->UpdateTiles(Yard);
        }
        if(Stage==1)
        {
            const FVector2D Edge(D->ToolPoint());
            Park(D,Yard+FVector2D(-32,0),0);
            Park(L,Edge-FVector2D(6.1,0),0);
            L->Boom=LoaderRig::MinBoom;L->Curl=0;L->UpdatePose(*Terrain);
        }
        if(Stage==2)
        {
            // Reverse clear of the stockpile before approaching the receiving lane.
            for(int32 I=0;I<390;++I)
            {
                L->Drive(Dt,-.45,0,false,*Terrain,Fleet);
                L->Work(Dt,1,-.15,*Terrain,Fleet);
                Terrain->AdvanceSoil(Dt);
            }
            L->Halt();
            Park(H,L->Position+FVector2D(7.4,0),90);
            H->Position+=L->Position+FVector2D(7.4,0)-FVector2D(H->BedLoadPoint());H->UpdatePose(*Terrain);
            for(int32 I=0;I<720 && L->Position.X<H->BedLoadPoint().X-3.9;++I)
            {
                L->Drive(Dt,.22,0,false,*Terrain,Fleet);L->Work(Dt,0,0,*Terrain,Fleet);
                Terrain->AdvanceSoil(Dt);
            }
            L->Halt();
        }
        if(Stage==3)
        {
            ReceivedVolume=H->Cargo.Volume();DriveStart=H->Position;
            Park(L,Yard+FVector2D(-32,-12),0);
        }
        if(Stage==4)
        {
            H->Halt();TravelLoaded=FVector2D::Distance(DriveStart,H->Position);
            DumpSite=FVector2D(H->ToolPoint());H->ToggleUnload();
        }
        if(Stage==6)
        {
            // The unmodified bank stops the FMX. Lay a shallow gravel test
            // strip inside this isolated ford so tyres actually meet water.
            const FVector2D Ford=Terrain->Fords.Last();
            const FVector2D Bank(FMath::RoundToDouble(Ford.X),FMath::RoundToDouble(Ford.Y));
            const double Z=Terrain->WaterLevel(Bank)-.16;
            for(int32 X=-14;X<=14;++X) for(int32 Y=-6;Y<=6;++Y)
            {
                const FVector2D At=Bank+FVector2D(X,Y);
                const double Depth=Z-Terrain->Height(At);
                if(Depth<=0) continue;
                Earthwork::Load Pad;
                Pad.Add(Earthwork::Material::Gravel,Depth);
                Terrain->Deposit(At,.49,Pad);
                SoilMass+=Pad.Mass();
            }
            Park(M,Bank-FVector2D(5.,0),0);
            DriveStart=M->Position;
            for(int32 I=0;I<48;++I) Terrain->UpdateTiles(Bank);
        }
        if(Stage==5)
        {
            Park(H,Yard+FVector2D(30,-16),90);
            Park(D,DumpSite-FVector2D(6.8,0),0);
            D->BladeYaw=-12;D->BucketTilt=-3;
            if(!D->bGrade) D->ChangeGroup();
            D->ToggleTool();
        }
    }

    const int32 Steps=Local<0?0:Stage==1?16:Stage==6?4:Stage==4?3:Stage==3?4:Stage==2?4:7;
    for(int32 I=0;I<Steps;++I)
    {
        Terrain->AdvancePours(Dt);Terrain->AdvanceSoil(Dt);
        double Power=0,Lift=0,Curl=0;
        if(Stage==0) { if(Local<49) Power=.77; else Lift=1.; }
        if(Stage==1)
        {
            if(Local<20 && L->Cargo.Volume()<1.2) Power=.42;
            else if(Local<26) Curl=-1;
            else if(Local<34) { Power=-.35;Lift=.7; }
            else { Lift=1;Curl=-.3; }
        }
        if(Stage==2) Curl=1;
        if(Stage==3) Power=.55;
        if(Stage==5) Power=.9;
        if(Stage==6) Power=Local<44?.52:0;
        if(I==0 && ((Stage==1 && (Local==20||Local==34)) || (Stage==0 && Local==49))) M->Halt();
        M->Drive(Dt,Power,0,Power==0,*Terrain,Fleet);
        M->Work(Dt,Lift,Curl,*Terrain,Fleet);
        DozerPeak=FMath::Max(DozerPeak,D->Cargo.Volume());
        LoaderPeak=FMath::Max(LoaderPeak,L->Cargo.Volume());
        if(Stage==5) GradedVolume+=D->LastWorkVolume;
        double Error=Terrain->MaterialBalance()-SoilMass;
        for(auto* Vehicle:Fleet) Error+=Vehicle->Cargo.Mass();
        SoilMassError=FMath::Max(SoilMassError,FMath::Abs(Error));
    }
    Center=M->Position;
    Terrain->UpdateTiles(Center);
    Terrain->UpdateSpills(FMath::Min(.1,Steps*Dt));
    Terrain->UpdateEnvironment(Center,1./12.);
    const int32 CabStart=(Stage==4 || Stage==6)?39:13;
    const bool Cab=Local>=CabStart && Local<CabStart+13;
    const bool Close=Stage==4 || Stage==6 || Local>=26;
    if(Cab) M->UpdateCabInstruments();
    Camera->SetFieldOfView(Cab?92:Close?58:80);
    if(Cab)
    {
        const FTransform Eye=M->CabView();
        Camera->SetWorldLocationAndRotation(Eye.GetLocation(),Eye.GetRotation()*FRotator(Stage==2?4:-15,0,0).Quaternion());
    }
    else
    {
        const FVector Focus=Stage==2?FVector(3.8,0,3.35):Stage==4?FVector(0,-5,1.1):
            Stage==3?FVector(0,-1.7,1.85):FVector(3,0,1.25);
        if(Stage==6) View({6,-6.8,2.4},{1.6,0,.7});
        else if(!Close) View(Focus-FRotator(-27,M->Heading-55,0).Vector()*12,Focus);
        else View(Focus+(Stage==4?FVector(5.3,-4.5,2.7):Stage==3?FVector(8,-7,4):FVector(3.7,-6.8,3.3)),Focus);
    }
    if(Local==-Warmup||Local==CabStart||Local==CabStart+13)Camera->NotifyCameraCut();
    if(Stage==6 && Local%10==0)
    {
        int32 WaterCount=0;
        for(const auto& P:Terrain->Motes) WaterCount+=P.Water?1:0;
        UE_LOG(LogTemp,Display,TEXT("Ford water contact depth %.3f spray %d distance %.3f"),Terrain->WaterDepth(Center),
            WaterCount,FVector2D::Distance(DriveStart,Center));
    }
    if(Local>=0)
    {
        FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("%s-%03d.png"),Scenes[Stage],Local),false,false);
        if(Local%10==0 || Local==59)
            UE_LOG(LogTemp,Display,TEXT("Work review %s %d XY %.2f %.2f blade %.3f loader %.3f hauler %.3f flying %d angle %.1f grade %.5f"),
                Scenes[Stage],Local,Center.X,Center.Y,D->Cargo.Volume(),L->Cargo.Volume(),H->Cargo.Volume(),
                Terrain->Pours.Num(),H->Bed.Angle,GradedVolume);
    }
}
