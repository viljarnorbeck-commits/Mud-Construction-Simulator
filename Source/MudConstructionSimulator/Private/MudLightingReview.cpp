#include "MudGameMode.h"
#include "MudMachine.h"
#include "MudTerrain.h"
#include "LoaderRig.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"

// Opt-in route through the normal player tick, camera, lights and scalability.
// No save is opened. Repositioning between passes keeps all five tests in the
// same yard and avoids relying on the order of the player's parked fleet.
void AMudOperator::ReviewLighting()
{
    constexpr int32 Frames=LightingPassFrames;
    const int32 Stage=LightingFrame/Frames, T=LightingFrame++%Frames;
    const int32 Order[]={0,4,1,2,3};
    const FString Report=LightingFolder/TEXT("lighting.csv");
    if(Stage>=UE_ARRAY_COUNT(Order))
    {
        UE_LOG(LogTemp,Display,TEXT("Mud lighting review complete"));
        FPlatformMisc::RequestExit(false);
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
                TEXT("r.ShadowQuality"),TEXT("r.RayTracing"),TEXT("r.AntiAliasingMethod"),TEXT("sg.EffectsQuality")})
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
    if(Stage>=UE_ARRAY_COUNT(Names)) return;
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
