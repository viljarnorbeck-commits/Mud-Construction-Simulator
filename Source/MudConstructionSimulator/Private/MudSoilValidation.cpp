#include "SoilValidation.h"
#include "MudTerrain.h"
#include "MudMachine.h"
#include "HAL/PlatformTime.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

using namespace Earthwork;

bool RunSoilValidation(AMudTerrain& Terrain, const TArray<AMudMachine*>& Fleet)
{
    if (!Terrain.IsSoilLab() || Fleet.Num() != 5) return false;
    const auto Original = Terrain.SaveTerrain();
    const auto Reset = [&]()
    {
        const bool Restored = Terrain.RestoreTerrain(Original);
        for (int32 I = 0; I < Fleet.Num(); ++I)
        {
            Fleet[I]->StopWork(); Fleet[I]->Cargo = {};
            Fleet[I]->Position = FVector2D(140, 730 + I * 8);
            Fleet[I]->Heading = 0; Fleet[I]->BladeYaw = 0;
            Fleet[I]->RolledSide = 0;
            Fleet[I]->UpdatePose(Terrain);
        }
        return Restored;
    };
    const auto Balance = [&]()
    {
        double Mass = Terrain.MaterialBalance();
        for (auto* Machine : Fleet) Mass += Machine->Cargo.Mass();
        return Mass;
    };
    const auto Settle = [&]()
    {
        Terrain.SettlePours();
        int32 Steps = 0;
        while (Terrain.ActiveSoilCells() && Steps++ < 12000) Terrain.AdvanceSoil(1.0 / 60);
        return Terrain.ActiveSoilCells() == 0;
    };
    bool Passed = true;
    double MaximumError = 0;
    constexpr double AbsoluteToleranceT = 1.e-6, RelativeTolerance = 1.e-8;
    double MaxTypeErrorT = 0, MaxTypeRelative = 0;
    const auto Audit = [&](const Load& Introduced)
    {
        auto Actual = Terrain.MaterialDeltas();
        for (auto* Machine : Fleet) Actual.Receive(Machine->Cargo);
        for (size_t M = 0; M < MaterialCount; ++M)
        {
            const double ErrorT = FMath::Abs(Actual.Volumes[M] - Introduced.Volumes[M]) * TonnesPerM3[M];
            MaxTypeErrorT = FMath::Max(MaxTypeErrorT, ErrorT);
            // A material with zero net input only has an absolute error.
            if (Introduced.Volumes[M] > 0)
                MaxTypeRelative = FMath::Max(MaxTypeRelative, ErrorT / (Introduced.Volumes[M] * TonnesPerM3[M]));
        }
        return MaxTypeErrorT <= AbsoluteToleranceT && MaxTypeRelative <= RelativeTolerance;
    };
    const double Started = FPlatformTime::Seconds();
    Passed &= Reset();
    Load Mixed, Trace;
    for (size_t M = 0; M < MaterialCount; ++M) Mixed.Add(static_cast<Material>(M), .35 + .1 * M);
    Trace.Add(Material::Clay, .5 * Epsilon);
    const FVector Origin(166, 770, Terrain.Height({166,770}) + 4.);
    Terrain.Pour(Origin, FVector::ForwardVector, .78, Mixed, .36);
    Terrain.Pour(Origin, FVector::RightVector, .78, Trace, .64);
    Mixed.Receive(Trace);
    Terrain.AdvancePours(1./60);
    Passed &= Audit(Mixed);
    const auto Air = Terrain.SaveTerrain();
    Passed &= Air->GetArrayField(TEXT("fallingLoads")).Num() == 2 && Terrain.RestoreTerrain(Air)
        && Terrain.SaveTerrain()->GetArrayField(TEXT("fallingLoads")).Num() == 2 && Audit(Mixed);
    Passed &= Settle() && Audit(Mixed);
    for (const double Angle : {-25.0, 0.0, 25.0})
    {
        Passed &= Reset();
        Load Sand; Sand.Add(Material::Sand, 24);
        Terrain.Deposit(FVector2D(210, 760), 2.0, Sand);
        Passed &= Settle();
        const double Expected = Sand.Mass();
        auto* Dozer = Fleet[0];
        Dozer->Position = FVector2D(200, 760);
        Dozer->BladeYaw = Angle;
        Dozer->bGrade = false;
        Dozer->UpdatePose(Terrain);
        Dozer->ToggleTool();
        double PeakLoad = 0;
        for (int32 I = 0; I < 420; ++I)
        {
            Dozer->Drive(1.0 / 60, 0.7, 0, false, Terrain, Fleet);
            Dozer->Work(1.0 / 60, 0, 0, Terrain, Fleet);
            Terrain.AdvanceSoil(1.0 / 60);
            PeakLoad = FMath::Max(PeakLoad, Dozer->Cargo.Volume());
            MaximumError = FMath::Max(MaximumError, FMath::Abs(Balance() - Expected));
        }
        const bool Pushed = PeakLoad > 0.25 && Dozer->Position.X > 201;
        Dozer->Halt();
        for (int32 I = 0; I < 180; ++I)
        {
            Dozer->Work(1.0 / 60, 1, 0, Terrain, Fleet);
            Terrain.AdvanceSoil(1.0 / 60);
        }
        const bool Dropped = Dozer->Cargo.Volume() < 0.001;
        Passed &= Settle() && Pushed && Dropped;
        Passed &= Audit(Sand);

        double Highest = -BIG_NUMBER;
        FVector2D Pile;
        for (int32 Y = 754; Y <= 766; ++Y)
            for (int32 X = 200; X <= 225; ++X)
            {
                const double Z = Terrain.Height(FVector2D(X,Y));
                if (Z > Highest) { Highest = Z; Pile = FVector2D(X,Y); }
            }
        auto* Loader = Fleet[4];
        Dozer->Position = FVector2D(145,740); Dozer->UpdatePose(Terrain);
        // Start clear of the face. Placing the teeth below the ground and
        // then lifting them made the setup itself excavate a bucketful.
        Loader->Position = Pile - FVector2D(8.15,0);
        Loader->Boom = -4; Loader->Curl = -12;
        Loader->UpdatePose(Terrain);
        const FVector2D IntakeStart=Loader->Position;
        for (int32 I = 0; I < 210; ++I)
        {
            Loader->Work(1./60, I < 180 ? -.45 : 0., 0, Terrain, Fleet);
            Terrain.AdvanceSoil(1./60);
        }
        const double StationaryLoad = Loader->Cargo.Volume();
        const FVector Lowered = Loader->ToolPoint();
        const double ContactGap = Lowered.Z - Terrain.Height({Lowered.X, Lowered.Y});
        Passed &= StationaryLoad < Epsilon && ContactGap < .15;
        for (int32 I = 0; I < 300 && Loader->Cargo.Volume() < 0.5; ++I)
        {
            Loader->Drive(1.0 / 60, 0.5, 0, false, Terrain, Fleet);
            const FVector P=Loader->ToolPoint();
            const double Lift=Terrain.Height({P.X,P.Y})-P.Z>.35?.2:0.;
            Loader->Work(1.0 / 60, Lift, 0, Terrain, Fleet);
            Terrain.AdvanceSoil(1.0 / 60);
        }
        const double Scooped = Loader->Cargo.Volume();
        const double Advance = Loader->Position.X - IntakeStart.X;
        Passed &= Advance > .15;
        UE_LOG(LogTemp, Display, TEXT("Soil loader entry %.0f: lowered gap %.4f m, stationary volume %.9g m3, forward %.3f m"),
            Angle, ContactGap, StationaryLoad, Advance);
        Passed &= Audit(Sand);
        const FVector IntakeLip=Loader->ToolPoint();
        UE_LOG(LogTemp,Display,TEXT("Soil intake %.0f: pile %s, start %s, end %s, lip %.3f vs ground %.3f, boom %.1f curl %.1f speed %.2f roll %d, %s"),
            Angle,*Pile.ToString(),*IntakeStart.ToString(),*Loader->Position.ToString(),IntakeLip.Z,
            Terrain.Height({IntakeLip.X,IntakeLip.Y}),Loader->Boom,Loader->Curl,Loader->Speed,Loader->RolledSide,*Loader->ToolDescription());
        Loader->Halt();
        for (int32 I = 0; I < 150; ++I)
        {
            Loader->Work(1.0 / 60, 1, -0.5, Terrain, Fleet);
            Terrain.AdvanceSoil(1.0 / 60);
        }
        const FVector2D From = Loader->Position;
        // Back out from the intake pile before tipping at a clear drop point.
        for (int32 I = 0; I < 240; ++I)
        {
            Loader->Drive(1.0 / 60, -0.6, 0, false, Terrain, Fleet);
            Loader->Work(1.0 / 60, 0, 0, Terrain, Fleet);
            Terrain.AdvanceSoil(1.0 / 60);
        }
        Loader->Halt();
        const FVector TipPosition = Loader->ToolPoint();
        const FVector2D TipCell(FMath::RoundToDouble(TipPosition.X), FMath::RoundToDouble(TipPosition.Y));
        TArray<double> BeforeTip;
        for (int32 X = -4; X <= 4; ++X)
            for (int32 Y = -2; Y <= 2; ++Y)
                BeforeTip.Add(Terrain.Height(TipCell + FVector2D(X,Y)));
        for (int32 I = 0; I < 240; ++I)
        {
            Loader->Work(1.0 / 60, 0, 1, Terrain, Fleet);
            Terrain.AdvancePours(1.0 / 60);
            Terrain.AdvanceSoil(1.0 / 60);
        }
        Passed &= Settle();
        const bool Tipped = Loader->Cargo.Volume() < 0.001;
        Passed &= Audit(Sand);
        const double CarriedDistance = FVector2D::Distance(From, Loader->Position);
        // Find the actual landing site after the lip rotates and the load
        // travels through the air. Route a tyre over it, not the truck centre.
        FVector2D NewPile = TipCell;
        int32 Probe = 0;
        double Rise = 0.;
        for (int32 X = -4; X <= 4; ++X)
            for (int32 Y = -2; Y <= 2; ++Y)
            {
                const FVector2D Point = TipCell + FVector2D(X,Y);
                const double Delta = Terrain.Height(Point) - BeforeTip[Probe++];
                if (Delta > Rise) { Rise = Delta; NewPile = Point; }
            }
        Passed &= Rise > .01;
        Loader->Position = FVector2D(145,748); Loader->UpdatePose(Terrain);
        auto* Truck = Fleet[3];
        Truck->Position = NewPile - FVector2D(8, 1.045); Truck->Heading = 0;
        Truck->UpdatePose(Terrain);
        const double BeforeDrive = Terrain.Height(NewPile);
        TArray<double> BeforeRuts;
        for (int32 X = -5; X <= 5; ++X)
            for (int32 Y = -2; Y <= 2; ++Y)
                BeforeRuts.Add(Terrain.Height(NewPile + FVector2D(X,Y)));
        const FVector2D TruckStart = Truck->Position;
        for (int32 I = 0; I < 360; ++I)
        {
            Truck->Drive(1.0 / 60, 0.5, 0, false, Terrain, Fleet);
            Terrain.AdvanceSoil(1.0 / 60);
        }
        Truck->Halt();
        Passed &= Settle();
        const bool Driven = FVector2D::Distance(TruckStart, Truck->Position) > 1;
        double RutChange = 0;
        int32 SampleIndex = 0;
        for (int32 X = -5; X <= 5; ++X)
            for (int32 Y = -2; Y <= 2; ++Y)
                RutChange = FMath::Max(RutChange, FMath::Abs(Terrain.Height(NewPile + FVector2D(X,Y)) - BeforeRuts[SampleIndex++]));
        UE_LOG(LogTemp, Display, TEXT("Soil acceptance truck: travel %.2f m, deposited height %.5f m, tyre change %.5f m"),
            FVector2D::Distance(TruckStart, Truck->Position), Rise, Terrain.Height(NewPile) - BeforeDrive);
        MaximumError = FMath::Max(MaximumError, FMath::Abs(Balance() - Expected));
        const auto Saved = Terrain.SaveTerrain();
        struct FSample { FVector2D Position; double Height; Material Type; };
        TArray<FSample> Samples;
        for (const auto& Value : Saved->GetArrayField(TEXT("edits")))
        {
            const int32 Cell = Value->AsObject()->GetIntegerField(TEXT("cell"));
            const int32 Side = Terrain.GetWorldSize() + 1;
            const FVector2D Position(Cell % Side, Cell / Side);
            Samples.Add({Position, Terrain.Height(Position), Terrain.Surface(Position)});
        }
        const double SavedHeight = Terrain.Height(Pile), SavedMass = Balance();
        FString Json, ReadBack;
        const FString SavePath = FPaths::ProjectSavedDir() / TEXT("SoilValidation.json");
        const bool Written = FJsonSerializer::Serialize(Saved, TJsonWriterFactory<>::Create(&Json)) &&
            FFileHelper::SaveStringToFile(Json, *SavePath) && FFileHelper::LoadFileToString(ReadBack, *SavePath);
        TSharedPtr<FJsonObject> Reloaded;
        const bool Parsed = Written && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ReadBack), Reloaded);
        Load Extra; Extra.Add(Material::Clay, 1);
        Terrain.Deposit(Pile, 1, Extra);
        const bool Restored = Parsed && Terrain.RestoreTerrain(Reloaded) &&
            FMath::Abs(Terrain.Height(Pile) - SavedHeight) < 0.00001 && FMath::Abs(Balance() - SavedMass) < 0.00001;
        bool CellsRestored = Restored;
        for (const auto& Sample : Samples)
            CellsRestored &= FMath::Abs(Terrain.Height(Sample.Position) - Sample.Height) < 0.00001 &&
                Terrain.Surface(Sample.Position) == Sample.Type;
        Passed &= Settle();
        MaximumError = FMath::Max(MaximumError, FMath::Abs(Balance() - Expected));
        Passed &= Pushed && Dropped && Scooped > 0.2 && CarriedDistance > 1 && Tipped && Driven &&
            RutChange > 0.00001 && CellsRestored;
        Passed &= Audit(Sand);
        UE_LOG(LogTemp, Display, TEXT("Soil acceptance angle %.0f: push %.3f m3 (%d), drop %d, loader %.3f m3, transport %.2f m, tip %d, restore %d"),
            Angle, PeakLoad, Pushed, Dropped, Scooped, CarriedDistance, Tipped, Restored);
    }
    Passed &= MaximumError <= AbsoluteToleranceT;
    UE_LOG(LogTemp, Display, TEXT("Soil mass per material: maximum absolute %.12g t, relative %.12g (limits %.2g t / %.2g)"),
        MaxTypeErrorT, MaxTypeRelative, AbsoluteToleranceT, RelativeTolerance);
    UE_LOG(LogTemp, Display, TEXT("Soil acceptance: %s, maximum mass error %.9f t, elapsed %.2f s"),
        Passed ? TEXT("passed") : TEXT("failed"), MaximumError, FPlatformTime::Seconds() - Started);
    Reset();
    return Passed;
}
