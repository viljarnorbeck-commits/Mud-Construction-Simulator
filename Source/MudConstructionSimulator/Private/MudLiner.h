#pragma once
#include "ProceduralMeshComponent.h"

// Each bend contributes one inner and one outer strip, four vertices apiece.
// Share the arc coordinate and tangent frame across bends, never across the
// welded side plates or cutting edge. No changes to the contact profile.
inline void UnwrapBucketLiner(const TArray<FVector>& Positions,TArray<FVector>& Normals,
    TArray<FVector2D>& UVs,TArray<FProcMeshTangent>& Tangents)
{
    check(Positions.Num()%8==0);
    const int32 Sections=Positions.Num()/8;
    for(int32 Side=0;Side<2;++Side)
    {
        const auto Point=[&](int32 Row)
        {
            const FVector P=Positions[4*Side+(Row<Sections?8*Row:8*(Sections-1)+3)];
            return FVector(P.X,0,P.Z);
        };
        double Arc=0;
        for(int32 Row=0;Row<=Sections;++Row)
        {
            const FVector P=Point(Row);
            const FVector Before=P-Point(FMath::Max(0,Row-1));
            const FVector After=Point(FMath::Min(Sections,Row+1))-P;
            Arc+=Before.Size();
            const auto Along=(Before.GetSafeNormal()+After.GetSafeNormal()).GetSafeNormal();
            const auto N=FVector::CrossProduct(Along,FVector::RightVector);
            for(int32 Corner=0;Corner<4;++Corner)
            {
                const int32 Span=Row-(Corner>=2);
                if(Span<0||Span>=Sections)continue;
                const int32 I=Span*8+4*Side+Corner;
                const bool Flip=FVector::DotProduct(Normals[I],N)<0;
                Normals[I]=Flip?-N:N;
                Tangents[I]=FProcMeshTangent(Along,Flip);
                UVs[I]=FVector2D(Arc,Positions[I].Y)*.01;
            }
        }
    }
}
