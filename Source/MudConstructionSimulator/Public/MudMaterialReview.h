#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MudMaterialReview.generated.h"
class AMudTerrain;
class AMudMachine;
class UCameraComponent;

UCLASS()
class AMudMaterialReview : public AActor
{
    GENERATED_BODY()
public:
    AMudMaterialReview();
    void Initialize(AMudTerrain& Ground,const TArray<AMudMachine*>& Machines);
    void Tick(float Dt) override;
private:
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<AMudTerrain> Terrain;
    UPROPERTY() TArray<AMudMachine*> Fleet;
    FVector2D Center;
    FString Folder;
    int32 Frame=0;
    bool bDozerReview=false;
    bool bTerrainReview=false;
    bool bVisualReview=false;
    bool bGroundReview=false;
    bool bFleetReview=false, bFleetFilm=false;
    void ReviewFleet();
    void ReviewWork();
    bool bWorkReview=false;
    double ReceivedVolume=0, GradedVolume=0, TravelLoaded=0;
    FVector2D DumpSite;
    void ReviewFinish();
    bool bFinishReview=false;
    double DryDust=0;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> ShadePanel;
    void CheckFleetRig(AMudMachine* M);
    void ReviewTransfer(int32 ReceiverIndex, int32 Local);
    bool bEnvironmentReview=false;
    bool bEnvironmentPassed=true;
    int32 ReviewTree=INDEX_NONE,ReviewPlant=INDEX_NONE;
    void ReviewEnvironment();
    void ReviewGround();
    void ReviewVisuals();
    bool bSoftSoilReview=false;
    bool SoftSoilPassed=true;
    double SoilMass=0,SoilInitialHeight=0,DozerPeak=0,LoaderPeak=0,SoilMassError=0;
    void ReviewSoftSoil();
    int32 TerrainStage=-1;
    FVector2D DriveStart;
    FString TerrainDriveLog;
    void ReviewTerrain();
    TArray<double> Timings;
    TArray<double> WorkTimings;
    void View(FVector Location,FVector Target);
};
