#include "MudGameMode.h"
#include "MudMachine.h"
#include "MudTerrain.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "DynamicRHI.h"
#include "RHIStats.h"
#include "RenderTimer.h"
#include "UnrealClient.h"
#include "SceneViewExtension.h"
#include "FXRenderingUtils.h"

// Measure the pre-upscale rectangle from the real render view. The window
// and r.ScreenPercentage alone cannot account for viewport quantisation.
class FValleyViewProbe final : public FSceneViewExtensionBase
{
public:
    explicit FValleyViewProbe(const FAutoRegister& Register) : FSceneViewExtensionBase(Register) {}
    TAtomic<uint64> Size{0};
    virtual void PrePostProcessPass_RenderThread(FRDGBuilder&,const FSceneView& View,const FPostProcessingInputs&) override
    {
        if(!View.bIsViewInfo || View.bIsSceneCapture || View.bIsReflectionCapture) return;
        const FIntPoint Extent=UE::FXRenderingUtils::GetRawViewRectUnsafe(View).Size();
        Size.Store((uint64(Extent.X)<<32)|uint32(Extent.Y));
    }
};

namespace
{
constexpr int Scenes=4;
const TCHAR* SceneNames[]={TEXT("drive"),TEXT("forest"),TEXT("water"),TEXT("earthwork")};
float Setting(const TCHAR* Name)
{
    const auto* V=IConsoleManager::Get().FindConsoleVariable(Name);
    return V?V->GetFloat():-1.f;
}
}

void AMudOperator::BeginSurvey()
{
    SurveyView=FSceneViewExtensions::NewExtension<FValleyViewProbe>();
    bProtectSave=true;
    bShowHelp=false;
    SurveyDir=FPaths::ProjectSavedDir()/TEXT("Survey");
    IFileManager::Get().MakeDirectory(*SurveyDir,true);
    SurveySeconds=14.;
    FParse::Value(FCommandLine::Get(),TEXT("MudSeconds="),SurveySeconds);
    SurveySeconds=FMath::Clamp(SurveySeconds,6.,90.);
    FParse::Value(FCommandLine::Get(),TEXT("MudPasses="),SurveyPasses);
    SurveyPasses=FMath::Clamp(SurveyPasses,1,16);
    bSurveyAtlas=FParse::Param(FCommandLine::Get(),TEXT("MudAtlas"));
    if(bSurveyAtlas)
    {
        if(auto* PC=Cast<APlayerController>(GetController()))
            if(auto* Hud=PC->GetHUD()) Hud->bShowHUD=false;
        FFileHelper::LoadFileToStringArray(SurveyViews,*(SurveyDir/TEXT("views.csv")));
        if(FParse::Param(FCommandLine::Get(),TEXT("MudReadCopy"))) bSurveyRestored=RestoreProgress();
    }
    else
    {
        // Keep the parked boom clear of all five parallel grading lanes.
        Fleet[1]->Position=FVector2D(132.,1655.);
        Fleet[1]->UpdatePose(*Terrain);
    }
    SurveyCsv=TEXT("pass,scene,seconds,ms,game_ms,render_ms,rhi_ms,gpu_ms,tiles_ms,soil_ms,cells,draws,triangles,ram_mb,x,y,cargo_m3\n");
    SurveyCsv.Reserve(512000);
}

void AMudOperator::SurveyInput()
{
    const double Now=FPlatformTime::Seconds();
    if(SurveyStage<0 || (bSurveyAtlas ? SurveyFrame>=8 : Now-SurveyStart>=SurveySeconds))
    {
        ++SurveyStage;
        SurveyFrame=0;
        if(SurveyStage>=(bSurveyAtlas?SurveyViews.Num():Scenes*SurveyPasses))
        {
            FString CopyDir;
            // Only persist a survey in its own empty directory. Never replace
            // an existing world, including the copy passed to the atlas.
            if(!bSurveyAtlas && FParse::Param(FCommandLine::Get(),TEXT("MudSurveySave")) &&
                FParse::Value(FCommandLine::Get(),TEXT("MudProfileDir="),CopyDir) &&
                FPaths::IsSamePath(CopyDir,SurveyDir/TEXT("Work")) &&
                !IFileManager::Get().FileExists(*(CopyDir/TEXT("Valley.json"))))
                WriteProgress();
            FFileHelper::SaveStringToFile(SurveyCsv,*(SurveyDir/TEXT("frames.csv")));
            FPlatformMisc::RequestExit(false);
            return;
        }
        const int32 Slot=SurveyStage%Scenes;
        FVector2D At;
        if(bSurveyAtlas)
        {
            TArray<FString> Fields;
            SurveyViews[SurveyStage].ParseIntoArray(Fields,TEXT(","));
            if(Fields.Num()!=4){ FPlatformMisc::RequestExit(false);return; }
            At=FVector2D(FCString::Atod(*Fields[1]),FCString::Atod(*Fields[2]));
        }
        else
        {
            const bool Approach=FParse::Param(FCommandLine::Get(),TEXT("MudApproach"));
            At=Slot==0?FVector2D(142,1643):
                Slot==1?(Approach?FVector2D(193,1670):FVector2D(1503,1407)):
                Slot==2?Terrain->Fords.Last()+(Approach?FVector2D(-23.,-2.):FVector2D(-10.,2.)):
                FVector2D(154.,1638.+(SurveyStage/Scenes%5)*3.);
            Active=Slot==3?0:(Approach && Slot!=0?3:2);
            auto* V=GetMachine();
            V->Halt();V->StopWork();V->Heading=0;V->Position=At;V->UpdatePose(*Terrain);
            bCab=false;ResetMachineView();
            if(Slot==3)
            {
                V->Blade=0;V->BladeYaw=14;
                V->ToggleTool();
                Earthwork::Load Pile;
                Pile.Add(Earthwork::Material::Gravel,9.);
                Terrain->Deposit(FVector2D(V->ToolPoint())+FVector2D(3.,0),2.1,Pile);
            }
        }
        // Preload displaced terrain LODs outside the timed interval.
        for(int I=0;I<70;++I) Terrain->UpdateTiles(At);
        SurveyStart=SurveyLast=FPlatformTime::Seconds();
        Camera->NotifyCameraCut();
    }
    ++SurveyFrame;
    if(bSurveyAtlas) { SetThrottle(0);bBrake=true;return; }
    const double T=FPlatformTime::Seconds()-SurveyStart;
    const int32 Slot=SurveyStage%Scenes;
    LookYaw=-51+22*FMath::Sin(T*.51);
    LookPitch=Slot==2?-18:-23;
    const bool Back=FMath::Fmod(T,10.)>=5.;
    SetThrottle((Back?-.46f:.46f)*(Slot==1?.5f:1.f));
    SetSteering(Slot==0?.12f:0.f);
    bBrake=false;
    HydraulicKeyA=Slot==3?(Back?1:-1):0;
}

void AMudOperator::SurveySample(double TileMs)
{
    if(SurveyStage<0 || SurveyStage>=(bSurveyAtlas?SurveyViews.Num():Scenes*SurveyPasses)) return;
    if(SurveyStage==0 && SurveyFrame==7)
    {
        auto Size=GEngine->GameViewport->Viewport->GetSizeXY();
        FString Info=FString::Printf(TEXT("output=%dx%d\nrestored=%d\n"),Size.X,Size.Y,bSurveyRestored?1:0);
        const uint64 Raw=SurveyView->Size.Load();
        Info+=FString::Printf(TEXT("internal=%ux%u\n"),uint32(Raw>>32),uint32(Raw));
        for(const TCHAR* K:{TEXT("r.ScreenPercentage"),TEXT("r.SecondaryScreenPercentage.GameViewport"),TEXT("r.AntiAliasingMethod"),
            TEXT("r.Tonemapper.Sharpen"),TEXT("r.Shadow.Virtual.Enable"),TEXT("r.ShadowQuality"),TEXT("r.SSGI.Quality"),
            TEXT("r.SSR.Quality"),TEXT("r.ViewDistanceScale"),TEXT("sg.FoliageQuality"),TEXT("sg.TextureQuality"),TEXT("sg.ShadowQuality"),
            TEXT("r.VolumetricFog"),TEXT("r.VolumetricFog.GridPixelSize"),TEXT("r.VolumetricFog.GridSizeZ"),
            TEXT("r.Water.SingleLayer.Reflection"),TEXT("r.Water.SingleLayer.SSRTAA"),TEXT("r.BloomQuality"),
            TEXT("r.Shadow.Virtual.SMRT.RayCountDirectional"),TEXT("r.Shadow.Virtual.SMRT.SamplesPerRayDirectional")})
            Info+=FString::Printf(TEXT("%s=%.3f\n"),K,Setting(K));
        FFileHelper::SaveStringToFile(Info,*(SurveyDir/TEXT("profile.txt")));
    }
    if(bSurveyAtlas)
    {
        TArray<FString> Fields;
        SurveyViews[SurveyStage].ParseIntoArray(Fields,TEXT(","));
        if(Fields.Num()!=4)return;
        const FVector2D P(FCString::Atod(*Fields[1]),FCString::Atod(*Fields[2]));
        const double D=FCString::Atod(*Fields[3]);
        const FVector Target(P,Terrain->Height(P)+1.2);
        const FVector Eye=Target+(D>150 ? FVector(.12,-.36,1.) : FVector(.78,-.58,.44))*D;
        Camera->SetWorldLocationAndRotation(Eye*100.,(Target-Eye).Rotation());
        if(SurveyFrame==8)
            FScreenshotRequest::RequestScreenshot(SurveyDir/FString::Printf(TEXT("view-%03d.png"),SurveyStage),false,false);
        return;
    }
    const double Now=FPlatformTime::Seconds(),Time=Now-SurveyStart;
    const auto* V=GetMachine();
    if(Now>=SurveyNextMemory)
    {
        SurveyRam=FPlatformMemory::GetStats().UsedPhysical/1048576.;
        SurveyNextMemory=Now+1.;
    }
    if(Time>3.)
    {
        SurveyCsv+=FString::Printf(TEXT("%d,%s,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d,%d,%.1f,%.2f,%.2f,%.4f\n"),
            SurveyStage/Scenes+1,SceneNames[SurveyStage%Scenes],Time,(Now-SurveyLast)*1000.,
            FPlatformTime::ToMilliseconds(GGameThreadTime),FPlatformTime::ToMilliseconds(GRenderThreadTime),
            FPlatformTime::ToMilliseconds(GRHIThreadTime),FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()),
            TileMs,Terrain->SoilStepMilliseconds,int32(Terrain->ActiveSoilCells()),GNumDrawCallsRHI[0],GNumPrimitivesDrawnRHI[0],
            SurveyRam,V->Position.X,V->Position.Y,V->Cargo.Volume());
    }
    SurveyLast=Now;
}
