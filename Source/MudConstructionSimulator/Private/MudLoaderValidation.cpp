#include "LoaderValidation.h"
#include "LoaderRig.h"
#include "MudTerrain.h"
#include "MudMachine.h"
#include "ProceduralMeshComponent.h"
#include "Dom/JsonObject.h"

// Runs the production Work/Drive/pour solver in the ordinary world, before any user save is loaded.
bool RunLoaderValidation(AMudTerrain& Terrain, const TArray<AMudMachine*>& Fleet, bool KeepTruckLoad)
{
    using namespace Earthwork;
    if (Fleet.Num() != 5) return false;
    constexpr double Dt = 1.0 / 60;
    constexpr double AbsoluteLimit = 1.e-5; // tonnes
    constexpr double RelativeLimit = 1.e-6; // relative to the payload transferred
    const auto Original = Terrain.SaveTerrain();
    const auto XY = [](FVector P) { return FVector2D(P.X, P.Y); };
    const auto Balance = [&]()
    {
        double Mass = Terrain.MaterialBalance();
        for (auto* Machine : Fleet) Mass += Machine->Cargo.Mass();
        return Mass;
    };
    const auto Inventory = [&]()
    {
        Load Total = Terrain.MaterialDeltas();
        for (auto* Machine : Fleet) Total.Receive(Machine->Cargo);
        return Total;
    };
    const auto MassError = [&](const Load& Reference)
    {
        const Load Current = Inventory();
        double Error = 0.;
        for (size_t I = 0; I < MaterialCount; ++I)
            Error += FMath::Abs(Current.Volumes[I] - Reference.Volumes[I]) * TonnesPerM3[I];
        return Error;
    };
    auto* Loader = Fleet[4];
    const FVector2D Start = XY(Terrain.Start);
    FVector2D Center = Start;
    double Best = BIG_NUMBER;
    // Find a dry, unobstructed patch without replacing the world's terrain or physics.
    for (int32 X = -40; X <= 40; X += 8)
        for (int32 Y = -40; Y <= 40; Y += 8)
        {
            const FVector2D Candidate = Start + FVector2D(X,Y);
            if (Candidate.X < 30 || Candidate.Y < 30 || Candidate.X > Terrain.GetWorldSize()-30 ||
                Candidate.Y > Terrain.GetWorldSize()-30) continue;
            double Low = BIG_NUMBER, High = -BIG_NUMBER;
            bool Clear = true;
            for (int32 I = -10; I <= 10; I += 2)
                for (int32 J = -4; J <= 14; J += 2)
                {
                    const auto P = Candidate + FVector2D(I,J);
                    Low = FMath::Min(Low, Terrain.Height(P)); High = FMath::Max(High, Terrain.Height(P));
                    Clear &= Terrain.WaterDepth(P) < 0.03 && !Terrain.HitsTree(P, 1.5, false);
                }
            if (Clear && High - Low < Best) { Best = High - Low; Center = Candidate; }
        }
    bool Passed = Best < 1.0;
    double MaximumError = 0;
    if (!KeepTruckLoad)
    {
        // E. Lower into contact, wait, then pull and curl via the real
        // hydraulic cycle, all with the chassis at precisely the same spot.
        auto* Digger = Fleet[1];
        Digger->StopWork();
        Digger->Position = Center;
        Digger->Heading = Digger->BucketTilt = Digger->Swing = 0;
        Digger->Boom = 15; Digger->Stick = -14; Digger->Curl = -73;
        Digger->bOtherGroup = false;
        Digger->UpdatePose(Terrain);
        const Load Initial = Inventory();
        for (int32 I = 0; I < 180; ++I) Digger->Work(Dt, I < 120 ? -1. : 0., 0, Terrain, Fleet);
        const bool ContactOnly = Digger->bBucketGround && Digger->Cargo.Volume() <= Epsilon;
        Digger->ToggleTool();
        for (int32 I = 0; I < 390; ++I)
        {
            Digger->Work(Dt, 0, 0, Terrain, Fleet);
            Terrain.AdvanceSoil(Dt);
        }
        const double Dig = Digger->Cargo.Volume();
        const double Error = MassError(Initial);
        const double Relative = Error / FMath::Max(Epsilon, Digger->Cargo.Mass());
        const bool Stationary = Digger->Position.Equals(Center, Epsilon) && FMath::Abs(Digger->Speed) <= Epsilon;
        Passed &= ContactOnly && Stationary && Dig > .25 && Dig <= Digger->Capacity() + Epsilon &&
            Error < AbsoluteLimit && Relative < RelativeLimit;
        UE_LOG(LogTemp, Display, TEXT("Excavator E: stationary %d, contact only %d, dug %.3f m3, mass error %.9g t (%.9g relative)"),
            Stationary, ContactOnly, Dig, Error, Relative);
    }
    for (const int32 ReceiverIndex : {2,3})
    {
        Passed &= Terrain.RestoreTerrain(Original);
        for (int32 I = 0; I < Fleet.Num(); ++I)
        {
            Fleet[I]->StopWork(); Fleet[I]->Cargo = {};
            Fleet[I]->Position = Center + FVector2D(-25, 12 + I * 8);
            Fleet[I]->Heading = 0; Fleet[I]->RestoreArticulation(0); Fleet[I]->RolledSide = 0;
            Fleet[I]->UpdatePose(Terrain);
        }
        Loader->Position = Center; Loader->Boom = LoaderRig::MinBoom; Loader->Curl = 0;
        Loader->UpdatePose(Terrain);
        Load Pile;
        if (KeepTruckLoad)
        {
            if (Terrain.Piles.Num()<2) return false;
            Pile.Receive(Terrain.DrawFromPile(Terrain.Piles[0],Terrain.Piles[0].Center,5));
            Pile.Receive(Terrain.DrawFromPile(Terrain.Piles[1],Terrain.Piles[1].Center,2));
        }
        else { Pile.Add(Material::Gravel, 5); Pile.Add(Material::Soil, 2); }
        const FVector2D PilePosition = XY(Loader->ToolPoint()) + FVector2D(1.7,0);
        Terrain.Deposit(PilePosition, 1.3, Pile);
        const double Expected = Balance();
        const Load Initial = Inventory();
        auto* Receiver = Fleet[ReceiverIndex];
        bool CheckApproach=false;
        double RimClearance=BIG_NUMBER;
        double CabSetback=BIG_NUMBER;
        const auto MeasureClearance=[&]()
        {
            // Centimetres in the actual tilted receiver frame. Include the outer lip,
            // both cheeks, both lift arms and the nearest edge of the operator enclosure.
            const auto& BedFrame=Receiver->TipBed->GetComponentTransform();
            const bool Truck=ReceiverIndex==3;
            const double Width=Truck?132.:127.;
            RimClearance=FMath::Min(RimClearance,Receiver->LoaderRimClearance(
                Loader->Tool->GetComponentTransform(),Loader->BoomPivot->GetComponentTransform()));
            for(const double Side:{-1.,1.})
            {
                const FVector Corner=Loader->CabView().TransformPosition({90,Side*88,0});
                CabSetback=FMath::Min(CabSetback,FMath::Abs(BedFrame.InverseTransformPosition(Corner).Y)-Width);
            }
        };
        const auto Step = [&](double Throttle, double Lift, double Tilt)
        {
            Loader->Drive(Dt, Throttle, 0, Throttle == 0, Terrain, Fleet);
            Loader->Work(Dt, Lift, Tilt, Terrain, Fleet);
            if(CheckApproach) MeasureClearance();
            Terrain.AdvancePours(Dt); Terrain.AdvanceSoil(Dt);
            MaximumError = FMath::Max(MaximumError, FMath::Abs(Balance() - Expected));
        };
        for (int32 I = 0; I < 600 && Loader->Cargo.Volume() < 1.2; ++I) Step(0.42, 0, 0);
        Loader->Halt();
        // Rolling the lip up and forward through the face can finish a bite
        // even at zero wheel speed. Retention starts once that motion ends.
        const double AtStop = Loader->Cargo.Volume();
        for (int32 I = 0; I < 30; ++I) Step(0, 0, 0);
        const bool Held = FMath::Abs(Loader->Cargo.Volume() - AtStop) < Epsilon;
        for (int32 I = 0; I < 90; ++I) Step(0, 0, -1);
        const double Scooped = Loader->Cargo.Volume();
        const FVector2D BeforeReverse = Loader->Position;
        // Reverse far enough for a clear loading lane. Parking on the source
        // pile puts a rear tyre on the crest and invalidates the transport test.
        constexpr double Approach = 7.4;
        const double Lane = PilePosition.X - 3.6;
        for (int32 I = 0; I < 540 && Loader->Position.X + Approach > Lane; ++I)
            Step(-0.35, 0.7, 0);
        Loader->Halt();
        const double Reversed = FVector2D::Distance(BeforeReverse, Loader->Position);
        for (int32 I = 0; I < 430; ++I) Step(0, 1, -0.3);
        const double Retained = Loader->Cargo.Volume();
        Receiver->Heading = 90; CheckApproach=true;
        Receiver->Position = Loader->Position + FVector2D(Approach,0); Receiver->UpdatePose(Terrain);
        Receiver->Position += Loader->Position + FVector2D(Approach,0) - XY(Receiver->BedLoadPoint());
        Receiver->UpdatePose(Terrain);
        const double TargetX = Receiver->BedLoadPoint().X - 3.9;
        const FVector2D BeforeHaul = Loader->Position;
        for (int32 I = 0; I < 1200 && Loader->Position.X < TargetX; ++I) Step(0.22,0,0);
        Loader->Halt();
        const double Travel = FVector2D::Distance(BeforeHaul, Loader->Position);
        const double BodyGap = Receiver->BedLoadPoint().X - Loader->Position.X;
        for (int32 I = 0; I < 300; ++I) Step(0,0,1);
        Terrain.SettlePours();
        const double Received = Receiver->Cargo.Volume();
        const bool Loaded = Held && AtStop > 0.5 && Scooped >= AtStop - Epsilon &&
            FMath::Abs(Retained - Scooped) < 0.00001 &&
            Received > Retained * 0.98 && Loader->Cargo.Volume() < Epsilon &&
            Reversed > 0.5 && Travel > 2 && BodyGap > 3.65 && BodyGap < 4.15;
        for(int32 I=0;I<110;++I) Step(0,0,-1);
        const auto BeforeWithdrawal=Loader->Position;
        for(int32 I=0;I<110;++I) Step(-.35,0,0);
        Loader->Halt();
        const double Withdrawal=BeforeWithdrawal.X-Loader->Position.X;
        Passed &= Withdrawal>.5 && Loader->Curl>0;
        UE_LOG(LogTemp,Display,TEXT("Loader withdrawal %.2f m, rollback %.1f deg, before curl %.3f m3, held %d"),
            Withdrawal,Loader->Curl,AtStop,Held);
        const Load BeforeDrive = Receiver->Cargo;
        const FVector2D BeforeTransport = Receiver->Position;
        for (int32 I = 0; I < 120; ++I)
        {
            Receiver->Drive(Dt, 0.4, 0, false, Terrain, Fleet);
            Receiver->Work(Dt, 0, 0, Terrain, Fleet);
            Terrain.AdvancePours(Dt); Terrain.AdvanceSoil(Dt);
        }
        Receiver->Halt();
        const double Distance = FVector2D::Distance(BeforeTransport, Receiver->Position);
        bool KeptLoad = true;
        for (int32 M = 0; M < MaterialCount; ++M)
            KeptLoad &= FMath::Abs(BeforeDrive.Volumes[M] - Receiver->Cargo.Volumes[M]) < 0.000001;
        // The crossing regression continues with the material actually caught by the FMX.
        if (KeepTruckLoad && ReceiverIndex == 3)
            return Passed && Loaded && KeptLoad && RimClearance > 0 && RimClearance < BIG_NUMBER &&
                CabSetback > 0 && MaximumError < AbsoluteLimit;
        // F. Follow the material from the actual loader through transport and
        // hydraulic discharge. Count the ground independently of in-flight packets.
        const double BeforeTip = Terrain.MaterialVolumeBalance();
        Receiver->ToggleUnload();
        double PeakPitch = 0.;
        for (int32 I = 0; I < 300; ++I)
        {
            Receiver->Work(Dt, 0, 0, Terrain, Fleet);
            PeakPitch = FMath::Max(PeakPitch, Receiver->Bed.Angle);
            Terrain.AdvancePours(Dt); Terrain.AdvanceSoil(Dt);
            MaximumError = FMath::Max(MaximumError, FMath::Abs(Balance() - Expected));
        }
        const double Deposited = Terrain.MaterialVolumeBalance() - BeforeTip;
        const double Error = MassError(Initial);
        const double Relative = Error / FMath::Max(Epsilon, BeforeDrive.Mass());
        const bool Tipped = PeakPitch > 25. && !Receiver->IsTipping() && Receiver->Cargo.Volume() < Epsilon &&
            FMath::Abs(Deposited - Received) < .00001;
        Passed &= Tipped && Distance > 1. && Error < AbsoluteLimit && Relative < RelativeLimit;
        UE_LOG(LogTemp, Display, TEXT("Loader F %s: carried %.3f m3 for %.2f m, peak %.1f deg, deposited %.3f m3, tip %d, mass error %.9g t (%.9g relative)"),
            Receiver->Name(), Received, Distance, PeakPitch, Deposited, Tipped, Error, Relative);
        // Drive the empty receiver forward again. During one real drive step
        // the front wall crosses a vertically falling packet. Testing both
        // endpoints in the final frame would miss this collision completely.
        for (int32 I = 0; I < 120 && Receiver->Speed < 1.; ++I)
        {
            Receiver->Drive(Dt, .45, 0, false, Terrain, Fleet);
            Receiver->Work(Dt, 0, 0, Terrain, Fleet);
            Terrain.AdvancePours(Dt); Terrain.AdvanceSoil(Dt);
        }
        const FTransform StartFrame = Receiver->TipBed->GetComponentTransform();
        Receiver->Drive(Dt, .35, 0, false, Terrain, Fleet);
        Receiver->Work(Dt, 0, 0, Terrain, Fleet);
        const FTransform EndFrame = Receiver->TipBed->GetComponentTransform();
        const FVector FrontWall(ReceiverIndex == 3 ? AMudMachine::TruckBedFrontCm - 8. : 365., 0., 55.);
        const FVector From = (StartFrame.TransformPosition(FrontWall) + EndFrame.TransformPosition(FrontWall)) / 200.;
        FVector Velocity(0., 0., -1.), To = From + Velocity * Dt;
        Load Probe; Probe.Add(Material::Sand, .02);
        const bool MovingWall = StartFrame.InverseTransformPosition(From * 100.).X > FrontWall.X &&
            EndFrame.InverseTransformPosition(To * 100.).X < FrontWall.X &&
            Receiver->InterceptMaterial(From, To, Velocity, Probe, true, .15, Dt) &&
            FVector::DotProduct(Velocity, EndFrame.GetUnitAxis(EAxis::X)) > 0. &&
            Probe.Volume() == .02 && Receiver->Cargo.Volume() < Epsilon;
        Terrain.AdvancePours(Dt); Terrain.AdvanceSoil(Dt);
        // Save/restore in-flight material using the production terrain schema.
        // The receiver continues to roll under the stream until the sand lands.
        Load Air; Air.Add(Material::Sand, 0.2);
        const FVector Bed = Receiver->BedLoadPoint();
        Terrain.Pour(Bed + FVector(0,0,3), FVector::ZeroVector, 0.6, Air);
        const double WithAir = Balance();
        const auto Saved = Terrain.SaveTerrain();
        Terrain.AdvancePours(0.1);
        const bool Restored = Terrain.RestoreTerrain(Saved) && FMath::Abs(Balance() - WithAir) < 0.00001;
        const FVector2D BeforeCatch = Receiver->Position;
        for (int32 I = 0; I < 80 && Receiver->Cargo.Volume() < .19; ++I)
        {
            Receiver->Drive(Dt, .1, 0, false, Terrain, Fleet);
            Receiver->Work(Dt, 0, 0, Terrain, Fleet);
            Terrain.AdvancePours(Dt); Terrain.AdvanceSoil(Dt);
        }
        const double CatchTravel = FVector2D::Distance(BeforeCatch, Receiver->Position);
        Receiver->Halt();
        const bool AirCaught = FMath::Abs(Receiver->Cargo.Volume() - 0.2) < 0.00001;
        Passed &= MovingWall && CatchTravel > .1 && AirCaught;
        UE_LOG(LogTemp, Display, TEXT("Moving receiver %s: swept wall %d, travel %.3f m, caught %.3f m3"),
            Receiver->Name(), MovingWall, CatchTravel, Receiver->Cargo.Volume());
        Terrain.SettlePours();
        // A full bed keeps its load and routes excess back to the shared terrain solver.
        Receiver->Cargo.Add(Material::Gravel, Receiver->Capacity() - Receiver->Cargo.Volume());
        Receiver->UpdatePose(Terrain);
        const double FullMass = Receiver->Cargo.Mass();
        const double OverflowStart = Terrain.MaterialVolumeBalance();
        Terrain.Pour(Receiver->BedLoadPoint() + FVector(0,0,3), FVector::ZeroVector, 0.6, Air);
        const double OverflowExpected = Balance();
        for (int32 I = 0; I < 240; ++I) Terrain.AdvancePours(Dt);
        const bool Overflow = FMath::Abs(Receiver->Cargo.Mass() - FullMass) < 0.00001 &&
            FMath::Abs(Terrain.MaterialVolumeBalance() - OverflowStart - Air.Volume()) < 0.00001 &&
            FMath::Abs(Balance() - OverflowExpected) < 0.00001;
        UE_LOG(LogTemp, Display, TEXT("Loader %s min rim clearance %.2f cm, cab setback %.2f cm"),Receiver->Name(),RimClearance,CabSetback);
        Passed &= RimClearance>0 && RimClearance<BIG_NUMBER && CabSetback>0;
        Passed &= Loaded && KeptLoad && Restored && AirCaught && Overflow;
        // Exercise the real shipping mesh and collision sampler at high fill,
        // where scaling surface noise by the load depth used to produce spikes.
        for(double Fraction : {.8,1.})
        {
            Receiver->Cargo={};
            Receiver->Cargo.Add(Material::Gravel,Receiver->Capacity()*Fraction);
            Receiver->UpdatePose(Terrain);
            const auto* Mesh=Receiver->Payload->GetProcMeshSection(0);
            if(!Mesh || Mesh->ProcIndexBuffer.IsEmpty()) return false;
            const auto& Vertices=Mesh->ProcVertexBuffer;
            double Drawn=0,ContactError=0,Peak=0,Area=0;
            for(int32 I=0;I<Mesh->ProcIndexBuffer.Num();I+=3)
            {
                const auto Point=[&](int32 J){return Vertices[Mesh->ProcIndexBuffer[I+J]].Position;};
                const FVector A=Point(0),B=Point(1),C=Point(2),Middle=(A+B+C)/3.;
                const double Face=.5*FMath::Abs(((B-A)^(C-A)).Z);
                Area+=Face;
                Drawn+=Face*(Middle.Z-8.)/1.e6;
                Peak=FMath::Max(Peak,FMath::Max3(A.Z,B.Z,C.Z)-8.);
                ContactError=FMath::Max(ContactError,FMath::Abs(Receiver->BedHeightAt(Middle)-Middle.Z));
            }
            const double Crest=Peak*Area/(Receiver->Cargo.Volume()*1.e6);
            Passed &= FMath::Abs(Drawn-Receiver->Cargo.Volume())<.0001 && ContactError<.001 && Crest<1.6;
            UE_LOG(LogTemp,Display,TEXT("Bed %s %.2f m3, contact error %.6f cm, peak/mean %.3f"),
                Receiver->Name(),Drawn,ContactError,Crest);
        }
        UE_LOG(LogTemp, Display, TEXT("Loader %s: scoop %.3f, retain %.3f, reverse %.2f, approach %.2f, gap %.2f, receive %.3f, cycle %d, retain %d, air-save %d/%d, overflow %d"),
            Receiver->Name(), Scooped, Retained, Reversed, Travel, BodyGap, Received, Loaded, KeptLoad, Restored, AirCaught, Overflow);
    }
    Passed &= MaximumError < AbsoluteLimit;
    UE_LOG(LogTemp, Display, TEXT("Loader acceptance: %s, maximum mass error %.9f t, patch variation %.3f m"),
        Passed ? TEXT("passed") : TEXT("failed"), MaximumError, Best);
    return Passed;
}
