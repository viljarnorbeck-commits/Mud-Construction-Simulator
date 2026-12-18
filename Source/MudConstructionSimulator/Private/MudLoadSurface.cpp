#include "MudMachine.h"
#include "LoaderRig.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr int32 NX=33, NY=25;
constexpr int32 N=NX*NY;
}

// The same grid the player sees is the catch surface for the next swept packet.
double AMudMachine::BedHeightAt(FVector Local) const
{
    const auto* Section=Payload->GetProcMeshSection(0);
    if(!Section || Cargo.Volume()<=Earthwork::Epsilon || Section->ProcVertexBuffer.Num()!=N) return 8;
    const auto& P=Section->ProcVertexBuffer;
    const FVector A=P[0].Position, B=P.Last().Position;
    if(Local.X>=A.X || Local.X<=B.X || Local.Y>=A.Y || Local.Y<=B.Y) return 8;
    const double X=(Local.X-A.X)/(B.X-A.X)*(NX-1), Y=(Local.Y-A.Y)/(B.Y-A.Y)*(NY-1);
    const int32 I=FMath::Min(int32(X),NX-2), J=FMath::Min(int32(Y),NY-2);
    // Match the exact diagonal used in the index buffer, including the ridge.
    const int32 K=I*NY+J;
    const double U=X-I,V=Y-J;
    if(U+V<=1.)
        return P[K].Position.Z*(1.-U-V)+P[K+NY].Position.Z*U+P[K+1].Position.Z*V;
    return P[K+NY+1].Position.Z*(U+V-1.)+P[K+NY].Position.Z*(1.-V)+P[K+1].Position.Z*(1.-U);
}

void AMudMachine::UpdateLoadSurface(double Fraction)
{
    const bool InBed=TipBed!=nullptr, Loader=Kind==EMudMachine::Loader;
    const double Pitch=InBed?Bed.Angle:(Loader?-Curl:-Curl-20.);
    const double Wet=FMath::Max(CargoWet,
        CargoVisual==Earthwork::Material::Clay?.64:.0);
    if(FMath::Abs(RenderedCargo.Volume()-Cargo.Volume())<1.e-6 && RenderedWet>=0 &&
       FMath::Abs(RenderedPitch-Pitch)<.45 && FMath::Abs(RenderedWet-Wet)<.025) return;
    RenderedCargo=Cargo;
    RenderedPitch=Pitch;
    RenderedWet=Wet;

    // Bucket coordinates run from the back rim to the tooth, perpendicular to the mouth.
    // The dumper and truck use the same ordering, front wall to rear gate.
    TArray<FVector> Wall;
    if(InBed)
    {
        const double Front=Kind==EMudMachine::Truck?TruckBedFrontCm-9:363;
        Wall={{Front,0,8},{Kind==EMudMachine::Truck?11.:0.,0,8}};
    }
    else if(Loader)
        for(const auto P:LoaderRig::BucketProfile) Wall.Emplace(P.X,0,P.Z);
    else
        Wall={{24,0,16},{23,0,-16},{17,0,-40},{1,0,-58},{-27,0,-68},{-75,0,-68},{-104,0,-63}};

    const FVector Start=Wall[0], Along=(Wall.Last()-Start).GetSafeNormal();
    const FVector Across=FVector::RightVector*(Along.X>0?1.:-1.);
    const FVector Up=FVector::CrossProduct(Along,Across);
    const double Length=(Wall.Last()-Start).Size();
    const double Width=InBed?(Kind==EMudMachine::Truck?117.:112.):(Loader?139.:83.);
    const double Reach=FMath::Pow(Fraction,1./3.);
    const double Flow=FMath::SmoothStep(InBed?5.:8.,InBed?27.:35.,Pitch);
    const double Span=FMath::Min(1.,Reach*(InBed?1.55:1.20)+.045);
    const double Middle=InBed?1.-BedImpact.X:.49;
    const double Origin=FMath::Lerp(FMath::Clamp(Middle-Span*.5,0.,1.-Span),1.-Span,Flow);
    const double SideSpan=FMath::Min(1.,Reach*(InBed?1.65:1.30)+.045);
    const double Offset=InBed?FMath::Clamp(-BedImpact.Y,-1.+SideSpan,1.-SideSpan)*(1.-Flow):0.;
    const double DX=Length*Span/(NX-1),DY=2*Width*SideSpan/(NY-1);
    // Keep fine relief in centimetres. Multiplying noise by the entire
    // load height made individual stones grow into spikes on full trucks.
    const double MeanDepth=Cargo.Volume()*1.e6/(Length*Span*Width*2*SideSpan);
    const double Relief=FMath::Min(.08,(1.8+.65*Wet)/FMath::Max(MeanDepth,1.));
    const double Filled=InBed?FMath::SmoothStep(.18,.62,Fraction)*(1.-Flow):0.;
    TArray<FVector> Top,Normals;
    TArray<double> Thickness;
    TArray<FVector2D> UV;
    TArray<FProcMeshTangent> Tangents;
    TArray<FLinearColor> Colors;
    TArray<int32> Indices;
    const bool Create=Payload->GetProcMeshSection(0)==nullptr;
    double Sum=0;
    for(int32 X=0;X<NX;++X)
    {
        const double D=Length*Origin+DX*X;
        double Floor=0;
        for(int32 K=1;K<Wall.Num();++K)
        {
            const double A=(Wall[K-1]-Start)|Along, B=(Wall[K]-Start)|Along;
            if(D<=B+.001 && B>A)
            {
                Floor=(FMath::Lerp(Wall[K-1],Wall[K],(D-A)/(B-A))-Start)|Up;
                break;
            }
        }
        const double U=double(X)/(NX-1);
        // A small cut settles in the bowl. Round the contact line instead of
        // leaving a rectangular patch high up the rear wall.
        const double Round=FMath::Sqrt(FMath::Max(0.,4.*U*(1.-U)));
        const double Breadth=InBed?1.:FMath::Lerp(.24+.63*Fraction,1.,Round);
        const double CenterShift=InBed?0.:.05*(1.-Breadth)*FMath::Sin(U*8.);
        for(int32 Y=0;Y<NY;++Y)
        {
            const double W=Width*(Offset+CenterShift)+(DY*Y-Width*SideSpan)*Breadth;
            const double V=double(Y)/(NY-1);
            const double Rim=FMath::Max(0.,16.*U*(1.-U)*V*(1.-V));
            const double Rounded=FMath::Max(0.,1.-FMath::Square(2*U-1)-FMath::Square(2*V-1));
            const double Edge=FMath::Lerp(Rim,Rounded,InBed?.78:.30);
            const double Texture=FMath::PerlinNoise2D({D*.022,W*.022})+
                .32*FMath::PerlinNoise2D({D*.044,W*.044});
            const double Slope=FMath::Lerp(1.,.23+1.55*U,Flow);
            const double Crown=FMath::Lerp(InBed?.57:.42,.175,FMath::SmoothStep(.24,.94,Fraction));
            const double Loose=FMath::Pow(Edge,Crown+.09*Wet);
            // Once the load spreads to the walls the bed holds a base layer
            // under a long, rounded crest. Keep the rear of the open A30 low.
            const double End=FMath::SmoothStep(0.,.20,FMath::Min(U,1.-U));
            const double Side=FMath::Max(0.,1.-FMath::Square(2.*V-1.));
            const double Base=Kind==EMudMachine::Truck?.40:.32-.13*U;
            const double Heaped=Base+(1.-Base)*End*FMath::Pow(Side,.56);
            const double Weight=FMath::Lerp(Loose,Heaped,Filled)*Slope*(1.+Texture*Relief)*
                (InBed?1.:.65-Floor/100.);
            Top.Add(Start+Along*D+Across*W+Up*(Floor+(InBed?0.:1.3)));
            Thickness.Add(Weight);
            if(X && Y)
            {
                const int32 I=X*NY+Y,J=I-NY;
                const double PreviousWidth=(Top[J]-Top[J-1])|Across;
                const double CurrentWidth=(Top[I]-Top[I-1])|Across;
                Sum+=PreviousWidth*(Thickness[J-1]+Thickness[J]+Thickness[I-1])+
                     CurrentWidth*(Thickness[I-1]+Thickness[J]+Thickness[I]);
            }
            UV.Emplace(D*.01,W*.01);
            Colors.Emplace(Wet,0,0,1);
        }
    }
    // Integrate the linear thickness on the two actual triangles in each
    // trapezoid. DX * width / 2 times mean thickness, in cubic centimetres.
    const double Scale=Cargo.Volume()*6.e6/(Sum*DX);
    for(int32 I=0;I<N;++I) { Thickness[I]*=Scale; Top[I]+=Up*Thickness[I]; }
    for(int32 I=0;I<N;++I)
    {
        const int32 X=I/NY,Y=I%NY;
        const FVector A=Top[X==NX-1?I:I+NY]-Top[X?I-NY:I];
        const FVector B=Top[Y==NY-1?I:I+1]-Top[Y?I-1:I];
        Normals.Add((A^B).GetSafeNormal());
        Tangents.Emplace(A.GetSafeNormal(),false);
        if(Create && X && Y) Indices.Append({I-NY-1,I-NY,I-1,I-1,I-NY,I});
    }
    if(Create) Payload->CreateMeshSection_LinearColor(0,Top,Indices,Normals,UV,Colors,Tangents,false,false);
    else Payload->UpdateMeshSection_LinearColor(0,Top,Normals,UV,Colors,Tangents,false);
    UpdateCargoGrains(*Payload,Fraction,Top,Thickness,NY,NX);
}
