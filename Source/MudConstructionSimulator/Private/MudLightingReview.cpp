#include "MudGameMode.h"
#include "MudMachine.h"
#include "MudTerrain.h"
#include "LoaderRig.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"

namespace
{
// The reduced-light comparison is confined to the end of the isolated
// review. Scale both movable sources without changing exposure or time.
void SetReviewSun(UWorld* World, bool Dim)
{
    for (TActorIterator<ADirectionalLight> It(World); It; ++It)
        if (auto* Sun=It->FindComponentByClass<UDirectionalLightComponent>())
            Sun->SetIntensity(Dim?.38f:4.25f);
    for (TActorIterator<ASkyLight> It(World); It; ++It)
        if (auto* Sky=It->FindComponentByClass<USkyLightComponent>())
            Sky->SetIntensity(Dim?.28f:2.48f);
}
}

// Opt-in route through the normal player tick, camera, lights and scalability.
// No save is opened. Repositioning between passes keeps all five tests in the
// same yard and avoids relying on the order of the player's parked fleet.
void AMudOperator::ReviewLighting()
{
    constexpr int32 Frames=LightingPassFrames;
    const int32 Stage=LightingFrame/Frames, T=LightingFrame++%Frames;
    const int32 Order[]={0,4,1,2,3};
    const FString Report=LightingFolder/TEXT("lighting.csv");
    if(Stage>=2*UE_ARRAY_COUNT(Order))
    {
        UE_LOG(LogTemp,Display,TEXT("Mud lighting review complete"));
        FPlatformMisc::RequestExit(false);
        return;
    }
    if(Stage>=UE_ARRAY_COUNT(Order))
    {
        // Pairs are stationary. Keep the fixtures well clear of the yard
        // piles. Use the same switch as the driver's input during the run.
        if(T==0)
        {
            SetReviewSun(GetWorld(),false);
            Active=Order[Stage-UE_ARRAY_COUNT(Order)];
            bCab=false; Distance=12;
            for(int32 I=0;I<Fleet.Num();++I)
            {
                auto* V=Fleet[I];
                V->StopWork(); V->Halt(); V->SetWorkLights(false);
                V->Position=I==Active?FVector2D(138.,1609.):FVector2D(108.,1620.+I*8.);
                V->Heading=0; V->UpdatePose(*Terrain);
            }
            ResetMachineView();
            for(int32 I=0;I<40;++I) Terrain->UpdateTiles(GetMachine()->Position);
        }
        if(T==20) SetReviewSun(GetWorld(),true);
        if(T==42 || T==66) SwitchCamera();
        if(T==10 || T==20 || T==31 || T==42 || T==54) ToggleWorkLights();
        bBrake=T<68 || T>=90;
        SetThrottle(bBrake?0.f:.35f);
        SetSteering(0);
        HydraulicKeyA=T>=70 && T<86 && (Active==0 || Active==4)?1:0;
        HydraulicKeyB=0;
        return;
    }
    const FVector2D Yard(163.,1640.+(Stage-2)*9.);
    if(T==0)
    {
        if(Stage==0)
        {
            if(auto* PC=Cast<APlayerController>(GetController()))
                if(auto* Hud=PC->GetHUD()) Hud->bShowHUD=false;
            FString Values=TEXT("name,frame,cab,x,y,load_m3,boom,blade_yaw,exposure\n");
            FFileHelper::SaveStringToFile(Values,*Report,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
            Values.Reset();
            for(const TCHAR* CVar:{TEXT("r.ScreenPercentage"),TEXT("r.DynamicGlobalIlluminationMethod"),
                TEXT("r.ReflectionMethod"),TEXT("r.SSGI.Quality"),TEXT("r.SSR.Quality"),TEXT("r.Shadow.Virtual.Enable"),
                TEXT("r.ShadowQuality"),TEXT("r.RayTracing"),TEXT("r.AntiAliasingMethod"),TEXT("sg.EffectsQuality"),
                TEXT("r.VolumetricFog"),TEXT("r.VolumetricFog.GridPixelSize"),TEXT("r.VolumetricFog.GridSizeZ"),
                TEXT("r.Water.SingleLayer.Reflection"),TEXT("r.Water.SingleLayer.SSRTAA"),TEXT("r.BloomQuality"),
                TEXT("r.Shadow.Virtual.SMRT.RayCountDirectional"),TEXT("r.Shadow.Virtual.SMRT.SamplesPerRayDirectional")})
                if(const auto* V=IConsoleManager::Get().FindConsoleVariable(CVar))
                    Values+=FString::Printf(TEXT("%s=%s\n"),CVar,*V->GetString());
            FFileHelper::SaveStringToFile(Values,*(LightingFolder/TEXT("renderer.txt")));
            UE_LOG(LogTemp,Display,TEXT("Mud lighting settings %s"),*Values);
        }
        Active=Order[Stage]; bCab=false; Distance=12;
        for(int32 I=0;I<Fleet.Num();++I)
        {
            auto* V=Fleet[I];
            V->StopWork(); V->Cargo={}; V->Heading=0; V->Blade=0; V->BladeYaw=0; V->BucketTilt=0;
            V->Position=I==Active?Yard:Yard+FVector2D(-32.,23.+I*8.);
            V->UpdatePose(*Terrain);
        }
        ResetMachineView();
        auto* V=GetMachine();
        if(Stage==0) { V->BladeYaw=17;V->BucketTilt=5;V->ToggleTool(); }
        if(Stage==1) { V->Boom=LoaderRig::MinBoom;V->Curl=0; }
        V->UpdatePose(*Terrain);
        Earthwork::Load Pile; Pile.Add(Earthwork::Material::Gravel,4.2);
        if(Stage<2) Terrain->Deposit(FVector2D(V->ToolPoint())+FVector2D(1.7,0),1.35,Pile);
        if(Stage>=3)
        {
            Terrain->Pour(V->BedLoadPoint()+FVector(0,0,2.),FVector::ZeroVector,1.,Pile,.24);
            Terrain->SettlePours();
        }
        for(int32 I=0;I<36;++I) Terrain->UpdateTiles(Yard);
    }
    auto* Vehicle=GetMachine();
    if(T==20 || T==42) SwitchCamera();
    const bool Driving=T>=10 && T<(Stage==1?29:Stage==2?17:47);
    SetThrottle(Driving?.56f:0.f); SetSteering(Driving && Stage!=1?.12f:0.f);
    bBrake=!Driving;
    HydraulicKeyA=HydraulicKeyB=0;
    if(Stage==0 && T>=47 && T<63) HydraulicKeyA=1;
    if(Stage==1)
    {
        if(T>=27 && T<39) HydraulicKeyB=-1;
        if(T>=35 && T<64) HydraulicKeyA=1;
    }
    if(Stage==2 && T>=21 && T<=40 && FMath::Abs(Vehicle->Speed)<.35 && !bReviewDigStarted)
    {
        Vehicle->ToggleTool();
        bReviewDigStarted=true;
    }
    if(Stage>=3 && T==47) Vehicle->ToggleUnload();
}

void AMudOperator::CaptureLighting()
{
    const int32 Stage=(LightingFrame-1)/LightingPassFrames, T=(LightingFrame-1)%LightingPassFrames;
    const TCHAR* Names[]={TEXT("D6"),TEXT("L120H"),TEXT("EC300E"),TEXT("A30G"),TEXT("FMX")};
    if(Stage>=2*UE_ARRAY_COUNT(Names)) return;
    if(Stage>=UE_ARRAY_COUNT(Names))
    {
        const auto* V=GetMachine();
        if(T<42)
        {
            const FVector Aim=FVector(V->Position,Terrain->Height(V->Position)+1.2)*100.;
            const FVector Eye=Aim+FVector(1130,-780,440);
            Camera->SetWorldLocationAndRotation(Eye,(Aim-Eye).Rotation());
            Camera->SetFieldOfView(58.f);
        }
        if(T==8 || T==18 || T==29 || T==40 || T==52 || T==64 || T==85)
        {
            const bool On=T==18 || T==40 || T==64 || T==85;
            if(V->WorkLightsOn()!=On)
            {
                UE_LOG(LogTemp,Error,TEXT("Work light toggle failed"));
                FPlatformMisc::RequestExitWithStatus(false,1);
                return;
            }
            const TCHAR* View=T<20?TEXT("day"):T<42?TEXT("dim"):T<66?TEXT("cab"):TEXT("drive");
            FScreenshotRequest::RequestScreenshot(LightingFolder/FString::Printf(TEXT("Lamp-%s-%s-%s.png"),
                Names[Stage-UE_ARRAY_COUNT(Names)],View,On?TEXT("on"):TEXT("off")),false,false);
        }
        return;
    }
    const double Turn=FMath::SmoothStep(65.,75.,double(T))*(1.-FMath::SmoothStep(78.,88.,double(T)));
    if(Turn>0.) Camera->AddWorldRotation(FRotator(0.,135.*Turn,0.));
    if(T==11 || T==19 || T==21 || T==29 || T==40 || T==43 || T==53 || T==59 || T==64 ||
       T==72 || T==78 || T==85 || T==90 || T==102)
    {
        const auto* Vehicle=GetMachine();
        const FString Report=LightingFolder/TEXT("lighting.csv");
        FScreenshotRequest::RequestScreenshot(LightingFolder/FString::Printf(TEXT("%s-%03d.png"),Names[Stage],T),false,false);
        const FString Row=FString::Printf(TEXT("%s,%d,%d,%.3f,%.3f,%.4f,%.2f,%.2f,%.2f\n"),Names[Stage],T,
            bCab?1:0,Vehicle->Position.X,Vehicle->Position.Y,Vehicle->Cargo.Volume(),Vehicle->Boom,Vehicle->BladeYaw,
            Camera->PostProcessSettings.AutoExposureBias);
        FFileHelper::SaveStringToFile(Row,*Report,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
            &IFileManager::Get(),FILEWRITE_Append);
    }
}
