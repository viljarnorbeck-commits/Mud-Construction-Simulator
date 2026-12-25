#pragma once

#include "CoreMinimal.h"
#include "DeliveryTrip.h"

class FJsonObject;

struct FCampaignDelivery : DeliveryTrip::Journey<FVector2D>
{
    void Save(FJsonObject& Parent) const;
    bool Restore(const FJsonObject& Parent, FVector2D TruckPosition, double TruckLoad);
};
