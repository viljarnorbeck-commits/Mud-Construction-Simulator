#pragma once
#include "Earthwork.h"
#include <array>
#include <algorithm>
#include <cmath>

namespace MachineFinish
{
enum Zone { Left, Right, Lower, Implement, Count };
struct Layer
{
    double Soil=0, Wet=0, Dust=0;
    void Dry(double Seconds)
    {
        Wet*=std::exp(-std::max(0.,Seconds)/85.);
    }
    void Contact(Earthwork::Material Type,double Moisture,double Dose,double Immersion=0)
    {
        if(Dose<=0)return;
        const double Water=std::clamp(Immersion,0.,1.);
        const double Humidity=std::clamp(std::max(Moisture,Water),0.,1.);
        const double Adhesion=Type==Earthwork::Material::Clay?1.:
            Type==Earthwork::Material::Soil?.82:Type==Earthwork::Material::Sand?.40:
            Type==Earthwork::Material::Gravel?.26:.13;
        const double Change=1-std::exp(-Dose);
        const double Dirt=Adhesion*(.24+.76*Humidity)*(1-.66*Water);
        const double Powder=(1-Humidity)*(.89-.53*Adhesion);
        Soil+=(Dirt-Soil)*Change*(Dirt>Soil?1:.18+.76*Water);
        Wet+=(Humidity-Wet)*Change*(Humidity>Wet?1:.24);
        Dust+=(Powder-Dust)*Change*(Powder>Dust?.78:.4+.6*Humidity);
    }
};
using State=std::array<Layer,Count>;
}
