#include "MudGameMode.h"
#include "MudMachine.h"
#include "MudTerrain.h"
#include "Dom/JsonObject.h"
#include "UnrealClient.h"
#include "HAL/FileManager.h"

namespace
{
MachineMotion::Controls TestDrive(const TArray<FVector2D>& Route,int32& Index,const AMudMachine& Truck)
{
    const auto P=Truck.Position;
    while(Index+1<Route.Num() && FVector2D::DistSquared(P,Route[Index+1])<=FVector2D::DistSquared(P,Route[Index]))++Index;
    FVector2D Aim=Route[FMath::Min(Index+8,Route.Num()-1)];
    if(Aim.Y<=1255.)Aim.Y=1245.;
    const FVector2D Toward=Aim-P;
    const double TargetYaw=FMath::RadiansToDegrees(FMath::Atan2(Toward.Y,Toward.X));
    const double Error=FRotator::NormalizeAxis(TargetYaw-Truck.Heading);
    const double TargetSpeed=P.Y<1261.?1.6:4.2;
    const double Power=FMath::Clamp(.32+(TargetSpeed-Truck.Speed)*.65,.0,1.);
    return {Power,FMath::Clamp(Error*.054,-1.,1.)};
}
}

// Invoked only with a fresh, isolated -MudCampaignValidation test profile.
// Diagnostic preparation uses real columns. Both proof drives go through the
// operator's production Step, including tire forces, gates, soil, load and pours.
bool AMudOperator::VerifyCampaign()
{
    constexpr double Dt=MachineMotion::StepClock::Interval;
    // Keep reproducible handoff points for interactive QA. Only this test's
    // isolated directory is accepted by the caller before entering this method.
    const auto Checkpoint=[this](const TCHAR* Name)
    {
        const FString Folder=FPaths::ProjectSavedDir()/TEXT("CrossingTest");
        return WriteProgress() && IFileManager::Get().Copy(*(Folder/Name),
            *(Folder/TEXT("Valley.json")),false)==COPY_OK;
    };
    auto Report=[&](const TCHAR* Stage)
    {
        Campaign.Inspect(*Terrain,true);
        for(int32 I=0;I<=6;++I)
        {
            const auto& R=Campaign.Reports[I];
            UE_LOG(LogTemp,Display,TEXT("Campaign %s %d ready %d at %.1f/%.1f %s %s"),Stage,I,R.Ready,
                R.Problem.X,R.Problem.Y,*R.Reading,*R.Hint);
        }
    };
    Report(TEXT("raw"));
    bool OK=Campaign.Chapter==0;
    for(int32 I=0;I<6;++I)OK&=!Campaign.Reports[I].Ready;
    const auto Original=Terrain->SaveTerrain();
    auto* D=Fleet[0];
    D->ToggleTool();
    for(int32 I=0;I<960 && D->Position.Y>1606.;++I)Step(Dt,{I<45?0.:.84});
    Report(TEXT("blade"));
    UE_LOG(LogTemp,Display,TEXT("Campaign yard D6 reached %.2f ready %d chapter %d %s"),
        D->Position.Y,Campaign.Reports[0].Ready,Campaign.Chapter,*D->ContactReport());
    OK&=Campaign.Chapter==1 && Campaign.Reports[0].Ready;
    if(!Terrain->RestoreTerrain(Original))return false;
    D->StopWork();D->Cargo={};
    D->Position={141,1624};D->UpdatePose(*Terrain);
    Campaign=FMudCampaign{};
    Campaign.Route=ValleyRoute::Path();
    // An alternative climbing line is admissible. Future work can be done in advance.
    Terrain->PrepareCampaignTest(4,true);
    const auto Alternative=ValleyRoute::Inspect(*Terrain,4);
    UE_LOG(LogTemp,Display,TEXT("Campaign alternative %d %s"),Alternative.Ready,*Alternative.Hint);
    OK&=Alternative.Ready;
    if(!Terrain->RestoreTerrain(Original))return false;
    for(int32 I=0;I<=5;++I)Terrain->PrepareCampaignTest(I);
    Report(TEXT("built"));
    for(int32 I=0;I<=6;++I)OK&=Campaign.Reports[I].Ready;
    UpdateCampaign(Dt);
    if(Campaign.Chapter!=1 || !Checkpoint(TEXT("Trial.json")) || !RestoreProgress() || Campaign.Chapter!=1)return false;
    // A discontinuity must never satisfy a sequence of proof gates.
    Campaign.RecordDrive(*Terrain,1,{155,1604},{155,1555},12.,true,Dt);
    OK&=!Campaign.Passed[1];
    // Service the truck from an actual stockpile in the yard. Limit the
    // trial to a partial bed to avoid confusing truck and load geometry.
    Active=3;
    auto* Truck=GetMachine();
    const auto Hold=[&](int32 Steps)
    {
        MachineMotion::Controls C;C.Brake=true;
        for(int32 I=0;I<Steps;++I)Step(Dt,C);
    };
    const auto DriveRoute=[&](bool Delivery)
    {
        bDepotLoad=true;
        Hold(64); bDepotLoad=false;
        UE_LOG(LogTemp,Display,TEXT("Campaign pickup %.3f gravel %.3f qualified %.3f"),
            Truck->Cargo.Volume(),DeliveryTrip::Gravel(Truck->Cargo),Terrain->Delivery.LoadedM3());
        if(Truck->Cargo.Volume()<6.)return false;
        int32 Index=0,Idle=0;
        bool Saved=false;
        for(int32 TickId=0;TickId<21000;++TickId)
        {
            const auto& Route=Campaign.Route;
            const auto P=Truck->Position;
            if(P.Y<=1252.)break;
            Step(Dt,TestDrive(Route,Index,*Truck));
            if(!Saved && ((Delivery && Index>200)||(!Delivery && P.Y<1580.)))
            {
                const int32 Gate=Campaign.BestGate(1);
                const double OnBoard=Terrain->Delivery.LoadedM3();
                if(!WriteProgress()||!RestoreProgress()||Campaign.BestGate(1)!=Gate||
                   FMath::Abs(Terrain->Delivery.LoadedM3()-OnBoard)>1.e-6)return false;
                Saved=true;
            }
            Idle=FMath::Abs(Truck->Speed)<.1?Idle+1:0;
            if(TickId%1200==0 || Idle>120 || Truck->RolledSide)
            {
                UE_LOG(LogTemp,Display,TEXT("Campaign drive %d chapter %d route %d xy %.2f %.2f yaw %.1f speed %.2f %s"),
                    Delivery,Campaign.Chapter,Index,P.X,P.Y,Truck->Heading,Truck->Speed,*Truck->ContactReport());
                if(Idle>120||Truck->RolledSide)break;
            }
        }
        Hold(150);
        UE_LOG(LogTemp,Display,TEXT("Campaign arrival %.2f %.2f chapter %d qualifies %d gate %.1f/%.1f save %d passes %d%d%d%d"),
            Truck->Position.X,Truck->Position.Y,Campaign.Chapter,Terrain->Delivery.AtDestination(),
            Terrain->Delivery.NextGate().X,Terrain->Delivery.NextGate().Y,Saved,
            Campaign.Passed[1],Campaign.Passed[2],Campaign.Passed[3],Campaign.Passed[4]);
        return Saved && Truck->Position.Y<1255. && Campaign.Chapter==6;
    };
    if(!DriveRoute(false)){Report(TEXT("trial"));return false;}
    if(Terrain->Delivery.Complete() || Terrain->Delivery.LoadedM3()>0.)return false;
    // Return the previous test load to stock outside the surveyed surface.
    Terrain->Deposit({174,1645},3.,Truck->Cargo);Truck->Cargo={};
    Truck->StopWork();Truck->Position=Campaign.Route[0];Truck->Heading=-90.;
    Truck->UpdatePose(*Terrain);
    Terrain->Delivery.Reset();
    if(!WriteProgress())return false;
    Earthwork::Load Block;Block.Add(Earthwork::Material::Soil,12.);
    Terrain->Deposit({155,1582},1.5,Block);
    Terrain->Deposit({300,1255},1.5,Block);
    Campaign.Refresh=0;UpdateCampaign(Dt);
    const bool Blocked=Campaign.Chapter==6 && Campaign.Repair!=INDEX_NONE &&
        !Campaign.Reports[1].Ready && !Campaign.Reports[5].Ready;
    UE_LOG(LogTemp,Display,TEXT("Campaign damage blocked %d repair %d"),Blocked,Campaign.Repair);
    if(!Blocked||!RestoreProgress()||Campaign.Repair!=INDEX_NONE)return false;
    if(!Checkpoint(TEXT("Dispatch.json")))return false;
    if(!DriveRoute(true)||!Terrain->Delivery.AtDestination()||Terrain->Delivery.Complete())return false;
    if(!Checkpoint(TEXT("Arrival.json")))return false;
    Truck->ToggleUnload();
    for(int32 N=0;N<180 && Terrain->Delivery.InFlightM3()<.01;++N)Hold(1);
    const double InAir=Terrain->Delivery.InFlightM3();
    if(InAir<.01 || !WriteProgress() || !RestoreProgress() ||
        FMath::Abs(InAir-Terrain->Delivery.InFlightM3())>1.e-6)return false;
    UE_LOG(LogTemp,Display,TEXT("Campaign restored in flight %.4f m3"),InAir);
    Hold(640);
    Report(TEXT("after"));
    UE_LOG(LogTemp,Display,TEXT("Campaign unloaded %.5f chapter %d prechecks %d"),Terrain->Delivery.DeliveredM3(),Campaign.Chapter,OK);
    if(!OK||Campaign.Chapter!=7 || !WriteProgress()||!RestoreProgress())return false;
    Hold(100);
    return Campaign.Chapter==7 && bFinished;
}

#if WITH_EDITOR
// Rendered, repeatable companion to the isolated test. Capture the ordinary HUD
// and cameras. Only the bulk preparation and staging between runs are fixtures.
void AMudOperator::CampaignTourInput()
{
    const auto Shot=[&](FString Name)
    {
        FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(
            FPaths::ProjectSavedDir()/TEXT("Campaign")/(Name+TEXT(".png"))),false,false);
    };
    const auto Next=[&]()
    {
        UE_LOG(LogTemp,Display,TEXT("Campaign tour stage %d frame %d chapter %d at %.1f/%.1f"),
            TourStage,TourFrame,Campaign.Chapter,GetPosition().X,GetPosition().Y);
        ++TourStage;TourFrame=0;TourRoute=0;
    };
    ++TourFrame;
    auto* Vehicle=GetMachine();
    Throttle=Steering=0; bBrake=false;
    if(TourFrame>1250)
    {
        UE_LOG(LogTemp,Error,TEXT("Campaign tour blocked at stage %d, chapter %d, %.1f/%.1f, %s"),
            TourStage,Campaign.Chapter,GetPosition().X,GetPosition().Y,*MissionText());
        FPlatformMisc::RequestExitWithStatus(false,1);return;
    }
    if(TourStage==0)
    {
        if(TourFrame==1)IFileManager::Get().MakeDirectory(*(FPaths::ProjectSavedDir()/TEXT("Campaign")),true);
        if(TourFrame==15)Shot(TEXT("Start"));
        if(TourFrame==20)SwitchMap();
        if(TourFrame==25)Shot(TEXT("Map"));
        if(TourFrame==29){SwitchMap();WorkTool();}
        if(TourFrame>34)Throttle=.84;
        if(TourFrame==56)Shot(TEXT("Blade"));
        if(Vehicle->Position.Y<1606.)Next();
    }
    else if(TourStage==1)
    {
        bBrake=true;
        if(TourFrame==6)Shot(TEXT("Yard"));
        if(TourFrame==14 && Campaign.Chapter==1)
        {
            Vehicle->StopWork();Vehicle->Position={141,1624};Vehicle->UpdatePose(*Terrain);
            for(int32 I=1;I<=5;++I)Terrain->PrepareCampaignTest(I);
            SwapVehicle();SwapVehicle();SwapVehicle();
            Next();
        }
    }
    else if(TourStage==2||TourStage==4)
    {
        bBrake=true;
        if(TourFrame==3)Service();
        if(TourFrame==10)
        {
            if(bDepotLoad)Service();
            Next();
        }
    }
    else if(TourStage==3||TourStage==5)
    {
        if(Vehicle->Position.Y>1252.)
        {
            const auto Axis=TestDrive(Campaign.Route,TourRoute,*Vehicle);
            Throttle=Axis.Throttle;Steering=Axis.Steering;
            if(TourFrame%60==22)Shot(FString::Printf(TEXT("Pass%d-%03d"),TourStage,TourFrame));
            if(TourLastShot!=Campaign.Chapter)
            {
                TourLastShot=Campaign.Chapter;
                Shot(FString::Printf(TEXT("Chapter%d"),Campaign.Chapter+1));
            }
            if(TourStage==5 && (TourFrame==260||TourFrame==410))SwitchCamera();
        }
        else
        {
            bBrake=true;
            if(FMath::Abs(Vehicle->Speed)<.05 && Campaign.Chapter==6)
            {
                if(TourStage==3)
                {
                    Terrain->Deposit({174,1645},3.,Vehicle->Cargo);
                    Vehicle->Cargo={};
                    Recover();
                }
                else Unload();
                Next();
            }
        }
    }
    else
    {
        bBrake=true;
        if(TourFrame==9)Shot(TEXT("Tip"));
        if(TourFrame==45)Shot(TEXT("Finish"));
        if(TourFrame==64)
        {
            UE_LOG(LogTemp,Display,TEXT("Campaign tour finished chapter %d landed %.5f"),Campaign.Chapter,Terrain->Delivery.DeliveredM3());
            FPlatformMisc::RequestExitWithStatus(false,Campaign.Chapter==7?0:1);
        }
    }
}
#endif
