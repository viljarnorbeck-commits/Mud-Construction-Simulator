#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/HUD.h"
#include "Misc/Optional.h"
#include "MachineMotion.h"
#include "WorkerGait.h"
#include "MudCampaign.h"
#include "MudGameMode.generated.h"

class AMudTerrain;
class AMudMachine;
class UMudAudio;
class UCameraComponent;
class USkeletalMeshComponent;
class UPoseableMeshComponent;
UCLASS()
class AMudGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AMudGameMode();
};

UCLASS()
class AMudOperator : public APawn
{
    GENERATED_BODY()
public:
    AMudOperator();
    void BeginPlay() override;
    void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    void Tick(float DeltaSeconds) override;
    void SetupPlayerInputComponent(UInputComponent* Input) override;
    AMudTerrain* GetTerrain() const { return Terrain; }
    AMudMachine* GetMachine() const;
    const TArray<AMudMachine*>& GetFleet() const { return Fleet; }
    FVector2D GetPosition() const;
    FString MissionText() const;
    FString SurveyText() const;
    FString StatusText() const;
    bool IsCabView() const { return bCab; }
    bool IsPauseMenuOpen() const { return bPauseMenuOpen; }
    bool IsCampaignMenuOpen() const { return CampaignMenu.IsValid(); }
    bool HasCampaign() const { return bCampaign; }
    bool CampaignNeedsRepair(int32 I) const { return I>=0 && I<Campaign.Chapter && I<FMudCampaign::Final && !Campaign.Reports[I].Ready; }
    int32 CampaignChapter() const { return Campaign.Chapter; }
    int32 CampaignTracked() const { return Campaign.Tracked; }
    bool CampaignMarkers() const { return Campaign.Markers; }
    FString CampaignHint(int32 Index) const;
    FString CampaignReading(int32 Index) const;
    FString CampaignRequirements(int32 Index) const;
    FVector2D CampaignTarget(int32 Index) const;
    void TrackMission(int32 Index);
    void ToggleCampaignMarkers() { if (bCampaign) Campaign.Markers=!Campaign.Markers; }
    void NewCampaign();
    static FBox2D PauseButtonBounds(FVector2D ScreenSize, int32 Button);
    float FrameSeconds = 0;
    bool bShowMap = false;
    bool bContactDebug = false;
    void ToggleContactDebug() { bContactDebug=!bContactDebug; }
    bool bShowHelp = true;
private:
    friend class AMudHUD;
    bool bCampaign=false;
    FMudCampaign Campaign;
    TSharedPtr<class SWidget> CampaignMenu;
    void ToggleCampaignMenu();
    void CloseCampaignMenu();
    void UpdateCampaign(double Dt);
    void EnableDelivery();
    bool VerifyCampaign();
    void BeginJournalValidation();
#if WITH_EDITOR
    int32 TourStage=INDEX_NONE, TourFrame=0, TourRoute=0, TourLastShot=INDEX_NONE;
    void CampaignTourInput();
#endif
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> FootAvatar;
    UPoseableMeshComponent* DriverAvatar = nullptr;
    UPROPERTY() TObjectPtr<UMudAudio> Audio;
    UPROPERTY() TObjectPtr<AMudTerrain> Terrain;
    UPROPERTY() TArray<AMudMachine*> Fleet;
    FVector2D OnFoot;
    FVector2D FootVelocity = FVector2D::ZeroVector;
    double FootHeight = 0;
    double FootFacing = 0;
    double FootVerticalSpeed = 0;
    double FootAirTime = 0;
    double FootLanding = 0;
    double FootJumpBuffer = 0;
    double FootDistance = 3.7;
    double FootCameraHeight = 0;
    double FootCameraBoom = 3.7;
    double FootPadForward = 0;
    double FootAvatarGroundOffset = 0;
    double FootAnimationSpeed = 0;
    WorkerGait::Cycle FootGait;
    bool bFootGrounded = true;
    bool bSprint = false;
    int32 Active = 1;
    double LookYaw = -55;
    double LookPitch = -27;
    double CabYaw = 0;
    double CabPitch = -15;
    FIntPoint WindowedSize = FIntPoint::ZeroValue;
    double Distance = 12;
    double CameraRise = 0;
    bool bCameraCut = true;
    void ResetMachineView();
    void ResetCabView();
    static constexpr int32 LightingPassFrames=104;
    FString LightingFolder;
    int32 LightingFrame = 0;
    bool bReviewDigStarted = false;
    void ReviewLighting();
    void CaptureLighting();
    double Throttle = 0;
    double Steering = 0;
    double HydraulicA = 0;
    double HydraulicB = 0;
    double HydraulicKeyA = 0;
    double HydraulicKeyB = 0;
    MachineMotion::DirectionalTap VerticalTap;
    MachineMotion::DirectionalTap HorizontalTap;
    MachineMotion::HydraulicInput MouseHydraulics;
    double PadHydraulicA = 0;
    double PadHydraulicB = 0;
    bool bPadHydraulics = false;
    bool bPadSecondHydraulics = false;
    bool bCab = false;
    bool bBrake = false;
    bool bDelivery = false;
    bool bFinished = false;
    bool bCruise = false;
    double Cruise = 0.5;
    bool bDepotLoad = false;
    double MessageTime = 0;
    FString Message;
    bool bInitializeFailed = false;
    bool bProtectSave = false;
    double NextAutosave = 0;
    void BeginSurvey();
    void SurveyInput();
    void SurveySample(double TileMs);
    TSharedPtr<class FValleyViewProbe,ESPMode::ThreadSafe> SurveyView;
    FString SurveyDir, SurveyCsv;
    double SurveyRam=0., SurveyNextMemory=0.;
    TArray<FString> SurveyViews;
    double SurveyLast=0, SurveyStart=0, SurveySeconds=0;
    int32 SurveyStage=-1, SurveyFrame=0, SurveyPasses=1;
    bool bSurveyAtlas=false, bSurveyRestored=false;
    double BenchmarkStart = 0;
    double BenchmarkLast = 0;
    TArray<double> BenchmarkFrames;
    TArray<double> BenchmarkSoilTimes;
    TArray<int32> BenchmarkActiveCells;
    bool bPauseMenuOpen = false;
    void TogglePauseMenu();
    void ClosePauseMenu();
    void ClickPauseMenu();
    MachineMotion::StepClock Clock;
    void Step(double Dt, const MachineMotion::Controls& Controls);
    bool VerifyMachineDynamics();
    void UpdateCamera(float Dt = 0);
    void InitializeFootAvatar();
    void ResetFootMotion(double Facing);
    void StepOnFoot(double Dt);
    void UpdateFootView(double Dt);
    bool CanOccupyFoot(FVector2D Point, double Height, double Radius);
    TOptional<FVector2D> ExitPosition(const AMudMachine& Machine);
    void UpdateBenchmark();
    void SetThrottle(float Value) { Throttle = FMath::Clamp(Value, -1.f, 1.f); }
    void SetSteering(float Value) { Steering = FMath::Clamp(Value, -1.f, 1.f); }
    void SetHydraulicA(float Value) { HydraulicA = Value; }
    void SetHydraulicB(float Value) { HydraulicB = Value; }
    void SetHydraulicKeyA(float Value) { HydraulicKeyA = Value; }
    void SetHydraulicKeyB(float Value) { HydraulicKeyB = Value; }
    void ToolUpTap() { VerticalTap.Press(true); }
    void ToolDownTap() { VerticalTap.Press(false); }
    void ToolRightTap() { HorizontalTap.Press(true); }
    void ToolLeftTap() { HorizontalTap.Press(false); }
    void MoveMouseX(float Value);
    void MoveMouseY(float Value);
    bool ApplyMouseDrag(double X, double Y);
    void MovePadX(float Value);
    void MovePadY(float Value);
    void PanView(double Yaw, double Pitch);
    void Zoom(float Value);
    void EnterExit();
    void SwapVehicle();
    void SwitchCamera();
    void ToggleWorkLights();
    void SwitchMap();
    void SwitchHelp();
    void PadHydraulicsOn() { bPadHydraulics = true; }
    void PadHydraulicsOff() { bPadHydraulics = false; }
    void PadSecondHydraulicsOn();
    void PadSecondHydraulicsOff() { bPadSecondHydraulics = false; }
    bool IsPadHydraulicsActive() const;
    void BrakeOn();
    void BrakeOff() { bBrake = false; }
    void SprintOn() { bSprint = true; }
    void SprintOff() { bSprint = false; }
    void SetFootPadForward(float Value) { FootPadForward = Value; }
    void CruiseToggle() { bCruise = !bCruise; }
    void CruiseUp() { Cruise = FMath::Min(1.0, Cruise + 0.1); }
    void CruiseDown() { Cruise = FMath::Max(0.1, Cruise - 0.1); }
    void WorkTool();
    void ChangeGroup();
    void Unload();
    void Recover();
    void Service();
    void Save();
    void Load();
    bool VerifyBuiltCrossing();
    bool WriteProgress() const;
    bool RestoreProgress();
    void PerformanceMode();
    void QualityMode();
    void BalancedMode();
    void ApplyGraphicsPreset(int32 Level);
    void ToggleFullscreen();
    void Quit();
    void Notify(const FString& Text);
    void UpdateDriverAvatar(const AMudMachine* Machine);
};
UCLASS()
class AMudHUD : public AHUD
{
    GENERATED_BODY()
public:
    void DrawHUD() override;
    void DrawCampaign(const AMudOperator& Player);
};
