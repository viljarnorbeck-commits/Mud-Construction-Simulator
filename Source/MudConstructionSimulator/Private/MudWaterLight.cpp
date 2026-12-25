#include "MudTerrain.h"

#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RHI.h"

double AMudTerrain::WaterSilt(Earthwork::Material Type)
{
    using Earthwork::Material;
    return Type==Material::Clay?.92:Type==Material::Soil?.63:Type==Material::Sand?.40:.11;
}

void AMudTerrain::InitializeBedLight()
{
    if (!FApp::CanEverRender() || FParse::Param(FCommandLine::Get(),TEXT("MudNoCaustics"))) return;
    for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
    {
        auto* Sun=Cast<UDirectionalLightComponent>(It->GetLightComponent());
        if (!Sun || !Sun->IsUsedAsAtmosphereSunLight() || Sun->LightFunctionMaterial) continue;
        auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Generated/BedSun.BedSun"));
        if (!Material) return;
        BedSun=UMaterialInstanceDynamic::Create(Material,this);
        CausticSun=Sun;
        // A disabled or faded light function must leave the whole sun unchanged.
        Sun->SetLightFunctionDisabledBrightness(1.f);
        Sun->SetLightFunctionFadeDistance(3600.f);
        return;
    }
}

void AMudTerrain::UpdateBedLight(FVector2D Focus)
{
    if (!BedSun || !IsValid(CausticSun)) return;
    // Cover a 96 m neighbourhood on the same integer grid as the soil columns.
    // Camera motion never shifts the pattern or interpolates between different grids.
    const FIntPoint Origin(FMath::RoundToInt(Focus.X/16.)*16-AtlasSize/2,
                           FMath::RoundToInt(Focus.Y/16.)*16-AtlasSize/2);
    const bool Recenter=AtlasOrigin!=Origin;
    if (!Recenter && (AtlasSamples.IsEmpty() || ChangedBeds.IsEmpty())) return;
    const FBox2D Area(FVector2D(Origin.X,Origin.Y),FVector2D(Origin.X+AtlasSize-1,Origin.Y+AtlasSize-1));
    if (Recenter)
    {
        AtlasOrigin=Origin;
        if (!WaterBounds.ContainsByPredicate([&](const FBox2D& B){return Area.Intersect(B);}))
        {
            if (CausticSun->LightFunctionMaterial==BedSun) CausticSun->SetLightFunctionMaterial(nullptr);
            AtlasSamples.Reset();
            return;
        }
        AtlasSamples.SetNumUninitialized(AtlasSize*AtlasSize);
        if (!ChannelAtlas)
        {
            ChannelAtlas=UTexture2D::CreateTransient(AtlasSize,AtlasSize,PF_G32R32F);
            ChannelAtlas->SRGB=false;
            ChannelAtlas->Filter=TF_Bilinear;
            ChannelAtlas->AddressX=TA_Clamp;
            ChannelAtlas->AddressY=TA_Clamp;
            ChannelAtlas->NeverStream=true;
            ChannelAtlas->UpdateResource();
            BedSun->SetTextureParameterValue(TEXT("Channel"),ChannelAtlas);
        }
        BedSun->SetVectorParameterValue(TEXT("Grid"),
            FLinearColor(float(Origin.X)-.5f,float(Origin.Y)-.5f,1.f/AtlasSize,0.f));
    }

    // Only the water level and suspended silt need caching. The light function
    // evaluates depth at the actual opaque receiver (including wheels and tools).
    FBox2D ChangedArea(ForceInit);
    if (Recenter) ChangedArea=Area;
    else for (const auto& Entry:ChangedBeds) ChangedArea+=Entry.Value.ExpandBy(3.);
    if (!ChangedArea.Intersect(Area)) return;
    const int32 X0=FMath::Max(Origin.X,FMath::FloorToInt(ChangedArea.Min.X));
    const int32 Y0=FMath::Max(Origin.Y,FMath::FloorToInt(ChangedArea.Min.Y));
    const int32 X1=FMath::Min(Origin.X+AtlasSize-1,FMath::CeilToInt(ChangedArea.Max.X));
    const int32 Y1=FMath::Min(Origin.Y+AtlasSize-1,FMath::CeilToInt(ChangedArea.Max.Y));
    bool Upload=Recenter;
    for (int32 Y=Y0;Y<=Y1;++Y)
        for (int32 X=X0;X<=X1;++X)
        {
            const FVector2D P(X,Y);
            const double Level=WaterLevel(P);
            const auto Value=Level>-BIG_NUMBER ? FVector2f(float(Level),float(WaterSilt(Surface(P))))
                                               : FVector2f(-10000.f,1.f);
            auto& Cached=AtlasSamples[(Y-Origin.Y)*AtlasSize+X-Origin.X];
            if (!Recenter && Cached==Value) continue;
            Cached=Value;
            Upload=true;
        }
    if (!Upload) return;
    // Enqueue a private copy. Terrain edits may already be queued for the next frame.
    const int32 Width=X1-X0+1,HeightCount=Y1-Y0+1;
    const uint32 Pitch=Width*sizeof(FVector2f);
    auto* Bytes=static_cast<uint8*>(FMemory::Malloc(Pitch*HeightCount));
    for (int32 Y=0;Y<HeightCount;++Y)
        FMemory::Memcpy(Bytes+Y*Pitch,&AtlasSamples[(Y+Y0-Origin.Y)*AtlasSize+X0-Origin.X],Pitch);
    auto* Rect=new FUpdateTextureRegion2D(X0-Origin.X,Y0-Origin.Y,0,0,Width,HeightCount);
    ChannelAtlas->UpdateTextureRegions(0,1,Rect,Pitch,sizeof(FVector2f),Bytes,
        [](uint8* Data,const FUpdateTextureRegion2D* Region){FMemory::Free(Data);delete Region;});
    if (!CausticSun->LightFunctionMaterial) CausticSun->SetLightFunctionMaterial(BedSun);
}
