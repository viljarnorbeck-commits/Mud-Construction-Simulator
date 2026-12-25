#pragma once

#include "CoreMinimal.h"

class AMudTerrain;

namespace ValleyRoute
{
// Coordinates and heights in metres, in the same frame as the machine solver.
struct FSite
{
    FVector2D Entry, Center, Exit;
    double Width;
};

struct FSurvey
{
    bool Ready = false;
    int32 Percent = 0;
    FVector2D Problem = FVector2D::ZeroVector;
    FString Hint, Reading;
};

const FSite& Site(int32 I);
TArray<FVector2D> Path();
FSurvey Inspect(AMudTerrain& T, int32 I);
FString Requirements(int32 I);
}
