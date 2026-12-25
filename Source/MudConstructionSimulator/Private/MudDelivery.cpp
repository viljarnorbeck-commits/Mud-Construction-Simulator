#include "MudDelivery.h"
#include "Dom/JsonObject.h"

void FCampaignDelivery::Save(FJsonObject& Parent) const
{
    const auto Data = MakeShared<FJsonObject>();
    Data->SetNumberField(TEXT("trip"),State.Trip);
    Data->SetNumberField(TEXT("gate"),State.Gate);
    Data->SetNumberField(TEXT("truckX"),State.Last.X);
    Data->SetNumberField(TEXT("truckY"),State.Last.Y);
    Data->SetNumberField(TEXT("onBoard"),State.OnBoard);
    Data->SetNumberField(TEXT("inAir"),State.Falling);
    Data->SetNumberField(TEXT("landed"),State.Landed);
    Data->SetBoolField(TEXT("departed"),State.Departed);
    Parent.SetObjectField(TEXT("gravelTrip"),Data);
}

bool FCampaignDelivery::Restore(const FJsonObject& Parent,FVector2D TruckPosition,double TruckLoad)
{
    const TSharedPtr<FJsonObject>* Data;
    if (!Parent.HasField(TEXT("gravelTrip"))) { Reset(); return true; }
    Evidence Saved;
    return Parent.TryGetObjectField(TEXT("gravelTrip"),Data) && Data->IsValid() &&
        (*Data)->TryGetNumberField(TEXT("trip"),Saved.Trip) &&
        (*Data)->TryGetNumberField(TEXT("gate"),Saved.Gate) &&
        (*Data)->TryGetNumberField(TEXT("truckX"),Saved.Last.X) &&
        (*Data)->TryGetNumberField(TEXT("truckY"),Saved.Last.Y) &&
        (*Data)->TryGetNumberField(TEXT("onBoard"),Saved.OnBoard) &&
        (*Data)->TryGetNumberField(TEXT("inAir"),Saved.Falling) &&
        (*Data)->TryGetNumberField(TEXT("landed"),Saved.Landed) &&
        (*Data)->TryGetBoolField(TEXT("departed"),Saved.Departed) &&
        Resume(Saved,TruckPosition,TruckLoad);
}
