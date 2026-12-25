#pragma once
#include "CoreMinimal.h"
#include "MudCampaignTerrain.h"

struct FMudBrief
{
    FString Id, Title, Speaker, Intro, Task, Closing;
};
const FMudBrief& MudBrief(int32 Index);

struct FMudCampaign
{
    static constexpr int32 Final = 6;
    static constexpr double Payload = 6.;
    int32 Chapter = 0, Tracked = 0;
    bool Markers = true;
    bool Unloading = false;
    struct FTrial
    {
        int32 Gate = 0;
        double Distance = 0;
    };
    FTrial Trials[2][6]{};
    bool Passed[6]{};
    ValleyRoute::FSurvey Reports[7];
    uint32 SeenRevision[7]{};
    double Resurvey=0.;
    double Refresh = 0, BannerTime = 0;
    FString Banner;
    int32 Repair = INDEX_NONE;
    TArray<FVector2D> Route;
    bool NeedsDrive(int32 I) const { return I>=1 && I<=4; }
    bool Built(int32 I) const { return Reports[I].Ready && (!NeedsDrive(I)||Passed[I]); }
    int32 BestGate(int32 I) const { return FMath::Max(Trials[0][I].Gate,Trials[1][I].Gate); }
    FVector2D NextTrialPoint(int32 I) const;
    void Inspect(class AMudTerrain& Terrain,bool All);
    void RecordDrive(AMudTerrain& Terrain,int32 Slot,FVector2D From,FVector2D To,double PayloadM3,bool Upright,double Dt);
    TSharedPtr<class FJsonObject> Save() const;
    bool Read(const FJsonObject& Source);
};
