#include "MudCampaign.h"
#include "MudGameMode.h"
#include "MudMachine.h"
#include "MudTerrain.h"
#include "MudAudio.h"
#include "Dom/JsonObject.h"

namespace
{
constexpr int32 FinalIndex=FMudCampaign::Final;
FString IdAt(int32 I) { return I>FinalIndex ? TEXT("finished") : MudBrief(I).Id; }
int32 Lookup(const FString& Id)
{
    for(int32 I=0;I<=FinalIndex+1;++I) if(IdAt(I)==Id) return I;
    return INDEX_NONE;
}
}

FVector2D FMudCampaign::NextTrialPoint(int32 I) const
{
    const auto& S=ValleyRoute::Site(I);
    return BestGate(I)==0?S.Entry:BestGate(I)==1?S.Center:S.Exit;
}

void FMudCampaign::RecordDrive(AMudTerrain& Terrain,int32 Slot,FVector2D From,FVector2D To,double PayloadM3,bool Upright,double Dt)
{
    const double Run=FVector2D::Distance(From,To);
    for(int32 I=1;I<=4;++I)
    {
        if(I<Chapter || Passed[I])continue;
        auto& Proof=Trials[Slot][I];
        const auto& S=ValleyRoute::Site(I);
        const FVector2D Axis=(S.Exit-S.Entry).GetSafeNormal();
        const double Width=I==4?11.:3.5;
        const double Along=(To-S.Entry)|Axis;
        const double Length=FVector2D::Distance(S.Entry,S.Exit);
        if(!Upright || (I==2 && PayloadM3+1.e-5<Payload) || Run>Dt*28.+.01 ||
            FMath::Abs((To-S.Entry)^Axis)>Width || Along < -5. || Along>Length+5.)
        {
            Proof={};
            continue;
        }
        if(Run<1.e-7) continue;
        if(Proof.Gate==0 && FMath::Abs(Along)<3.) Proof.Gate=1;
        if(Proof.Gate==0)continue;
        Proof.Distance=FMath::Clamp(Proof.Distance+((To-From)|Axis),0.,Length);
        if(Proof.Gate==1 && FMath::Abs((To-S.Center)|Axis)<2.)Proof.Gate=2;
        if(Proof.Gate==2 && Along>=Length-1. && Proof.Distance>=Length-4.1)
        {
            // The final wheel passes may themselves have compacted the soft section.
            Reports[I]=ValleyRoute::Inspect(Terrain,I);
            Passed[I]=Reports[I].Ready;
            Proof={};
            Refresh=0;
        }
    }
}

void FMudCampaign::Inspect(AMudTerrain& Terrain,bool All)
{
    for(int32 I=0;I<=Final;++I)
    {
        if(!All && Chapter!=Final && I!=Tracked && I!=Chapter)continue;
        if(!All && Resurvey>0. && SeenRevision[I]==Terrain.GetRouteRevision(I))continue;
        SeenRevision[I]=Terrain.GetRouteRevision(I);
        Reports[I]=ValleyRoute::Inspect(Terrain,I);
    }
    if(All || Resurvey<=0.)Resurvey=3.;
    Repair=INDEX_NONE;
    if(Chapter==Final)
        for(int32 I=0;I<=Final;++I)
            if(!Reports[I].Ready && !(I==5 && Unloading)) { Repair=I; break; }
}

TSharedPtr<FJsonObject> FMudCampaign::Save() const
{
    auto Out=MakeShared<FJsonObject>();
    Out->SetNumberField(TEXT("version"),1);
    Out->SetStringField(TEXT("current"),IdAt(Chapter));
    Out->SetStringField(TEXT("tracked"),IdAt(Tracked));
    Out->SetBoolField(TEXT("markers"),Markers);
    Out->SetBoolField(TEXT("unloading"),Unloading);
    for(int32 I=1;I<=4;++I)
    {
        auto Trial=MakeShared<FJsonObject>();
        Trial->SetBoolField(TEXT("passed"),Passed[I]);
        for(int32 Slot=0;Slot<2;++Slot)
        {
            Trial->SetNumberField(Slot?TEXT("truckGate"):TEXT("haulerGate"),Trials[Slot][I].Gate);
            Trial->SetNumberField(Slot?TEXT("truckRun"):TEXT("haulerRun"),Trials[Slot][I].Distance);
        }
        Out->SetObjectField(IdAt(I),Trial);
    }
    return Out;
}

bool FMudCampaign::Read(const FJsonObject& Source)
{
    int32 Version=0;
    FString Current,Following;
    if(!Source.TryGetNumberField(TEXT("version"),Version) || Version!=1 ||
       !Source.TryGetStringField(TEXT("current"),Current) || !Source.TryGetStringField(TEXT("tracked"),Following) ||
       !Source.TryGetBoolField(TEXT("markers"),Markers)|| !Source.TryGetBoolField(TEXT("unloading"),Unloading))return false;
    Chapter=Lookup(Current); Tracked=Lookup(Following);
    if(Chapter<0||Tracked<0||Tracked>Chapter||Tracked>Final)return false;
    for(int32 I=1;I<=4;++I)
    {
        const TSharedPtr<FJsonObject>* Trial=nullptr;
        if(!Source.TryGetObjectField(IdAt(I),Trial)||!(*Trial)->TryGetBoolField(TEXT("passed"),Passed[I]))return false;
        for(int32 Slot=0;Slot<2;++Slot)
        {
            auto& Proof=Trials[Slot][I];
            if(!(*Trial)->TryGetNumberField(Slot?TEXT("truckGate"):TEXT("haulerGate"),Proof.Gate)||
               !(*Trial)->TryGetNumberField(Slot?TEXT("truckRun"):TEXT("haulerRun"),Proof.Distance)||
               Proof.Gate<0||Proof.Gate>2||!FMath::IsWithinInclusive(Proof.Distance,0.,150.))return false;
        }
    }
    return true;
}

void AMudOperator::TrackMission(int32 Index)
{
    if(!bCampaign || Index<0 || Index>6 || Index>Campaign.Chapter)return;
    Campaign.Tracked=Index;
    Campaign.Resurvey=0;
    Campaign.Refresh=0;
}

void AMudOperator::EnableDelivery()
{
    Terrain->Delivery.Configure(Campaign.Route,Campaign.Route[0],16.,ValleyRoute::Site(5).Center,8.,FMudCampaign::Payload,14.);
}

void AMudOperator::UpdateCampaign(double Dt)
{
    Campaign.BannerTime=FMath::Max(0.,Campaign.BannerTime-Dt);
    Campaign.Refresh-=Dt;
    Campaign.Resurvey-=Dt;
    if(Campaign.Chapter==6 && !Campaign.Unloading && Campaign.Repair==INDEX_NONE &&
        Terrain->Delivery.AtDestination() && Fleet[3]->IsTipping())
    {
        // Check the turning pad immediately before the first parcel leaves.
        // The delivered pile should not invalidate the work it just enabled.
        Campaign.Inspect(*Terrain,true);
        Campaign.Unloading=Campaign.Repair==INDEX_NONE;
    }
    if(Campaign.Refresh>0.)return;
    const int32 I=Campaign.Chapter;
    const bool WasReady=I<6 && Campaign.Reports[I].Ready;
    Campaign.Refresh=I==6?.85:.45;
    Campaign.Inspect(*Terrain,I==6 && Terrain->Delivery.Complete() && Campaign.Repair==INDEX_NONE);
    if(I>6)return;
    if(I==6)
    {
        const auto& Trip=Terrain->Delivery;
        if(Trip.NeedsRetry() || (!Trip.AtDestination()&&!Trip.Complete()) ||
            (!Fleet[3]->IsTipping() && Trip.InFlightM3()+Trip.DeliveredM3()<1.e-6)) Campaign.Unloading=false;
        if(!Trip.Complete() || Campaign.Repair!=INDEX_NONE) return;
    }
    else if(!Campaign.Built(I))
    {
        if(!WasReady && Campaign.Reports[I].Ready)
        {
            Campaign.Banner=TEXT("Erik   /   Profilen ser bra ut. Nu behöver vi en provkörning.");
            Campaign.BannerTime=4.;
        }
        return;
    }
    ++Campaign.Chapter;
    Campaign.Tracked=FMath::Min(Campaign.Chapter,6);
    Campaign.Banner=MudBrief(I).Speaker+TEXT("   /   ")+MudBrief(I).Closing;
    Campaign.BannerTime=8.;
    if(Campaign.Chapter==6) EnableDelivery();
    Campaign.Inspect(*Terrain,true);
    bFinished=Campaign.Chapter>6;
    if(Audio && !bProtectSave)Audio->Interface(TEXT("Goal"));
    if(NextAutosave>0 && !bProtectSave && !WriteProgress())
        Notify(TEXT("Kunde inte spara kapitlet. Försök igen med F5."));
    UE_LOG(LogTemp,Display,TEXT("Valley campaign completed %s, next %s"),*MudBrief(I).Id,*IdAt(Campaign.Chapter));
}

FString AMudOperator::CampaignRequirements(int32 I) const
{
    FString Rules=ValleyRoute::Requirements(I);
    if(I==6) Rules+=TEXT(" Lasta minst 6 m³ grus i FMX inom 16 m från depåmärket. Följ hela leden. Lossa minst 6 m³ inom 8 m från målmarkeringen.");
    if(Campaign.NeedsDrive(I))
        Rules+=I==2?TEXT(" Provkör norrut med minst 6 m³ i A30G eller FMX."):
            TEXT(" Kör hela sträckan norrut med A30G eller FMX.");
    return Rules;
}

FVector2D AMudOperator::CampaignTarget(int32 I) const
{
    if(I==6)
    {
        if(Campaign.Repair!=INDEX_NONE)return Campaign.Reports[Campaign.Repair].Problem;
        const auto& Trip=Terrain->Delivery;
        if(Trip.AtDestination()||Campaign.Chapter>6)return ValleyRoute::Site(5).Center;
        return Trip.NextGate();
    }
    const auto& R=Campaign.Reports[I];
    if(!R.Ready)return R.Problem;
    if(Campaign.NeedsDrive(I)&&!Campaign.Passed[I])return Campaign.NextTrialPoint(I);
    return ValleyRoute::Site(I).Center;
}

FString AMudOperator::CampaignReading(int32 I) const
{
    if(I==6)
    {
        if(Campaign.Chapter>6) return TEXT("Leveransen är klar. Fortsätt arbeta fritt i dalen.");
        if(Campaign.Chapter<6)return TEXT("FMX   /   6 m³ grus från startdepån");
        if(Campaign.Repair!=INDEX_NONE)
            return (Campaign.Repair==6?FString(TEXT("Mellansträcka")):MudBrief(Campaign.Repair).Title)+TEXT("   /   ")+Campaign.Reports[Campaign.Repair].Reading;
        const auto& Trip=Terrain->Delivery;
        return FString::Printf(TEXT("Depågrus %.1f m³     Lossat %.1f / 6 m³"),Trip.LoadedM3(),Trip.DeliveredM3());
    }
    if(!Campaign.Reports[I].Ready)return Campaign.Reports[I].Reading;
    if(Campaign.NeedsDrive(I)&&!Campaign.Passed[I])
        return FString::Printf(TEXT("Profil godkänd    •    Provkörning %d/3"),Campaign.BestGate(I));
    return TEXT("Arbetsområdet är godkänt");
}

FString AMudOperator::CampaignHint(int32 I) const
{
    if(I>Campaign.Chapter)return TEXT("Slutför ")+MudBrief(I-1).Title+TEXT(" först.");
    if(I==6)
    {
        if(Campaign.Chapter>6)return TEXT("Dalen är öppen. Välj ett område för tillsyn med O.");
        if(Campaign.Repair!=INDEX_NONE)return TEXT("Reparera   /   ")+Campaign.Reports[Campaign.Repair].Hint;
        const auto& Trip=Terrain->Delivery;
        if(Trip.Complete())return TEXT("Kontrollerar transportleden.");
        if(Trip.NeedsRetry())return TEXT("Töm flaket och hämta ett nytt lass vid startdepån.");
        if(Trip.AtDestination())return TEXT("Ställ flakets bakkant i lossningszonen. Tippa med I.");
        if(Trip.EnRoute()||Trip.LoadedM3()>=FMudCampaign::Payload)return TEXT("Följ leden med FMX till nästa markering.");
        if(Active!=3)return TEXT("Välj FMX med Tab och återvänd till depån.");
        if(Fleet[3]->Cargo.Volume()>17.9 && Trip.LoadedM3()<6.)return TEXT("Töm tidigare last innan du hämtar grus.");
        return TEXT("Stanna inom 16 m från depåmärket. R lastar 6,5 m³ grus.");
    }
    const auto& R=Campaign.Reports[I];
    if(!R.Ready)
    {
        if(I==0 && Active==0 && !Fleet[0]->bTool && FVector2D::Distance(GetPosition(),ValleyRoute::Site(0).Entry)<4.)
            return TEXT("Sänk bladet med V. Kör rakt mot svackan med W.");
        return R.Hint;
    }
    if(Campaign.NeedsDrive(I)&&!Campaign.Passed[I])
    {
        if(I==2 && ((Active!=2&&Active!=3)||GetMachine()->Cargo.Volume()<6.))
            return TEXT("Lasta minst 6 m³ vid grushögen med R. Använd A30G eller FMX.");
        return Campaign.BestGate(I)==0?TEXT("Kör A30G eller FMX till infarten från söder."):TEXT("Fortsätt norrut genom markeringarna.");
    }
    if(I<Campaign.Chapter) return TEXT("Klart. Öppna O för att följa nästa uppdrag.");
    return TEXT("Kontrollerar arbetsområdet.");
}
