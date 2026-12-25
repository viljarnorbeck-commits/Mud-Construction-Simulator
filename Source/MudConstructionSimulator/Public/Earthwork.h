#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <deque>
#include <unordered_set>
#include <unordered_map>

namespace Earthwork
{
enum class Material : uint8_t { Soil, Gravel, Rock, Sand, Clay, Count };
constexpr auto MaterialCount = static_cast<size_t>(Material::Count);
constexpr double Epsilon = 1e-6;
constexpr std::array<double, MaterialCount> TonnesPerM3{1.65, 1.8, 2.1, 1.55, 1.7};

struct MaterialProperties
{
    double DryFriction, WetFriction;
    double DryRepose, WetRepose;
    double Cohesion;
    double Bearing;
    double MaxCompression;
    double DigResistance;
};

inline constexpr std::array<MaterialProperties, MaterialCount> DefaultMaterialTable{{
    {0.82, 0.12, 38, 30, 0.12, 0.35, 0.22, 1.0},
    {1.00, 0.74, 36, 34, 0.02, 0.85, 0.13, 1.3},
    {0.93, 0.67, 48, 48, 0.15, 1.00, 0.04, 3.2},
    {0.67, 0.43, 31, 28, 0.00, 0.45, 0.18, 0.7},
    {0.72, 0.12, 42, 27, 0.30, 0.22, 0.26, 1.8}
}};
inline auto MaterialTable = DefaultMaterialTable;

inline const MaterialProperties& Properties(Material Type) { return MaterialTable[static_cast<size_t>(Type)]; }
inline bool IsAggregate(Material Type) { return Type == Material::Gravel || Type == Material::Rock; }

struct Load
{
    std::array<double, MaterialCount> Volumes{};

    double Volume() const
    {
        double Total = 0;
        for (double Value : Volumes) Total += Value;
        return Total;
    }
    Material DominantMaterial() const
    {
        return static_cast<Material>(std::max_element(Volumes.begin(), Volumes.end()) - Volumes.begin());
    }
    double Mass() const
    {
        double Total = 0;
        for (size_t Index = 0; Index < MaterialCount; ++Index)
            Total += Volumes[Index] * TonnesPerM3[Index];
        return Total;
    }

    void Add(Material Type, double Amount) { Volumes[static_cast<size_t>(Type)] += Amount; }

    Load Take(double Limit)
    {
        Load Result;
        const double Total = Volume();
        if (Limit <= 0 || Total <= 0)
            return Result;
        const double Fraction = std::min(Limit / Total, 1.0);
        for (size_t Index = 0; Index < MaterialCount; ++Index)
        {
            Result.Volumes[Index] = Volumes[Index] * Fraction;
            Volumes[Index] -= Result.Volumes[Index];
        }
        return Result;
    }

    void Receive(const Load& Other)
    {
        for (size_t Index = 0; Index < MaterialCount; ++Index)
            Volumes[Index] += Other.Volumes[Index];
    }
};

struct Layer
{
    Material Type;
    // Reference loose volume determines mass. Packing changes occupied volume only.
    double Volume;
    double Packing = 0;
    bool Loose = true; // Excavated/deposited rock is rubble; original bedrock is not.
    double BulkFactor() const { return 1.0 - Properties(Type).MaxCompression * Packing; }
    double Height(double Area = 1.) const { return Volume * BulkFactor() / Area; }
    bool IsFixed() const { return Type == Material::Rock && !Loose; }
};

// Reference volumes in m³, heights in metres. Only the physical grid sets
// the area. Render/contact refinement does not subdivide the mass ledger.
struct Column
{
    double Bedrock = 0;
    std::vector<Layer> Layers;
    double Area = 1.;

    double Height() const
    {
        double Height = Bedrock;
        for (const Layer& Entry : Layers)
            Height += Entry.Height(Area);
        return Height;
    }

    Material Surface() const { return Layers.empty() ? Material::Rock : Layers.back().Type; }

    void Add(Material Type, double Volume)
    {
        if (Volume <= 0)
            return;
        if (!Layers.empty() && Layers.back().Type == Type && Layers.back().Packing == 0 && Layers.back().Loose)
            Layers.back().Volume += Volume;
        else
            Layers.push_back({Type, Volume});
    }

    Load Cut(double Volume)
    {
        Load Result;
        while (Volume > 0 && !Layers.empty())
        {
            Layer& Top = Layers.back();
            const double Taken = std::min(Volume, Top.Volume);
            Result.Add(Top.Type, Taken);
            Top.Volume -= Taken;
            Volume -= Taken;
            if (Top.Volume <= 0)
                Layers.pop_back();
        }
        return Result;
    }

    // The tool plane is geometric; capacity and transported material use reference loose volume.
    Load CutToHeight(double Floor, double ReferenceLimit, bool LooseOnly = false)
    {
        double RemainingDepth = std::max(0.0, Height() - Floor);
        double Amount = 0;
        for (auto It = Layers.rbegin(); It != Layers.rend() && RemainingDepth > 0; ++It)
        {
            if (LooseOnly && It->IsFixed()) break;
            const double Depth = std::min(RemainingDepth, It->Height(Area));
            Amount += Depth == It->Height(Area) ? It->Volume : Depth * Area / It->BulkFactor();
            RemainingDepth -= Depth;
        }
        return Cut(std::min(Amount, std::max(0.0, ReferenceLimit)));
    }

    void Fill(const Load& Source)
    {
        // Rock first, then soil and a gravel wearing course.
        Add(Material::Rock, Source.Volumes[2]);
        Add(Material::Soil, Source.Volumes[0]);
        Add(Material::Clay, Source.Volumes[4]);
        Add(Material::Sand, Source.Volumes[3]);
        Add(Material::Gravel, Source.Volumes[1]);
    }

    double Mass() const
    {
        double Result = 0;
        for (const auto& Entry : Layers) Result += Entry.Volume * TonnesPerM3[static_cast<size_t>(Entry.Type)];
        return Result;
    }

    double Compact(double Pressure, double Moisture)
    {
        if (Pressure <= 0.) return 0.;
        const double Before = Height();
        // Follow the same grains on repeated passes. Bound the active mass
        // by a 1.5 m loose lift but attenuate stress in *occupied* metres.
        // This avoids splitting off a new sliver on every compression.
        double Depth = 0, Remaining = 1.5 * Area;
        size_t I = Layers.size();
        while (I > 0 && Remaining > Epsilon)
        {
            --I;
            if (Layers[I].IsFixed()) break;
            const double ActiveVolume = std::min(Layers[I].Volume, Remaining);
            size_t ActiveIndex = I;
            if (Layers[I].Volume > ActiveVolume + Epsilon)
            {
                Layer Active = Layers[I];
                Active.Volume = ActiveVolume;
                Layers[I].Volume -= ActiveVolume;
                Layers.insert(Layers.begin() + I + 1, Active);
                ActiveIndex = I + 1;
            }
            auto& Active = Layers[ActiveIndex];
            const double Thickness = Active.Height(Area);
            const double Attenuation = Thickness > Epsilon ?
                std::exp(-2.*Depth) * -std::expm1(-2.*Thickness) / (2.*Thickness) : std::exp(-2.*Depth);
            Active.Packing += (1.0 - Active.Packing) * (1.0 - std::exp(-std::max(0.0, Pressure) *
                (1.0 - 0.65 * std::clamp(Moisture, 0.0, 1.0)) * Attenuation));
            Depth += Active.Height(Area);
            Remaining -= ActiveVolume;
        }
        return Before - Height();
    }
};

// Overdamped finite-volume surface transport. Stable cells leave the queue until disturbed.
class ActiveSoil
{
public:
    explicit ActiveSoil(int Size = 0) : Size(Size) {}
    void Reset(int NewSize) { Size = NewSize; Queue.clear(); Pending.clear(); LastVisit.clear(); Clock=0; }
    size_t ActiveCells() const { return Queue.size(); }
    void Wake(int Cell)
    {
        if (Cell >= 0 && Cell < Size * Size && Pending.insert(Cell).second) {
            Queue.push_back(Cell);LastVisit.try_emplace(Cell,Clock);
        }
    }
    void WakeArea(int Cell)
    {
        const int X = Cell % Size, Y = Cell / Size;
        for (int DY = -1; DY <= 1; ++DY)
            for (int DX = -1; DX <= 1; ++DX)
                if (X + DX >= 0 && X + DX < Size && Y + DY >= 0 && Y + DY < Size)
                    Wake(Cell + DY * Size + DX);
    }

    template<class CellAt, class MoistureAt, class Changed>
    double Step(double Dt, size_t Budget, CellAt&& At, MoistureAt&& Moisture, Changed&& Update,
                const float* SettledBed = nullptr)
    {
        return StepSparse(Dt,Budget,At,Moisture,Update,
            [&](int Cell){return At(Cell).Height();},
            [&](int Cell){
                const auto& Layers=At(Cell).Layers;
                return Layers.empty()?Layer{Material::Rock,0.,0.,false}:Layers.back();
            },SettledBed,Size>0?At(0).Area:1.);
    }

    // Reading a neighbouring height or its exposed layer must not materialise
    // an edit in a sparse world. Only transfers request writable columns.
    template<class CellAt, class MoistureAt, class Changed, class HeightAt, class LayerAt>
    double StepSparse(double Dt, size_t Budget, CellAt&& At, MoistureAt&& Moisture, Changed&& Update,
                      HeightAt&& Height, LayerAt&& Top, const float* SettledBed, double Area)
    {
        if(Dt<=0 || Area<=0)return 0;
        Clock+=Dt;
        const double Spacing=std::sqrt(Area);
        const size_t Visits = std::min(Budget, Queue.size());
        double MovedMass = 0;
        for (size_t Visit = 0; Visit < Visits; ++Visit)
        {
            const int From = Queue.front();
            Queue.pop_front(); Pending.erase(From);
            const int X = From % Size, Y = From / Size;
            const double Elapsed=std::clamp(Clock-LastVisit[From],Dt,std::max(Dt,.15));LastVisit[From]=Clock;
            const Layer Source=Top(From);
            if(Source.Volume<=0. || Source.IsFixed()) {
                LastVisit.erase(From);continue;
            }
            const auto Type=Source.Type;const auto P=Properties(Type);
            const double Wet=std::clamp(Moisture(From),0.,1.),Packing=Source.Packing;
            const double Angle=(P.DryRepose+(P.WetRepose-P.DryRepose)*Wet+Packing*4)*.017453292519943295;
            const double Cohesion=P.Cohesion*(1+.6*Packing)*(1-.8*Wet),Grade=std::tan(Angle);
            struct Exit { int To; double Limit,Excess; };
            std::array<Exit,8> Exits{};int Count=0;double Weight=0,Maximum=0;
            const double Head=Height(From);
            for(int DY=-1;DY<=1;++DY)for(int DX=-1;DX<=1;++DX) {
                if((!DX&&!DY)||X+DX<0||X+DX>=Size||Y+DY<0||Y+DY>=Size)continue;
                const int To=From+DY*Size+DX;
                double Limit=Grade*Spacing*(DX&&DY?1.4142135623730951:1.)+Cohesion;
                const double Toe=Height(To);
                // The in-situ bank was supporting its original relief before
                // this contact. Only a cut below its toe or fresh overburden
                // can destabilise it. Loose stockpiles are excluded from Bed.
                if(SettledBed)
                    Limit=std::max(Limit,double(SettledBed[From])-std::max(double(SettledBed[To]),Toe));
                const double Excess=Head-Toe-Limit;
                if(Excess>.004){Exits[Count++]={To,Limit,Excess};Weight+=Excess;Maximum=std::max(Maximum,Excess);}
            }
            const double Mobility=Type==Material::Sand?1.25:Type==Material::Clay?.25+1.15*Wet:Type==Material::Rock?.45:.9;
            const double Available=std::min(Source.Volume,Area*Elapsed*8*Mobility*std::sqrt(Maximum)*(1.-.6*Packing));
            double Remaining=Source.Volume;
            double Moved=0.;
            for(int I=0;I<Count;++I) {
                const auto E=Exits[(I+Visit)%Count];
                if(Remaining<=0.)break;
                const double Bulk=Source.BulkFactor();
                const double Excess=E.Excess-Moved*Bulk/Area;
                const double Limit=std::max(0.,Excess)*Area*.48/(Bulk+1);
                double Transfer=std::min({Available*E.Excess/Weight,Limit,Remaining});
                if(Transfer<=0.)continue;
                // A fractional top grain must not shield a much larger loose
                // layer. Finish the grain rather than discarding it or leaving
                // a permanent epsilon-sized lid over the pile.
                if(Remaining-Transfer<Epsilon && Remaining<=Limit)Transfer=Remaining;
                const Load Flow=At(From).Cut(Transfer);
                At(E.To).Fill(Flow);MovedMass+=Flow.Mass();
                Remaining-=Transfer;Moved+=Transfer;
                Update(E.To);WakeArea(E.To);
            }
            if(Moved>0.){Update(From);WakeArea(From);}
            if(!Pending.count(From))LastVisit.erase(From);
        }
        return MovedMass;
    }
private:
    int Size;
    std::deque<int> Queue;
    std::unordered_set<int> Pending;
    std::unordered_map<int,double> LastVisit;
    double Clock=0;
};

inline double SurfaceGrip(Material Type, double Wetness, double Submersion)
{
    const auto& P = Properties(Type);
    const double Grip = P.DryFriction + (P.WetFriction - P.DryFriction) * std::clamp(Wetness, 0.0, 1.0) - Submersion * 0.44;
    return std::clamp(Grip, 0.12, 1.0);
}

inline double FordingLimit(double Clearance, double LoadFraction)
{
    return Clearance - 0.43 * std::clamp(LoadFraction, 0.0, 1.0);
}
}
