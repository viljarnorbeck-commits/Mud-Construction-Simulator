#include "MudMaterialReview.h"
#include "MudMachine.h"
#include "MudTerrain.h"
#include "LoaderRig.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "UnrealClient.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Engine/StaticMesh.h"
#include "Misc/FileHelper.h"

void AMudMaterialReview::ReviewFleet()
{
    static constexpr int32 Order[]={0,4,1,2,3};
    static const TCHAR* Names[]={TEXT("D6"),TEXT("L120H"),TEXT("EC300E"),TEXT("A30G"),TEXT("FMX")};
    static const TCHAR* Views[]={TEXT("front"),TEXT("side"),TEXT("rear"),TEXT("work"),TEXT("cab")};
    constexpr int32 Hold=9, FilmFrames=60, Warmup=7;
    const int32 Count=bFleetFilm?FilmFrames+Warmup:Hold*5;
    const int32 Index=(Frame-1)/Count,Local=(Frame-1)%Count;
    if(Index>=5 && Index<7)
    {
        ReviewTransfer(Index-3,Local);
        return;
    }
    if(Index>=7)
    {
        UE_LOG(LogTemp,Display,TEXT("Fleet review complete"));
        FPlatformMisc::RequestExit(false);return;
    }
    const int32 Shot=bFleetFilm?0:Local/Hold;
    auto* M=Fleet[Order[Index]];
    Center={163,1640};
    if(Local==0)
    {
        for(int32 I=0;I<Fleet.Num();++I)
        {
            auto* Other=Fleet[I];
            Other->StopWork();Other->Halt();Other->Cargo={};Other->Bed={};
            Other->RestoreArticulation(0);Other->Heading=0;Other->BucketTilt=Other->Swing=Other->BladeYaw=0;
            Other->Position=Other==M?Center:Center+FVector2D(-29,24+I*8);
            Other->UpdatePose(*Terrain);
        }
        if(!bFleetFilm) CheckFleetRig(M);
        M->RestoreArticulation(0);
        for(int32 I=0;I<56;++I)Terrain->UpdateTiles(Center);
    }
    const double T=FMath::Clamp(double(Local-Warmup)/(FilmFrames-1),0.,1.);
    const auto Cycle=[&](double A,double B,double N=1.){return FMath::Lerp(A,B,.5-.5*FMath::Cos(2*PI*T*N));};
    const double Bend=FMath::Sin(2*PI*T);
    if(Index==0)
    {
        M->Blade=(bFleetFilm?Cycle(.28,DozerRig::MaxLift):.46)-M->BladeLift;
        M->BladeYaw=bFleetFilm?DozerRig::MaxYaw*Bend:-12.;
        M->BucketTilt=bFleetFilm?DozerRig::MaxTilt*FMath::Sin(4*PI*T):3.;
    }
    if(Index==1)
    {
        M->Boom=bFleetFilm?Cycle(LoaderRig::MinBoom,LoaderRig::MaxBoom):1.;
        M->Curl=bFleetFilm?Cycle(LoaderRig::MaxCurl,LoaderRig::MinCurl):12.;
        M->RestoreArticulation(bFleetFilm?M->ArticulationLimit()*Bend:0.);
    }
    if(Index==2)
    {
        M->Boom=bFleetFilm?Cycle(8.,61.):27.;
        M->Stick=bFleetFilm?Cycle(-12.,-107.):-81.;
        M->Curl=bFleetFilm?Cycle(-95.,78.,2):10.;
        M->Swing=bFleetFilm?360*T:0.;
        M->BucketTilt=bFleetFilm?MachineMotion::MaxBucketTilt*Bend:0.;
    }
    if(Index>=3)
    {
        M->Bed.Angle=bFleetFilm?Cycle(0.,51.):0.;
        M->RestoreArticulation(bFleetFilm?M->ArticulationLimit()*Bend:0.);
    }
    if(bFleetFilm)
    {
        const double Travel=Local>Warmup?.055:0.;
        M->Position=Center;
        M->Position.X+=FMath::Max(0,Local-Warmup)*.055;
        M->AnimateRunningGear(Travel,0,Index==4?29*Bend:0.,Travel,0);
        Center=M->Position;
    }
    M->UpdatePose(*Terrain);
    M->UpdateCabInstruments();
    Terrain->UpdateTiles(Center);
    if(bFleetFilm||Local%Hold==0)
    {
        Camera->SetFieldOfView(Shot==4?92:Shot==3?80:55);
        const FVector Focus(Index==2?1.35:Index==1?.8:Index==0?.56:0.,0,
            bFleetFilm?(Index==0?1.55:Index==1?2.25:2.45):1.75);
        if(bFleetFilm)
        {
            const double R=Index==2?19.:Index>=3?14.:12.;
            View(Focus+FVector(R*.36,-R,4.2),Focus);
        }
        else if(Shot==0)View(Index==2?FVector(12,-3.8,4.7):FVector(10.8,-3.5,3.2),Focus);
        else if(Shot==1)View(Focus+FVector(0,-11,1.35),Focus);
        else if(Shot==2)View({-10,3.4,3.1},Focus);
        else if(Shot==3)
        {
            const FVector WorkFocus(Index==2?1.8:0.,0,2.1);
            View(WorkFocus-FRotator(-27,-55,0).Vector()*12,WorkFocus);
        }
        else
        {
            const FTransform Seat=M->CabView();
            Camera->SetWorldLocationAndRotation(Seat.GetLocation(),Seat.GetRotation()*FRotator(-15,0,0).Quaternion());
        }
        if(!bFleetFilm||Local==0) Camera->NotifyCameraCut();
    }
    if(bFleetFilm?Local>=Warmup:Local%Hold==Hold-2)
    {
        const FString Suffix=bFleetFilm?FString::Printf(TEXT("%03d"),Local-Warmup):FString(Views[Shot]);
        FScreenshotRequest::RequestScreenshot(Folder/(FString(Names[Index])+TEXT("-")+Suffix+TEXT(".png")),false,false);
    }
}


// Exercise actual component transforms independently of the shorter presentation take.
void AMudMaterialReview::CheckFleetRig(AMudMachine* M)
{
    int32 Poses=0,Errors=0;
    double WorstPin=0,MaxStroke=0,MinStroke=BIG_NUMBER;
    const auto Check=[&]()
    {
        M->UpdatePose(*Terrain);
        ++Poses;
        for(const auto& H:M->Hydraulics)
        {
            const FVector A=H.Base->GetComponentTransform().TransformPosition(H.BasePin);
            const FVector B=H.End->GetComponentTransform().TransformPosition(H.RodPin);
            const auto& Barrel=H.Housing->GetComponentTransform();
            const auto& Rod=H.Rod->GetComponentTransform();
            const double Stroke=(FVector::Distance(A,B)/H.LengthCm-1)/(H.Sleeves.Num()+1);
            MinStroke=FMath::Min(MinStroke,Stroke);
            MaxStroke=FMath::Max(MaxStroke,Stroke);
            if(!FMath::IsFinite(Stroke)||Stroke<0||Stroke>.95)
            {
                if(Errors<3) UE_LOG(LogTemp,Error,TEXT("Fleet stroke %s barrel %.1f fraction %.3f"),M->Name(),H.LengthCm,Stroke);
                ++Errors;
            }
            WorstPin=FMath::Max(WorstPin,FVector::Distance(A,Barrel.TransformPosition({0,0,-50})));
            WorstPin=FMath::Max(WorstPin,FVector::Distance(B,Rod.TransformPosition({0,0,50})));
        }
        if(M->Kind==EMudMachine::Dozer)
        {
            const double Lift=M->BladeLift+M->Blade;
            const auto O=DozerRig::Origin(Lift,M->BladeYaw,M->BucketTilt);
            for(int32 I=-6;I<=6;++I)
            {
                const auto P=DozerRig::Edge(DozerRig::HalfBlade*I/6.);
                const auto R=DozerRig::BladeRotate(P,Lift,M->BladeYaw,M->BucketTilt);
                const FVector Work=M->GetActorTransform().TransformPosition({O.X+R.X,O.Y+R.Y,O.Z+R.Z});
                const FVector Visual=M->Tool->GetComponentTransform().TransformPosition({P.X,P.Y,P.Z});
                WorstPin=FMath::Max(WorstPin,FVector::Distance(Work,Visual));
            }
        }
    };
    for(int32 I=0;I<=8;++I)for(int32 J=0;J<=10;++J)
    {
        const double U=I/8.,V=J/10.;
        if(M->Kind==EMudMachine::Dozer)
        {
            M->Blade=FMath::Lerp(DozerRig::MinLift,DozerRig::MaxLift,U)-M->BladeLift;
            M->BladeYaw=(2*V-1)*DozerRig::MaxYaw;
            for(int K=-4;K<=4;++K){M->BucketTilt=K*DozerRig::MaxTilt/4.;Check();}
        }
        else if(M->Kind==EMudMachine::Loader)
        {
            M->Boom=FMath::Lerp(LoaderRig::MinBoom,LoaderRig::MaxBoom,U);
            M->Curl=FMath::Lerp(LoaderRig::MinCurl,LoaderRig::MaxCurl,V);
            for(int K=-1;K<=1;++K){M->RestoreArticulation(K*M->ArticulationLimit());Check();}
        }
        else if(M->Kind==EMudMachine::Excavator)
        {
            M->Boom=FMath::Lerp(-32.,61.,U);M->Stick=FMath::Lerp(-107.,24.,V);
            M->Swing=360*V;
            for(int K=0;K<=10;++K)
            {
                M->Curl=FMath::Lerp(-95.,78.,K/10.);
                M->BucketTilt=MachineMotion::MaxBucketTilt*(K%3-1);
                Check();
            }
        }
        else
        {
            M->Bed.Angle=51*U;
            M->RestoreArticulation((2*V-1)*M->ArticulationLimit());
            if(M->Kind==EMudMachine::Truck)M->AnimateRunningGear(0,0,29*(2*V-1),0,0);
            Check();
        }
    }
    M->AnimateRunningGear(0,0,0,0,0);
    UE_LOG(LogTemp,Display,TEXT("Fleet rig %s poses %d, stroke %.4f..%.4f, pin/edge %.6f cm, violations %d"),
        M->Name(),Poses,MinStroke,MaxStroke,WorstPin,Errors);
    if(Errors||WorstPin>.01) UE_LOG(LogTemp,Error,TEXT("Fleet rig failed %s"),M->Name());
}

void AMudMaterialReview::ReviewTransfer(int32 ReceiverIndex,int32 Local)
{
    auto* Loader=Fleet[4];
    auto* Truck=Fleet[ReceiverIndex];
    const FString Tag=ReceiverIndex==2?TEXT("Load-A30G"):TEXT("Load-FMX");
    Center={163,1640};
    if(Local==0)
    {
        for(auto* M:Fleet)
        {
            M->StopWork();M->Halt();M->Cargo={};M->Bed={};M->RestoreArticulation(0);
            M->Heading=0;M->Position=Center+FVector2D(-32,15+Fleet.IndexOfByKey(M)*8);
            M->UpdatePose(*Terrain);
        }
        Loader->Position=Center;Loader->Boom=LoaderRig::MaxBoom;Loader->Curl=16;
        Loader->Cargo.Add(Earthwork::Material::Gravel,1.8);
        Loader->UpdatePose(*Terrain);
        Truck->Heading=90;Truck->Position=Center+FVector2D(3.9,0);
        Truck->UpdatePose(*Terrain);
        Truck->Position+=Center+FVector2D(3.9,0)-FVector2D(Truck->BedLoadPoint());
        Truck->UpdatePose(*Terrain);
        Camera->SetFieldOfView(49);
        View({8.2,-9.6,6.1},{2.1,0,2.85});
        Camera->NotifyCameraCut();
    }
    if(Local>7)
    {
        for(int32 I=0;I<5;++I)
        {
            Loader->Work(1./60,0,1,*Terrain,Fleet);
            Terrain->AdvancePours(1./60);
            Terrain->UpdateSpills(1./60);
        }
        Truck->UpdatePose(*Terrain);
    }
    Terrain->UpdateTiles(Center);
    const int32 Last=bFleetFilm?66:44;
    if(Local==Last)
    {
        UE_LOG(LogTemp,Display,TEXT("Fleet %s received %.4f m3, retained %.4f"),*Tag,Truck->Cargo.Volume(),Loader->Cargo.Volume());
        if(Truck->Cargo.Volume()<1.799)UE_LOG(LogTemp,Error,TEXT("Fleet transfer failed %s"),*Tag);
    }
    if(bFleetFilm?Local>=7:Local==7||Local==24||Local==Last-1)
    {
        const FString Suffix=bFleetFilm?FString::Printf(TEXT("%03d"),Local-7):
            FString(Local==7?TEXT("ready"):Local==24?TEXT("tip"):TEXT("done"));
        FScreenshotRequest::RequestScreenshot(Folder/(Tag+TEXT("-")+Suffix+TEXT(".png")),false,false);
    }
}

// Controlled wet patch in the ordinary valley. Never assign a material parameter
// from the review: contact, work, transport and save/load use production paths.
void AMudMaterialReview::ReviewFinish()
{
    using namespace MachineFinish;
    constexpr int32 Frames=106;
    constexpr double Dt=1./60;
    const int32 Index=(Frame-1)/Frames,Local=(Frame-1)%Frames;
    const int32 Order[]={0,4,1,2,3};
    const TCHAR* FinishNames[]={TEXT("D6"),TEXT("L120H"),TEXT("EC300E"),TEXT("A30G"),TEXT("FMX")};
    if(Index>=5)
    {
        FFileHelper::SaveStringToFile(TerrainDriveLog,*(Folder/TEXT("contact.csv")));
        UE_LOG(LogTemp,Display,TEXT("Finish review complete"));
        FPlatformMisc::RequestExit(false);
        return;
    }
    auto* M=Fleet[Order[Index]];
    const FVector2D Lane(163,1640);
    if(Local==0)
    {
        if(!ShadePanel)
        {
            ShadePanel=NewObject<UStaticMeshComponent>(this);
            ShadePanel->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
            ShadePanel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            ShadePanel->SetHiddenInGame(true);
            ShadePanel->SetCastHiddenShadow(true);
            ShadePanel->SetWorldScale3D({29,29,.15});
            ShadePanel->RegisterComponent();
            TerrainDriveLog=TEXT("name,dry_m,wet_m,dry_dust,left_soil,right_soil,wetness,lower,tool,save,groups\n");
        }
        ShadePanel->SetCastShadow(false);
        for(int32 I=0;I<Fleet.Num();++I)
        {
            auto* Other=Fleet[I];
            Other->StopWork();Other->Halt();Other->Cargo={};Other->Bed={};
            Other->RestoreArticulation(0);Other->Heading=0;Other->RestoreFinish({});
            Other->Position=Other==M?Lane+FVector2D(-7.,-8.):Lane+FVector2D(-36,10+I*8.);
            Other->UpdatePose(*Terrain);
        }
        Center=M->Position;
        DriveStart=Center;
        for(int32 I=0;I<60;++I)Terrain->UpdateTiles(Center);
        Camera->SetFieldOfView(59);
    }
    if(Local==24)
    {
        TerrainDriveLog+=FString::Printf(TEXT("%s,%.3f,"),FinishNames[Index],FVector2D::Distance(M->Position,DriveStart));
        DryDust=M->Finish[Left].Dust;
        M->Halt();M->RestoreArticulation(0);M->Heading=0;
        M->Position=DriveStart=Lane;
        if(Index==0)Terrain->Pits.Add({Lane+FVector2D(4,-2),{18,7}});
        const double Level=Terrain->Height(Lane);
        for(int32 X=-5;X<=13;++X)for(int32 Y=-4;Y<=4;++Y)
        {
            const FVector2D P=Lane+FVector2D(X,Y);
            Terrain->Excavate(P,.49,1000,Level-.26);
            Earthwork::Load Fill;
            Fill.Add(Earthwork::Material::Clay,FMath::Max(0.,Level-Terrain->Height(P)));
            Terrain->Deposit(P,.49,Fill);
        }
        if(Index==0)M->Blade=-.65;
        if(Index==1){M->Boom=LoaderRig::MinBoom;M->Curl=0;}
        M->UpdatePose(*Terrain);
        if(Index<2)
        {
            Earthwork::Load Pile;Pile.Add(Earthwork::Material::Clay,2.4);
            Terrain->Deposit(FVector2D(M->ToolPoint())+FVector2D(.65,0),1.22,Pile);
        }
        if(Index>=3)
        {
            Earthwork::Load Incoming;Incoming.Add(Earthwork::Material::Clay,4.);
            Terrain->Pour(M->BedLoadPoint()+FVector(0,0,2.2),FVector::ZeroVector,.65,Incoming);
            Terrain->SettlePours();
        }
    }
    if(Local==39&&Index==2){M->Halt();M->ToggleTool();}
    if(Local>=5&&Local<77)
    {
        for(int32 I=0;I<6;++I)
        {
            const bool Dry=Local<24;
            const bool Driving=Dry||Local<(Index==2?39:Index>=3?49:46);
            M->Drive(Dt,Driving?.67:0,Driving&&Index!=2?.12:0,!Driving,*Terrain,Fleet);
            const double Lift=Dry?0:Index==0?(Local>=46&&Local<62?1.:0.):
                Index==1?(Local>=43&&Local<69?1.:0.):Index>=3&&Local>=50?1.:0.;
            M->Work(Dt,Lift,Index==1&&Local>=38&&Local<48?-.6:0.,*Terrain,Fleet);
            Terrain->AdvancePours(Dt);Terrain->UpdateSpills(Dt);
        }
    }
    Center=M->Position;
    M->UpdatePose(*Terrain);M->UpdateCabInstruments();Terrain->UpdateTiles(Center);
    const FVector Target(Index==2?1.6:0.,0,1.9);
    const FVector Close=Index>=3?FVector(-.6,0,1.17):FVector(1.7,0,1.2);
    if(Local<77)
    {
        if(Local>=61&&Local<70)
        {
            // Trace the working surface from its own pin, including the raised bed.
            Camera->SetFieldOfView(57);
            const auto WorldPin=Index>=3?M->BedLoadPoint():M->ToolPoint();
            const auto Pin=WorldPin-FVector(Center,Terrain->Height(Center));
            const FVector Offset=Index>=3?FVector(-6,-4,4.8):
                Index==2?FVector(-2.2,-4.1,1.3):FVector(4,-3.6,1.8);
            const FVector Aim=Pin+FVector(0,0,Index>=3?.15:.52);
            View(Aim+Offset,Aim);
        }
        else if(Local<15||Local>=70)
        {
            Camera->SetFieldOfView(80);
            View(Target-FRotator(-27,-55,0).Vector()*12,Target);
        }
        else
        {
            Camera->SetFieldOfView(58);
            View({Index==2?10.:8.,-7.5,3.8},Target);
        }
    }
    if(Local==77)
    {
        M->Halt();
        Camera->SetFieldOfView(63);
        View(Close+FVector(2.4,-5.7,.85),Close);
        Camera->NotifyCameraCut();
    }
    if(Local==85)
    {
        ShadePanel->SetWorldLocation(M->GetActorLocation()+FVector(730,548,990));
        ShadePanel->SetCastShadow(true);
    }
    if(Local==95)
    {
        Camera->SetFieldOfView(80);
        View(Target-FRotator(-27,-55,0).Vector()*12,Target);
        Camera->NotifyCameraCut();
    }
    if(Local==104)
    {
        const auto Row=MakeShared<FJsonObject>();
        FJsonObject Legacy;
        M->SaveFinish(*Row);
        FString Json;
        auto Writer=TJsonWriterFactory<>::Create(&Json);
        TSharedPtr<FJsonObject> Readback;
        const bool RoundTrip=FJsonSerializer::Serialize(Row,Writer,true)&&
            FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Readback)&&Readback.IsValid();
        State Copy{};
        bool Valid=AMudMachine::ReadFinish(Legacy,Copy)&&RoundTrip&&AMudMachine::ReadFinish(*Readback,Copy);
        Legacy.SetArrayField(TEXT("surfaceFilm"),{MakeShared<FJsonValueNumber>(2.)});
        Valid&=!AMudMachine::ReadFinish(Legacy,Copy);
        int32 Groups=0;
        for(int32 I=0;I<Count;++I)
        {
            const auto& A=M->Finish[I];const auto& B=Copy[I];
            Valid&=FMath::IsNearlyEqual(A.Soil,B.Soil,1.e-7)&&FMath::IsNearlyEqual(A.Wet,B.Wet,1.e-7)
                &&FMath::IsNearlyEqual(A.Dust,B.Dust,1.e-7);
            Groups+=!M->FinishGroups[I].Parts.IsEmpty();
        }
        M->RestoreFinish(Copy);
        const auto& L=Copy[Left];
        TerrainDriveLog+=FString::Printf(TEXT("%.3f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%d,%d\n"),
            FVector2D::Distance(Center,DriveStart),DryDust,L.Soil,Copy[Right].Soil,L.Wet,
            Copy[Lower].Soil,Copy[Implement].Soil,Valid,Groups);
        if(!Valid||Groups!=Count||L.Soil<.02||Copy[Implement].Soil<=0)
            UE_LOG(LogTemp,Error,TEXT("Finish check failed %s"),FinishNames[Index]);
    }
    const int32 Shots[]={13,22,32,45,59,68,75,83,93,103};
    const TCHAR* Views[]={TEXT("work"),TEXT("dry"),TEXT("drive"),TEXT("contact"),TEXT("lift"),
        TEXT("raised"),TEXT("dirty"),TEXT("close"),TEXT("shade"),TEXT("shadework")};
    for(int32 I=0;I<UE_ARRAY_COUNT(Shots);++I)
        if(Local==Shots[I])FScreenshotRequest::RequestScreenshot(
            Folder/(FString(FinishNames[Index])+TEXT("-")+Views[I]+TEXT(".png")),false,false);
}
