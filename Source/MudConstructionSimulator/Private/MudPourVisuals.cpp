#include "MudTerrain.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"

void AMudTerrain::UpdatePourSurfaces()
{
    if (Pours.IsEmpty() && !bPourSurfacesVisible) return;
    if (PourSurfaces.IsEmpty())
    {
        const TCHAR* Paints[] = {TEXT("PayloadSoil"),TEXT("PayloadGravel"),TEXT("PayloadRock"),TEXT("PayloadSand"),TEXT("PayloadClay")};
        for (int32 M=0; M<Earthwork::MaterialCount; ++M)
        {
            auto* Mesh=NewObject<UProceduralMeshComponent>(this);
            Mesh->SetupAttachment(RootComponent); Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetCastShadow(true);
            Mesh->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/Generated/%s.%s"),Paints[M],Paints[M])));
            Mesh->RegisterComponent(); PourSurfaces.Add(Mesh);
        }
    }
    for (int32 M=0; M<Earthwork::MaterialCount; ++M)
    {
        TArray<FVector> Vertices, Normals; TArray<FVector2D> UV; TArray<int32> Indices;
        TArray<FLinearColor> Colors;
        TArray<FProcMeshTangent> Tangents;
        // Compact density kernels join overlapping parcels. Only the physical
        // packets contribute, including those from simultaneous distant pours.
        struct FSample
        {
            double Density=0, Moisture=0;
            FVector Gradient=FVector::ZeroVector;
        };
        constexpr double Cell=.085, Iso=.32;
        TMap<FIntVector,FSample> Field;
        for(const auto& Portion:Pours)
        {
            if(static_cast<int32>(Portion.Mass.DominantMaterial())!=M) continue;
            const double Volume=Portion.Mass.Volume();
            const double Radius=FMath::Clamp(FMath::Pow(Volume,1./3.)*(1.21+.18*Portion.Wet),.14,.55);
            const FVector Center=Portion.Position/Cell;
            const FIntVector Base(FMath::FloorToInt(Center.X),FMath::FloorToInt(Center.Y),FMath::FloorToInt(Center.Z));
            const int32 Reach=FMath::CeilToInt(Radius/Cell);
            // Integral of (1-r²)^2 over the unit ball is 32 pi / 105.
            const double Scale=Volume*105./(32.*PI*Radius*Radius*Radius);
            for(int32 Z=-Reach;Z<=Reach;++Z)
                for(int32 Y=-Reach;Y<=Reach;++Y)
                    for(int32 X=-Reach;X<=Reach;++X)
                    {
                        const FIntVector Key=Base+FIntVector(X,Y,Z);
                        const FVector Delta=(FVector(Key)-Center)*(Cell/Radius);
                        const double W=1.-Delta.SizeSquared();
                        if(W<=0) continue;
                        auto& Sample=Field.FindOrAdd(Key);
                        Sample.Density+=W*W*Scale;
                        Sample.Moisture+=W*W*Scale*Portion.Wet;
                        Sample.Gradient+=Delta*(Scale*W/Radius);
                    }
        }
        // Surface nets. All crossings of a cell share a vertex, eliminating
        // seams, caps between adjacent packets and repeated spherical UVs.
        TMap<FIntVector,int32> Corners;
        TArray<int32> Hits;
        const FIntVector Steps[]={{1,0,0},{0,1,0},{0,0,1}};
        const FSample Empty{};
        for(const auto& Entry:Field)
        {
            const FSample& A=Entry.Value;
            if(A.Density<Iso) continue;
            for(int32 Axis=0;Axis<3;++Axis)
                for(int32 Sign:{-1,1})
                {
                    const FIntVector Next=Entry.Key+Steps[Axis]*Sign;
                    const auto* Neighbor=Field.Find(Next);
                    const FSample& B=Neighbor?*Neighbor:Empty;
                    if(B.Density>=Iso) continue;
                    const double T=(A.Density-Iso)/(A.Density-B.Density);
                    const FVector Point=FMath::Lerp(FVector(Entry.Key),FVector(Next),T)*Cell;
                    const FVector Normal=FMath::Lerp(A.Gradient,B.Gradient,T).GetSafeNormal();
                    const double Wet=FMath::Lerp(A.Moisture,B.Moisture,T)/Iso;
                    const FIntVector O=Sign>0?Entry.Key:Next;
                    const FIntVector U=Steps[(Axis+1)%3],V=Steps[(Axis+2)%3];
                    const auto Corner=[&](FIntVector Key)
                    {
                        int32& Id=Corners.FindOrAdd(Key,INDEX_NONE);
                        if(Id==INDEX_NONE)
                        {
                            Id=Vertices.Add(FVector::ZeroVector);
                            Normals.Add(FVector::ZeroVector);
                            Colors.Emplace(0,0,0,1);
                            Hits.Add(0);
                        }
                        Vertices[Id]+=Point;
                        Normals[Id]+=Normal;
                        Colors[Id].R+=Wet;
                        ++Hits[Id];
                        return Id;
                    };
                    const int32 I=Corner(O),J=Corner(O-U),K=Corner(O-U-V),L=Corner(O-V);
                    if(Sign>0) Indices.Append({I,K,J,I,L,K});
                    else Indices.Append({I,J,K,I,K,L});
                }
        }
        for(int32 I=0;I<Vertices.Num();++I)
        {
            FVector& P=Vertices[I];
            P/=Hits[I];
            P.Z=FMath::Max(P.Z,MeshHeight(FVector2D(P)));
            FVector& Normal=Normals[I];
            Normal=Normal.GetSafeNormal(UE_SMALL_NUMBER,FVector::UpVector);
            const FVector Tangent=FVector::CrossProduct(FVector::UpVector,Normal).GetSafeNormal(UE_SMALL_NUMBER,FVector::ForwardVector);
            Tangents.Emplace(Tangent,false);
            Colors[I].R/=Hits[I];
            UV.Emplace(P.X*.72+P.Y*.69,P.Z+.33*(P.X-P.Y));
            P*=100.;
        }
        auto* Mesh=PourSurfaces[M].Get();
        if(Vertices.IsEmpty())
        {
            if(Mesh->GetNumSections()) Mesh->ClearAllMeshSections();
        }
        else Mesh->CreateMeshSection_LinearColor(0,Vertices,Indices,Normals,UV,Colors,Tangents,false,false);
    }
    bPourSurfacesVisible=!Pours.IsEmpty();
}

void AMudTerrain::ContactSpray(FVector2D XY,FVector2D Direction,double Speed,double Slip,double Dose)
{
    if(Speed<.24 || Dose<=0 || Motes.Num()>=180) return;
    const double Depth=WaterDepth(XY), Wet=Wetness(XY);
    const auto Type=Surface(XY);
    const bool WaterHit=Depth>.018;
    const bool Dust=!WaterHit && Wet<.41 && Type!=Earthwork::Material::Clay;
    if(!WaterHit && Type==Earthwork::Material::Rock && Slip<.15) return;
    const double Energy=FMath::Clamp(Speed*.16+Slip*.85,0.,1.4);
    const double Rate=Dose*Energy*(WaterHit?13.:Dust?4.:8.);
    const int32 Count=FMath::Min(8,FMath::FloorToInt(Rate+ContactNoise.FRand()));
    const FVector2D Along=Direction.GetSafeNormal(), Side(-Along.Y,Along.X);
    for(int32 I=0;I<Count && Motes.Num()<180;++I)
    {
        const FVector2D At=XY+Side*ContactNoise.FRandRange(-.16,.16);
        const double Level=MeshHeight(At)+WaterDepth(At);
        const FVector2D Out=Along*ContactNoise.FRandRange(.45,1.35)+Side*ContactNoise.FRandRange(-.84,.84);
        const FVector Velocity=FVector(Out,ContactNoise.FRandRange(.8,2.4))*Energy*(Dust?.31:WaterHit?1.26:1.);
        const FLinearColor Tint=WaterHit?FLinearColor(.71,.81,.85,.85):
            Dust?(Type==Earthwork::Material::Gravel?FLinearColor(.40,.37,.31,.14):FLinearColor(.37,.245,.14,.16)):
            FLinearColor(.085,.051,.028,.91);
        const double Radius=Dust?.18:WaterHit?.061:.031;
        Motes.Add({FVector(At,Level+.047),Velocity,Tint,0.,Dust?.76:.59,
            Radius*ContactNoise.FRandRange(.62,1.36),WaterHit,Dust});
    }
}

void AMudTerrain::DrawContacts(double Dt)
{
    if(Motes.IsEmpty() && (!ContactMesh || !ContactMesh->GetNumSections())) return;
    if(!ContactMesh)
    {
        ContactMesh=NewObject<UProceduralMeshComponent>(this);
        ContactMesh->SetupAttachment(RootComponent);
        ContactMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        ContactMesh->SetCastShadow(false);
        ContactMesh->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Generated/GroundContact.GroundContact")));
        ContactMesh->RegisterComponent();
    }
    const auto* PC=GetWorld()->GetFirstPlayerController();
    FVector Eye; FRotator Camera=FRotator::ZeroRotator;
    if(PC) PC->GetPlayerViewPoint(Eye,Camera);
    const FVector Right=Camera.RotateVector(FVector::RightVector), Up=Camera.RotateVector(FVector::UpVector);
    TArray<FVector> P,Normals; TArray<FVector2D> UV;
    TArray<FLinearColor> Colors; TArray<int32> Indices;
    for(int32 I=Motes.Num()-1;I>=0;--I)
    {
        auto& M=Motes[I];
        M.Age+=Dt;
        if(!M.Dust) M.Velocity.Z-=9.81*Dt;
        M.Point+=M.Velocity*Dt;
        const FVector2D XY(M.Point);
        if(M.Age>=M.Lifetime || M.Point.Z<MeshHeight(XY)+WaterDepth(XY))
        { Motes.RemoveAtSwap(I,1,EAllowShrinking::No); continue; }
        const double T=M.Age/M.Lifetime;
        const double Radius=M.Width*(M.Dust?1+T*1.72:1.-.42*T);
        FLinearColor Color=M.Tint;
        Color.A*=1.-T*T;
        const int32 K=P.Num();
        for(FVector2D Corner:{FVector2D(0,0),FVector2D(1,0),FVector2D(1,1),FVector2D(0,1)})
        {
            P.Add((M.Point+Right*((Corner.X*2-1)*Radius)+Up*((Corner.Y*2-1)*Radius*(M.Water?1.55:.88)))*100.);
            Normals.Add(-Camera.Vector()); Colors.Add(Color); UV.Add(Corner);
        }
        Indices.Append({K,K+1,K+2,K,K+2,K+3});
    }
    if(P.IsEmpty()) ContactMesh->ClearAllMeshSections();
    else ContactMesh->CreateMeshSection_LinearColor(0,P,Indices,Normals,UV,Colors,{},false,false);
}

void AMudTerrain::DrawPrints(double Dt)
{
    PrintTime+=Dt;
    if(PrintTime<NextPrint || (Prints.IsEmpty() && (!PrintMesh || !PrintMesh->GetNumSections()))) return;
    NextPrint=PrintTime+.07;
    if(!PrintMesh)
    {
        PrintMesh=NewObject<UProceduralMeshComponent>(this);
        PrintMesh->SetupAttachment(RootComponent);
        PrintMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        PrintMesh->SetCastShadow(false);
        PrintMesh->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Generated/GroundContact.GroundContact")));
        PrintMesh->RegisterComponent();
    }
    TArray<FVector> P,Normals; TArray<FVector2D> UV;
    TArray<FLinearColor> Colors; TArray<int32> Indices;
    for(int32 I=Prints.Num()-1;I>=0;--I)
    {
        const auto& Mark=Prints[I];
        const double Age=PrintTime-Mark.Time;
        if(Age>45 || FMath::Abs(MeshHeight(Mark.XY)-Mark.Z)>.045 || WaterDepth(Mark.XY)>.04)
        { Prints.RemoveAt(I,1,EAllowShrinking::No); continue; }
        const FVector2D Side(-Mark.Along.Y,Mark.Along.X);
        const double Alpha=Mark.Strength*(1.-FMath::SmoothStep(26.,45.,Age));
        // Two chevron halves for tyres. Belts leave one continuous grouser bar.
        for(double Sign:{-1.,1.})
        {
            const int32 K=P.Num();
            for(FVector2D Corner:{FVector2D(0,0),FVector2D(1,0),FVector2D(1,1),FVector2D(0,1)})
            {
                const double Reach=Corner.Y*Mark.Width;
                const double Along=(Corner.X*2-1)*(.055+.075*Mark.Scrub)-(Mark.Belt?0.:.44*Reach);
                const FVector2D XY=Mark.XY+Side*(Sign*Reach)+Mark.Along*Along;
                FVector Normal;
                const double Z=MeshHeight(XY,&Normal);
                P.Add(FVector(XY,Z+.006)*100);
                UV.Emplace(Corner.X,.5+.49*Sign*Corner.Y);
                Colors.Emplace(.034,.024,.016,Alpha);
                Normals.Add(Normal);
            }
            Indices.Append({K,K+1,K+2,K,K+2,K+3});
        }
    }
    if(P.IsEmpty()) PrintMesh->ClearAllMeshSections();
    else PrintMesh->CreateMeshSection_LinearColor(0,P,Indices,Normals,UV,Colors,{},false,false);
}
