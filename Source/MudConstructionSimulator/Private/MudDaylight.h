#pragma once

#include "Engine/Scene.h"

namespace MudDaylight
{
// The valley has one time of day. Lock exposure so that looking down at
// dark soil or bringing a bright bucket into frame cannot relight the yard.
inline void Apply(FPostProcessSettings& P)
{
    P.bOverride_AutoExposureMethod=true;
    P.AutoExposureMethod=AEM_Manual;
    P.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    P.AutoExposureApplyPhysicalCameraExposure=false;
    P.bOverride_AutoExposureBias=true;
    P.AutoExposureBias=.28f;
    P.bOverride_WhiteTemp=true;
    P.WhiteTemp=6350.f;
    P.bOverride_ColorSaturation=true;
    P.ColorSaturation=FVector4(1.,1.,1.,.945);
    P.bOverride_ColorGammaShadows=true;
    P.ColorGammaShadows=FVector4(1.026,1.015,1.,1.042);
    P.bOverride_ColorGainHighlights=true;
    P.ColorGainHighlights=FVector4(1.,1.,1.,.945);
    P.bOverride_MotionBlurAmount=true;
    P.MotionBlurAmount=0;
    P.bOverride_SceneFringeIntensity=true;
    P.SceneFringeIntensity=0;
    P.bOverride_ScreenSpaceReflectionIntensity=true;
    P.ScreenSpaceReflectionIntensity=86.f;
    P.bOverride_ScreenSpaceReflectionQuality=true;
    P.ScreenSpaceReflectionQuality=90.f;
    P.bOverride_ScreenSpaceReflectionMaxRoughness=true;
    P.ScreenSpaceReflectionMaxRoughness=.48f;
    P.bOverride_AmbientOcclusionQuality=true;
    P.AmbientOcclusionQuality=80.f;
    P.bOverride_AmbientOcclusionIntensity=true;
    // Short, restrained cavity shading on the SSAO fallback path. The
    // SSGI path already accounts for screen-space occlusion.
    P.AmbientOcclusionIntensity=.68f;
    P.bOverride_AmbientOcclusionRadius=true;
    P.AmbientOcclusionRadius=46.f;
    P.bOverride_AmbientOcclusionBias=true;
    P.AmbientOcclusionBias=2.1f;
    P.bOverride_AmbientOcclusionRadiusInWS=true;
    P.AmbientOcclusionRadiusInWS=true;
    P.bOverride_VignetteIntensity=true;
    P.VignetteIntensity=.085f;
    P.bOverride_BloomIntensity=true;
    P.BloomIntensity=.235f;
    P.bOverride_BloomThreshold=true;
    P.BloomThreshold=1.35f;
}
}
