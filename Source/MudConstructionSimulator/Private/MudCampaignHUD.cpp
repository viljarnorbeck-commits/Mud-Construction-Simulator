#include "MudGameMode.h"
#include "MudTerrain.h"
#include "MudMachine.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"

void AMudHUD::DrawCampaign(const AMudOperator& Player)
{
    const auto& C=Player.Campaign;
    const auto* T=Player.GetTerrain();
    const auto* M=Player.GetMachine();
    const bool Map=Player.bShowMap, Cab=Player.IsCabView();
    const float S=FMath::Max(.4f,FMath::Min(Canvas->SizeY/820.f,Canvas->SizeX/1190.f));
    const float W=Canvas->SizeX/S,H=Canvas->SizeY/S;
    const FLinearColor Panel(.013,.029,.031,.94), Ink(.92,.956,.93), Amber(1.f,.62,.16),
        Muted(.59,.71,.67), Teal(.33,.86,.63),Dark(.008,.015,.017), Line(.08,.14,.14);
    auto Box=[&](float X,float Y,float Width,float Height,FLinearColor Color)
    {
        DrawRect(Color,X*S,Y*S,Width*S,Height*S);
    };
    auto Text=[&](FString String,float X,float Y,float Size,FLinearColor Color,float Limit=460.f)
    {
        float TW=0,TH=0;
        GetTextSize(String,TW,TH,GEngine->GetSmallFont(),Size);
        if(TW>Limit) Size*=Limit/TW;
        DrawText(String,Color,X*S,Y*S,GEngine->GetSmallFont(),S*Size);
    };
    auto Stroke=[&](FVector2D A,FVector2D B,FLinearColor Color,float Size=2.f)
    {
        DrawLine(A.X*S,A.Y*S,B.X*S,B.Y*S,Color,S*Size);
    };
    const int32 Current=C.Tracked;
    const FVector2D Here=Player.GetPosition(), Goal=Player.CampaignTarget(Current);
    const auto& Story=MudBrief(Current);
    const int32 Progress=Current==6?(C.Chapter>6?100:C.Repair!=INDEX_NONE?0:T->Delivery.AtDestination()?85:T->Delivery.EnRoute()?55:10):
        FMath::Min(C.Reports[Current].Percent, C.NeedsDrive(Current)&&!C.Passed[Current]?90:100);
    const FString Distance=C.Chapter>6&&Current==6?TEXT("7 / 7"):FString::Printf(TEXT("%.0f m"),FVector2D::Distance(Here,Goal));
    const float CW=492;
    if(Map)Box(0,0,W,H,FLinearColor(.004,.01,.012,.55));
    Box(22,22,CW,141,Panel);
    Box(22,22,4,141,Amber);
    Text(FString::Printf(TEXT("%s    /    %02d   AV   07"),Current<C.Chapter?TEXT("KLART"):TEXT("UPPDRAG"),Current+1),42,34,1.08f,Amber);
    Text(Distance,425,34,1.1f,Ink,78);
    Text(Story.Title,42,55,1.65f,Ink,455);
    Text(Player.MissionText(),42,87,1.21f,Ink,455);
    Text(Player.CampaignReading(Current),42,114,1.03f,Muted,455);
    Box(42,142,452,4,Line);
    Box(42,142,452*Progress/100.f,4,Progress==100?Teal:Amber);
    if(!Map && C.BannerTime>0.)
    {
        Box(22,169,CW,56,Panel);
        FString A=C.Banner,B;
        if(A.Len()>58)
        {
            int32 BreakAt=58;
            while(BreakAt>16 && A[BreakAt]!=TCHAR(' ')) --BreakAt;
            B=A.Mid(BreakAt+1); A.LeftInline(BreakAt);
        }
        Text(A,42,178,1.09f,Amber,455);
        Text(B,42,199,1.09f,Ink,455);
    }
    if(Map)
    {
        Box(22,178,CW,336,Panel);
        Text(TEXT("VÄGEN GENOM DALEN"),42,195,1.14f,Amber);
        for(int32 I=0;I<7;++I)
        {
            const float Y=227+I*38;
            if(I==Current)Box(34,Y-5,CW-24,31,Line);
            Text(FString::Printf(TEXT("%02d"),I+1),44,Y,1.12f,I==Current?Amber:Muted);
            Text(MudBrief(I).Title,80,Y,1.12f,Ink,306);
            const FString State=Player.CampaignNeedsRepair(I)?TEXT("Åtgärda"):I<C.Chapter?TEXT("Klar"):I==C.Chapter?TEXT("Aktiv"):TEXT("Låst");
            Text(State,410,Y,1.06f,I<C.Chapter?Teal:I==C.Chapter?Amber:Muted,80);
        }
        Text(TEXT("O   Byt uppdrag        9   Stäng kartan        H   Markeringar"),42,480,1.02f,Muted);
    }
    if(Map || C.Markers)
    {
        // A cropped section of the real overview keeps the four-metre lanes legible.
        const float Side=Map?FMath::Min(H-126,W-CW-88):182.f;
        const FVector2D Corner(W-Side-24,Map?42:25);
        const double Span=Map?474.:145.;
        const FVector2D Origin=(Map?FVector2D(226,1448):Here)-FVector2D(Span*.5,Span*.5);
        const double World=T->GetWorldSize();
        const auto Point=[&](FVector2D Pos){return Corner+(Pos-Origin)*(Side/Span);};
        const auto Inside=[&](FVector2D Pos){return Pos.X>Corner.X+3&&Pos.Y>Corner.Y+3&&Pos.X<Corner.X+Side-3&&Pos.Y<Corner.Y+Side-3;};
        Box(Corner.X-3,Corner.Y-3,Side+6,Side+(Map?59:30),Panel);
        if(auto* Overview=T->GetOverview())
            DrawTexture(Overview,Corner.X*S,Corner.Y*S,Side*S,Side*S,Origin.X/World,Origin.Y/World,Span/World,Span/World,FLinearColor(.71,.80,.77));
        Box(Corner.X,Corner.Y,Side,Side,FLinearColor(.003,.016,.018,.37));
        // Stroke the whole casing first. At this scale one segment is shorter
        // than the stroke, so per-segment casings would cover the yellow line.
        for(int32 Pass=0;Pass<2;++Pass)
            for(int32 J=1;J<C.Route.Num();++J)
            {
                const auto A=Point(C.Route[J-1]),B=Point(C.Route[J]);
                if(Inside(A)&&Inside(B)) Stroke(A,B,Pass?Amber:Dark,Pass?(Map?3:2):(Map?7:5));
            }
        for(const auto& P:T->Piles)
        {
            const auto A=Point(P.Center);
            if(!Inside(A))continue;
            Box(A.X-4,A.Y-4,9,9,Ink);
            if(Map)
            {
                const FString Kind=P.Material==Earthwork::Material::Gravel?TEXT("Grus"):TEXT("Jord");
                Text(Kind,A.X+(P.Center.Y>1620?10:-49),A.Y-9,1.03f,Ink,43);
            }
        }
        for(int32 I=0;I<6;++I)
        {
            auto P=Point(ValleyRoute::Site(I).Center);
            if(!Inside(P))continue;
            if(Map)
            {
                const auto OriginPin=P;
                P.X+=32;
                Stroke(OriginPin,P,Ink,1.2f);
                Box(P.X-11,P.Y-11,23,23,I==Current?Amber:Panel);
                Text(FString::FromInt(I+1),P.X-4,P.Y-9,1.15f,I==Current?Dark:Ink);
            }
            else Box(P.X-3,P.Y-3,6,6,I<C.Chapter?Teal:Amber);
        }
        for(auto* Vehicle:Player.GetFleet())
        {
            auto P=Point(Vehicle->Position);
            if(Inside(P))Box(P.X-2,P.Y-2,4,4,Muted);
        }
        auto Pin=Point(Goal);
        Pin.X=FMath::Clamp(Pin.X,Corner.X+6.,Corner.X+Side-6.);
        Pin.Y=FMath::Clamp(Pin.Y,Corner.Y+6.,Corner.Y+Side-6.);
        const auto A=Point(Here);
        if(Inside(A))
        {
            const double R=FMath::DegreesToRadians(M?M->Heading:Player.FootFacing);
            const FVector2D Nose(FMath::Cos(R),FMath::Sin(R)), Right(-Nose.Y,Nose.X);
            Stroke(A-Nose*5.+Right*4.,A+Nose*8.,Ink,3);Stroke(A-Nose*5.-Right*4.,A+Nose*8.,Ink,3);
        }
        const FLinearColor Signal(1,.27,.12);
        Stroke(Pin-FVector2D(6,6),Pin+FVector2D(6,6),Signal,3);
        Stroke(Pin-FVector2D(6,-6),Pin+FVector2D(6,-6),Signal,3);
        Text(Map?TEXT("X   Nästa åtgärd       >   Din position       ■   Upplag       Norr uppåt"):TEXT("9   Karta     O   Uppdrag"),Corner.X+8,Corner.Y+Side+5,1.01f,Ink,Side-16);
        if(Map)Text(TEXT("Den gula linjen visar den föreslagna vägen."),Corner.X+8,Corner.Y+Side+27,1.f,Muted);
    }
    if(!Map && C.Markers)
    {
        // Screen-space guides must stop before crossing the operator's cab,
        // the driving machine, or an instrument panel.
        FBox2D Body(ForceInit);
        if(M && !Cab)
        {
            const auto Pose=M->GetActorTransform();
            const double Reach=M->Kind==EMudMachine::Truck||M->Kind==EMudMachine::Dumper?490.:335.;
            for(double DX:{-Reach,Reach})for(double DY:{-175.,175.})for(double DZ:{0.,344.})
            {
                FVector2D Pix;
                if(GetOwningPlayerController()->ProjectWorldLocationToScreen(
                    Pose.TransformPositionNoScale({DX,DY,DZ}),Pix,true)) Body+=Pix/S;
            }
        }
        const auto Screen=[&](FVector2D Pos,FVector2D& Out)
        {
            FVector2D Pix;
            if(!GetOwningPlayerController()->ProjectWorldLocationToScreen(
                FVector(Pos.X,Pos.Y,T->Height(Pos)+.14)*100.,Pix,true))return false;
            Out=Pix/S;
            if((Cab && Out.Y>H*.51) || (!Cab && M && Body.IsInside(Out)) ||
                (Out.X>W-238 && Out.Y<297) || (Out.X<545 && Out.Y<251) ||
                (Out.Y>H-184 && (Out.X<410||Out.X>W-446)))return false;
            return Out.X>4&&Out.X<W-4&&Out.Y>4&&Out.Y<H-4;
        };
        // Open dashes sit on the measured surface, never in the collision scene.
        const int32 Work=Current==6?C.Repair:Current;
        const double Range=FVector2D::Distance(Here,Goal);
        if(Work>=0 && Work<6 && Range<95.)
        {
            const auto& Zone=ValleyRoute::Site(Work);
            const auto Mark=[&](FVector2D A,FVector2D B)
            {
                const double Length=FVector2D::Distance(A,B);
                const auto D=(B-A).GetSafeNormal();
                for(double J=0.;J<Length;J+=1.55)
                {
                    FVector2D L,R;
                    if(Screen(A+D*J,L)&&Screen(A+D*FMath::Min(J+.9,Length),R))
                        Stroke(L,R,FLinearColor(1,.70,.18,.76),1.8f);
                }
            };
            for(double Sign:{-1.,1.})
            {
                const FVector2D Width(2.*Sign,0.);
                Mark(Zone.Entry+Width,Zone.Exit+Width);
                if(Work==0||Work==5)
                {
                    const FVector2D X(Sign*Zone.Width*.5,0.),Y(0.,Sign*Zone.Width*.5);
                    Mark(Zone.Center+X-Y,Zone.Center+X+Y);
                    Mark(Zone.Center-X+Y,Zone.Center+X+Y);
                }
            }
        }
        if(Current==6 && C.Chapter==6 && C.Repair<0 && T->Delivery.AtDestination())
            for(int32 I=0;I<40;++I)
            {
                FVector2D L,R;
                auto Rim=[&](double A){return Goal+FVector2D(FMath::Cos(A),FMath::Sin(A))*8.;};
                if(Screen(Rim(I*UE_DOUBLE_PI/20),L)&&Screen(Rim((I+.65)*UE_DOUBLE_PI/20),R))
                    Stroke(L,R,Teal);
            }
        FVector2D Aim;
        if(C.Chapter<=6 && Screen(Goal,Aim) && Range<110. && Aim.Y>75)
        {
            Stroke(Aim-FVector2D(0,30),Aim,Amber,2);
            Stroke(Aim-FVector2D(6,7),Aim,Amber,3);
            Stroke(Aim+FVector2D(6,-7),Aim,Amber,3);
            Box(Aim.X-27,Aim.Y-53,55,22,Panel);
            Text(Distance,Aim.X-19,Aim.Y-51,1.02f,Amber,44);
        }
    }
    const float Y=H-140.f;
    if(Player.bContactDebug && M && !Map)
    {
        const float Top=C.BannerTime>0?231:171;
        Box(22,Top,600,56,Panel);
        Text(M->ContactReport(),42,Top+6,1.f,Amber,565);
        const auto Tip=M->ToolPoint();
        Text(FString::Printf(TEXT("Skär %+.3f m     Flyttat %.5f m³/steg     Flak %.1f°"),Tip.Z-T->Height(FVector2D(Tip)),M->GetLastWorkVolume(),M->BedAngle()),42,Top+29,1.f,Ink,565);
    }
    const FString Notice=Player.StatusText();
    if(!Notice.IsEmpty())
    {
        Box(22,Y-43,492,35,Panel);
        Text(Notice,40,Y-35,1.07f,Amber,454);
    }
    if(Map)return;
    const bool Blade=M&&M->Kind==EMudMachine::Dozer;
    const bool TipBed=M&&(M->Kind==EMudMachine::Truck||M->Kind==EMudMachine::Dumper);
    const bool Dig=M&&M->Kind==EMudMachine::Excavator;
    if(M)
    {
        Box(22,Y,375,118,Panel);
        Text(M->Name(),40,Y+12,1.34f,Ink,204);
        Text(FString::Printf(TEXT("%.1f km/h    %.0f%% grepp"),FMath::Abs(M->Speed)*3.6,M->Grip*100),230,Y+15,1.05f,Muted,157);
        const auto Tip=M->ToolPoint();
        const double Edge=Tip.Z-T->Height(FVector2D(Tip));
        const FString Tool=TipBed?FString::Printf(TEXT("Flak   %.0f°     %.1f ton"),M->BedAngle(),M->Cargo.Mass()):
            FString::Printf(TEXT("%s   %+.2f m     %s"),Blade?TEXT("Skär"):TEXT("Skopa"),Edge,
                Blade?(M->bGrade?TEXT("Utjämning"):TEXT("Schaktning")):TEXT("över mark"));
        Text(Tool,40,Y+40,1.14f,M->IsMovingEarth()?Amber:Ink,336);
        Box(40,Y+74,176,6,Line);
        Box(40,Y+74,176.*M->Cargo.Volume()/M->Capacity(),6,Amber);
        Text(FString::Printf(TEXT("%.1f / %.1f m³"),M->Cargo.Volume(),M->Capacity()),231,Y+67,1.04f,Ink,148);
        Text(M->ToolDescription(),40,Y+91,1.f,Muted,345);
    }
    if(Player.bShowHelp)
    {
        Box(W-431,Y,409,118,Panel);
        Text(TEXT("O   Uppdrag       9   Karta       H   Markeringar"),W-413,Y+11,1.12f,Amber,377);
        Text(TEXT("WASD   Kör / gå      E   I / ur      Tab   Byt fordon"),W-413,Y+38,1.04f,Ink,377);
        const TCHAR* Controls=!M?TEXT("Skift   Spring      Mellanslag   Hoppa"):
            Blade?TEXT("V   Bladhöjd     G   Arbetssätt     I   Sprid"):
            Dig?TEXT("V   Gräv      G   Byt reglage      I   Tippa"):
            TipBed?TEXT("Upp / ned   Höj och sänk flaket"):TEXT("Pilar   Lyft och vinkla skopan");
        Text(Controls,W-413,Y+63,1.06f,Ink,377);
        Text(TEXT("C   Kamera     F5 / F9   Spara / läs     F1   Dölj     Esc   Paus"),W-413,Y+88,1.f,Muted,377);
    }
    else if(!C.Markers)
        Text(TEXT("O   Uppdrag      F1   Hjälp"),W-204,H-44,1.0f,Ink,188);
    if(!Cab && Player.FrameSeconds>0)
        Text(FString::Printf(TEXT("%.0f FPS"),1./Player.FrameSeconds),W-83, C.Markers?245:22,1.f,Ink,63);
}
