#include "MachineFinish.h"
#include <cassert>
#include <iostream>

int main()
{
    using Earthwork::Material;
    using MachineFinish::Layer;
    Layer Dry, Mud, Gravel, Split;
    Dry.Contact(Material::Gravel,.05,4.);
    Mud.Contact(Material::Clay,.93,4.);
    Gravel.Contact(Material::Gravel,.93,4.);
    assert(Dry.Dust>.45&&Mud.Dust<.05);
    assert(Mud.Wet>.8&&Mud.Soil>.8&&Mud.Soil>Gravel.Soil);
    for(int i=0;i<240;++i)Split.Contact(Material::Clay,.93,4./240.);
    assert(std::abs(Split.Soil-Mud.Soil)<1.e-9&&std::abs(Split.Wet-Mud.Wet)<1.e-9);
    auto Old=Mud;
    Mud.Dry(180);
    assert(Mud.Soil==Old.Soil&&Mud.Wet<Old.Wet*.15);
    Mud.Contact(Material::Rock,1.,3.,1.);
    assert(Mud.Wet>.9&&Mud.Soil<Old.Soil*.25);
    for(int I=0;I<30000;++I)
    {
        Mud.Contact(Material::Soil,std::sin(I*.39)+.5,.04,I%81==0?.7:0.);
        Mud.Dry(.025);
        for(double V:{Mud.Wet,Mud.Dust,Mud.Soil})assert(std::isfinite(V)&&V>=0&&V<=1);
    }
    std::cout<<"Dry dust, clay adhesion, immersion, drying and saturation passed\n";
}
