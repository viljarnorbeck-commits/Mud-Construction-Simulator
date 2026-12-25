#include "MudCampaignTerrain.h"
#include "MudTerrain.h"

namespace ValleyRoute
{
const FSite& Site(int32 I)
{
    static const FSite Sites[] = {
        {{155,1629},{155,1615},{155,1604},8.},
        {{155,1604},{155,1582},{155,1555},4.},
        {{155,1522},{155,1510},{155,1498},4.},
        {{300,1357},{300,1341},{300,1325},4.},
        {{300,1325},{300,1295},{300,1270},4.},
        {{300,1270},{300,1255},{300,1250},20.},
        {{155,1646},{227,1428},{300,1255},4.}
    };
    return Sites[FMath::Clamp(I,0,6)];
}

TArray<FVector2D> Path()
{
    TArray<FVector2D> Route;
    Route.Reserve(500);
    for (int32 Y=1646; Y>=1498; --Y) Route.Add(FVector2D(155,Y));
    // Both ends tangent to the northbound straights. Resample by distance
    // so steering look-ahead and cross-section spacing stay predictable.
    const FVector2D A(155,1498), B(155,1410), C(300,1440), D(300,1357);
    for (int32 I=1; I<1024; ++I)
    {
        const double T = I/1024., U = 1.-T;
        const auto Point = A*(U*U*U) + B*(3*T*U*U) + C*(3*T*T*U) + D*(T*T*T);
        if (FVector2D::DistSquared(Point,Route.Last()) >= 1. && FVector2D::DistSquared(Point,D) >= .64)
            Route.Add(Point);
    }
    for (int32 Y=1357; Y>=1255; --Y) Route.Add(FVector2D(300,Y));
    return Route;
}

namespace
{
double Ramp(double D, double Radius)
{
    return 1.-FMath::SmoothStep(0.,Radius,FMath::Abs(D));
}

double Shift(double Y, double Offset)
{
    return Offset * FMath::SmoothStep(0.,22.,FMath::Min(1325.-Y,Y-1270.));
}

// Original road grade, anchored to the depot and to the existing creek's
// fixed water datum. Only used for generation and physical test preparation.
// The survey below never compares the player's work with this profile.
double Datum(FVector2D P, double Depot, double Ford)
{
    if (P.Y >= 1498.)
        return Depot + 2.25*FMath::SmoothStep(0.,48.,1604.-P.Y)
            + 1.8*FMath::SmoothStep(0.,57.,1555.-P.Y);
    if (P.Y > 1357.)
    {
        const double T = (1498.-P.Y)/141.;
        return FMath::Lerp(Depot+4.05,Ford,FMath::SmoothStep(0.,1.,T))
            + 3.35*FMath::Square(FMath::Sin(UE_DOUBLE_PI*T));
    }
    const double D = FMath::Clamp(1325.-P.Y,0.,60.);
    // Eight-metre vertical curves at either end of the climb.
    const double Rise = D < 8. ? D*D/16. : D > 52. ? 52.-FMath::Square(60.-D)/16. : D-4.;
    return Ford + 6.*Rise/52.;
}

double Washout(FVector2D P)
{
    const double X = P.X, Y = P.Y;
    if (Y > 1604.) return Ramp(X-155.,2.15)*(.43*Ramp(Y-1616.,1.9)-.23*Ramp(Y-1614.,2.3));
    if (Y > 1555.) return Ramp(X-155.,5.8)*(1.55*Ramp(Y-1582.,3.8)-.48*Ramp(Y-1577.,3.2));
    if (Y > 1498.) return -.23*Ramp(Y-1510.,9.)*Ramp(X-155.,6.);
    if (Y > 1357.) return 0.;
    if (Y > 1325.) return -.84*Ramp(Y-1341.,6.5)*Ramp(X-300.,8.)
        + .67*Ramp(Y-1351.,2.3)*Ramp(X-299.,5.) - .68*Ramp(Y-1331.,2.4)*Ramp(X-301.,5.);
    if (Y > 1270.)
    {
        const double Across = FMath::Clamp((300.-X)/10.,-.5,.5);
        return (1.+Across)*.98*Ramp(Y-1298.,3.1) - (1.-Across)*.91*Ramp(Y-1292.,3.5);
    }
    return .94*Ramp(X-296.,5.8)*Ramp(Y-1254.,5.5) - .72*Ramp(X-304.,6.)*Ramp(Y-1257.,6.);
}
}
}

void AMudTerrain::BuildCampaignRoute()
{
    using namespace ValleyRoute;
    WorldId += TEXT("-maja1");
    bRoadContract = false;
    const double Ford = CreekAt(300.).Z+.15;
    Goal = FVector(300,1255,Ford+6.);
    WorkPads.Add(FVector2D(Goal));
    Pits.Add({{155,1510},{12,14}});
    struct FNearest { double Distance; FVector2D Point; };
    TMap<int32,FNearest> Strip;
    auto Route = Path();
    for (int32 Y=1254; Y>=1242; --Y) Route.Add(FVector2D(300,Y));
    for (const FVector2D& Center : Route)
    {
        const int32 Radius = Center.Y < 1326. ? 36 : 20;
        const int32 CX=FMath::RoundToInt(Center.X), CY=FMath::RoundToInt(Center.Y);
        for (int32 Y=CY-Radius; Y<=CY+Radius; ++Y)
            for (int32 X=CX-Radius; X<=CX+Radius; ++X)
            {
                const double D = FVector2D::Distance(FVector2D(X,Y),Center);
                if (D > Radius) continue;
                const int32 Cell = Index(X,Y);
                if (const auto* Prev = Strip.Find(Cell); Prev && Prev->Distance <= D) continue;
                Strip.Add(Cell,FNearest{D,Center});
            }
    }
    for (const auto& Entry : Strip)
    {
        const auto P = FVector2D(Entry.Key%Samples,Entry.Key/Samples);
        const auto& R = Entry.Value;
        if (FVector2D::DistSquared(P,{118,1555}) < 18.*18.) continue;
        const double Yard = FMath::Max(Ramp(P.Y-1615.,13.), Ramp(P.Y-1555.,18.));
        const double Upper = FMath::SmoothStep(0.,16.,1326.-P.Y);
        const double Pad = FMath::SmoothStep(0.,12.,1280.-P.Y);
        const double Width = 5. + 4.*Yard + 3.5*Upper + 5.*Pad;
        const double Profile = Datum(R.Point,Start.Z,Ford);
        const double Shoulder = FMath::Lerp(12.,22.,Upper);
        const double Blend = 1.-FMath::SmoothStep(Width, Width+Shoulder, R.Distance);
        if (Blend <= 0.) continue;
        Original[Entry.Key] = FMath::Lerp(double(Original[Entry.Key]), Profile + Washout(P), Blend);
        if (R.Distance > Width+1.) continue;
        const bool Clay = FMath::Abs(P.Y-1510.) <= 5.;
        const bool Broken = FMath::Abs(P.Y-1615.) < 4. || FMath::Abs(P.Y-1582.) < 9.
            || FMath::Abs(P.Y-1341.) < 14. || FMath::Abs(P.Y-1295.) < 8. || P.Y < 1267.;
        CampaignCourse.Add(Entry.Key, Clay ? -1.f : Broken ? 0.f : .32f);
    }
    // Level a loading apron next to the existing large stockpile. Leave its
    // original cone intact so depot loading and physical scooping agree.
    for (int32 Y=1546; Y<=1564; ++Y)
        for (int32 X=137; X<=155; ++X)
        {
            const double Mix=FMath::SmoothStep(136.,143.,double(X))*Ramp(Y-1555.,10.);
            auto& Z=Original[Index(X,Y)];
            Z=FMath::Lerp(double(Z),Start.Z+2.25,Mix);
            CampaignCourse.Add(Index(X,Y),.30f);
        }
    for (const FVector2D& P : {FVector2D(173,1644), FVector2D(284,1364)})
    {
        constexpr double Radius=6., HeightM=2.4;
        double Stock=0.;
        for (int32 Cell : Cells(P,11.))
        {
            const FVector2D XY(Cell%Samples,Cell/Samples);
            const double D=FVector2D::Distance(XY,P);
            const double Cone=HeightM*FMath::Max(0.,1.-D/Radius);
            Original[Cell]=FMath::Lerp(Datum(P,Start.Z,Ford),double(Original[Cell]),FMath::SmoothStep(7.,11.,D))+Cone;
            if (D <= 8.) CampaignCourse.Add(Cell,.28f);
            Stock+=Cone;
        }
        Piles.Add({P,Radius,HeightM,Earthwork::Material::Gravel,Stock});
    }
    Heights=Original;
    for(auto& Page:SurfacePages) Page.Tag=INDEX_NONE;
}

double AMudTerrain::RoadCover(FVector2D Point, double& Packing) const
{
    const int32 Cell=Index(FMath::RoundToInt(Point.X),FMath::RoundToInt(Point.Y));
    Packing=0.;
    if (const auto* Col=Changed.Find(Cell))
    {
        double Depth=0.;
        for (auto L=Col->Layers.rbegin(); L!=Col->Layers.rend() && Earthwork::IsAggregate(L->Type); ++L)
        {
            const double H=L->Height(Col->Area);
            Packing+=L->Packing*H;
            Depth+=H;
        }
        if (Depth>0.) Packing/=Depth;
        return Depth;
    }
    const double Depth=FMath::Max(0.f,CampaignCourse.FindRef(Cell));
    if (Depth>0.) Packing=.65;
    return Depth;
}

namespace ValleyRoute
{
FString Requirements(int32 I)
{
    switch (I)
    {
        case 0: return TEXT("Plan yta 8 × 8 m, högst 45 cm höjdskillnad. Anslutning 4 m bred.");
        case 1: return TEXT("4 m fri väg och sväng till gruset. Högst 21 % lutning över 4 m och 16 % tvärfall.");
        case 2: return TEXT("Minst 14 cm grus eller kross över 4 × 8 m. Packa båda hjulspåren till 3 %.");
        case 3: return TEXT("Båda tillfarterna körbara. Minst 4 m brett vad, högst 24 cm vattendjup.");
        case 4: return TEXT("4 m körbana, högst 21 % lutning och 16 % tvärfall. Välj spår ±5 m.");
        case 5: return TEXT("Fri vändyta 20 × 20 m. Högst 60 cm höjdskillnad och jämn infart.");
        default: return TEXT("Sammanhängande väg med minst 4 m fri bredd, inklusive kurvor och anslutningar.");
    }
}

namespace
{
struct FInspection
{
    FSurvey Survey;
    int32 Total=0, Good=0;
    bool SectionReady=true;
    void Check(bool OK, FVector2D At, const TCHAR* Tip, const TCHAR* Unit, double Value)
    {
        if (OK) return;
        SectionReady=false;
        if (!Survey.Hint.IsEmpty()) return;
        Survey.Problem=At;
        Survey.Hint=Tip;
        Survey.Reading=FString::Printf(TEXT("%.0f %s"),Value,Unit);
    }
    // Count usable sections, not independent samples of an unusable section.
    // A yard counts as much as its approach, whichever is completed first.
    void FinishSection(int32 Weight=1)
    {
        Total+=Weight;
        if (SectionReady) Good+=Weight;
        SectionReady=true;
    }
    FSurvey Result(FVector2D Goal)
    {
        Survey.Ready=Good==Total && Total>0;
        Survey.Percent=Total ? 100*Good/Total : 0;
        if (Survey.Ready)
        {
            Survey.Problem=Goal;
            Survey.Hint=TEXT("Underlaget är klart.");
            Survey.Reading=TEXT("Godkänd profil");
        }
        return Survey;
    }
};

void InspectYard(AMudTerrain& T, FInspection& S, int32 I)
{
    const auto& Yard=Site(I);
    const int32 Radius=FMath::RoundToInt(Yard.Width*.5);
    double Top=-BIG_NUMBER, Bottom=BIG_NUMBER, MaxStep=0.;
    FVector2D High=Yard.Center, Low=Yard.Center, Edge=Yard.Center;
    for (int32 X=-Radius; X<=Radius; ++X)
        for (int32 Y=-Radius; Y<=Radius; ++Y)
        {
            const FVector2D P=Yard.Center+FVector2D(X,Y);
            const double Z=T.Height(P);
            if (Z>Top) { Top=Z; High=P; }
            if (Z<Bottom) { Bottom=Z; Low=P; }
            const double Step=FMath::Max(X>-Radius?FMath::Abs(Z-T.Height(P-FVector2D(1,0))):0.,
                Y>-Radius?FMath::Abs(Z-T.Height(P-FVector2D(0,1))):0.);
            if (Step>MaxStep) { MaxStep=Step; Edge=P; }
            if (!(X%2) && !(Y%2) && T.HitsTree(P,1.42,false))
                S.Check(false,P,TEXT("Röj hindret på arbetsytan."),TEXT("m fri yta krävs"),Yard.Width);
        }
    const bool Raise=Top+Bottom < 2.*T.Height(Yard.Entry);
    S.Check(Top-Bottom <= (I==0?.45:.60),Raise?Low:High,
        Raise?TEXT("Fyll svackan på arbetsytan."):TEXT("Schakta av höjden på arbetsytan."),
        TEXT("cm höjdskillnad"),(Top-Bottom)*100.);
    S.Check(MaxStep<=.32,Edge,TEXT("Jämna ut kanten på arbetsytan."),TEXT("cm kant"),MaxStep*100.);
    S.FinishSection(FMath::RoundToInt(Yard.Entry.Y-Yard.Exit.Y)+1);
}

// Probe the full four-metre swept strip, including the low shoulder, both
// wheel paths, and the strip between the axles where the belly can ground.
void InspectLine(AMudTerrain& T, FInspection& S, const TArray<FVector2D>& Line, int32 I)
{
    double TrackPacking[2]={}, TrackLength=0.;
    double Z[5][5]={};
    for (int32 J=0; J<Line.Num(); ++J)
    {
        const auto P=Line[J];
        const auto D=(Line[FMath::Min(J+1,Line.Num()-1)]-Line[FMath::Max(0,J-1)]).GetSafeNormal();
        const FVector2D Side(-D.Y,D.X);
        const bool Core=I==2 && FMath::Abs(P.Y-Site(2).Center.Y)<=4.;
        double Depth=0., Grade=0., Step=0., Peak=0., Lowest=BIG_NUMBER, MinGrip=1., Sink=0.;
        FVector2D Shallow=P;
        auto& Row=Z[J%5];
        for (int32 K=0; K<5; ++K)
        {
            const FVector2D Q=P+Side*(K-2.);
            Row[K]=T.Height(Q);
            Depth=FMath::Max(Depth,T.WaterDepth(Q));
            if (K>0) Step=FMath::Max(Step,FMath::Abs(Row[K]-Row[K-1]));
            if (J>0) Step=FMath::Max(Step,FMath::Abs(Row[K]-Z[(J+4)%5][K]));
            if (J>=4)
            {
                Grade=FMath::Max(Grade,FMath::Abs(Row[K]-Z[(J+1)%5][K])/FVector2D::Distance(P,Line[J-4]));
                Peak=FMath::Max(Peak,Z[(J+3)%5][K]-.5*(Row[K]+Z[(J+1)%5][K]));
            }
            if (Core)
            {
                double Pack;
                const double Cover=T.RoadCover(Q,Pack);
                if (Cover<Lowest) { Lowest=Cover; Shallow=Q; }
                if (K==1 || K==3) TrackPacking[K/2]+=Pack;
            }
            if (K==1 || K==3)
            {
                MinGrip=FMath::Min(MinGrip,T.Grip(Q));
                Sink=FMath::Max(Sink,T.ContactSink(Q,false,.375));
            }
        }
        if (Core)
        {
            ++TrackLength;
            S.Check(Lowest>=.14,Shallow,TEXT("Lägg grus eller kross över den mjuka remsan."),TEXT("cm bärlager"),Lowest*100.);
        }
        const double Cross=FMath::Abs(Row[4]-Row[0])*.25;
        const double Ridge=Row[2]-.5*(Row[1]+Row[3]);
        S.Check(!T.HitsTree(P,2.,false),P,TEXT("Röj hindret från körbanan."),TEXT("m fri bredd krävs"),4.);
        S.Check(Depth<=.24,P,TEXT("Fyll vadets djupaste del med grus."),TEXT("cm vatten"),Depth*100.);
        S.Check(Cross<=.16,P,TEXT("Bredda och jämna till vägens låga sida."),TEXT("% tvärfall"),Cross*100.);
        const TCHAR* Tip=I==3 ? (P.Y>1341.?TEXT("Jämna ut södra tillfarten."):TEXT("Jämna ut norra tillfarten.")) :
            I==1 ? (P.Y<1570.?TEXT("Jämna ut svängen in till gruset."):TEXT("Schakta undan raset längs hela vägbredden."))
            : TEXT("Jämna ut den branta övergången.");
        S.Check(Grade<=.21,Line[FMath::Max(0,J-2)],Tip,TEXT("% lutning"),Grade*100.);
        S.Check(Step<=.35,P,Tip,TEXT("cm kant"),Step*100.);
        S.Check(Peak<=.30 && Ridge<=.27,Peak>.30?Line[J-2]:P,TEXT("Ta bort krönet där underredet kan ta i."),
            TEXT("cm uppstick"),FMath::Max(Peak,Ridge)*100.);
        S.Check(MinGrip>=.23 && Sink<=.135,P,TEXT("Förstärk hjulspåren med bärande material."),TEXT("% grepp"),MinGrip*100.);
        S.FinishSection();
    }
    if (TrackLength>0.)
    {
        const double Packing=FMath::Min(TrackPacking[0],TrackPacking[1])/TrackLength;
        const auto Point=Site(2).Center+FVector2D(TrackPacking[0]<TrackPacking[1]?-1.:1.,0.);
        S.Check(Packing>=.03,Point,TEXT("Packa båda spåren med upprepade överfarter."),TEXT("% packning"),Packing*100.);
        S.FinishSection(FMath::RoundToInt(TrackLength));
    }
}
}

FSurvey Inspect(AMudTerrain& T,int32 I)
{
    const auto& Area=Site(I);
    if (I==6)
    {
        FInspection S;
        const auto Route=Path();
        TArray<FVector2D> Segment;
        for (const auto& P : Route)
        {
            if (P.Y>=1629 || (P.Y<=1555 && P.Y>=1522) || (P.Y<=1498 && P.Y>=1357))
                Segment.Add(P);
            else if (!Segment.IsEmpty())
            {
                InspectLine(T,S,Segment,I);
                Segment.Reset();
            }
        }
        return S.Result(Area.Exit);
    }
    FSurvey Best;
    for (const double Offset : {0.,3.,-3.,5.,-5.,2.,-2.})
    {
        TArray<FVector2D> Track;
        for (int32 Y=FMath::RoundToInt(Area.Entry.Y); Y>=Area.Exit.Y; --Y)
            Track.Add(FVector2D(Area.Center.X+Shift(Y,Offset),Y));
        FInspection S;
        if (I==0 || I==5) InspectYard(T,S,I);
        InspectLine(T,S,Track,I);
        if (I==1)
        {
            // The through route misses the useful face of the gravel pile.
            // Follow a 13 m radius turn into loading range and check both
            // shoulders so parking spoil here cannot fake access to stock.
            TArray<FVector2D> Approach;
            for (int32 J=0; J<=21; ++J)
            {
                const double Angle=J*UE_DOUBLE_PI/42.;
                Approach.Add(FVector2D(142.+13.*FMath::Cos(Angle), 1568.-13.*FMath::Sin(Angle)));
            }
            InspectLine(T,S,Approach,I);
        }
        const auto Candidate=S.Result(Area.Center);
        if (Candidate.Ready || I!=4) return Candidate;
        if (Best.Hint.IsEmpty() || Candidate.Percent>Best.Percent) Best=Candidate;
    }
    return Best;
}
}

void AMudTerrain::PrepareCampaignTest(int32 SiteIndex, bool Alternative)
{
    using namespace ValleyRoute;
    using namespace Earthwork;
    if (!bCampaignRoute || SiteIndex<0 || SiteIndex>5) return;
    const auto& Area=Site(SiteIndex);
    const double Ford=CreekAt(300.).Z+.15;
    const double Offset=Alternative && SiteIndex==4 ? 3. : 0.;
    const int32 Radius=SiteIndex==5?11:SiteIndex==0?4:3;
    const int32 Stop=SiteIndex==5 ? 1244 : FMath::RoundToInt(Area.Exit.Y);
    // Keep an actual spoil inventory. A deficit comes from a finite gravel
    // stockpile, surplus ends on a shoulder away from the working strip.
    struct FFill { FVector2D Point; double Target; };
    TArray<FFill> Fill;
    Load Surplus;
    for (int32 Y=FMath::RoundToInt(Area.Entry.Y); Y>=Stop; --Y)
    {
        const int32 X0=FMath::RoundToInt(Area.Center.X+Shift(Y,Offset));
        for (int32 X=X0-Radius; X<=X0+Radius; ++X)
        {
            const FVector2D P(X,Y);
            const bool Core=SiteIndex==2 && FMath::Abs(Y-1510)<=5;
            const double Target=Datum(P,Start.Z,Ford);
            const double Floor=Target-(Core?.23:0.);
            if (Height(P)>Floor+.001) Surplus.Receive(Excavate(P,.49,100.,Floor));
            if (Height(P)<Target-.001) Fill.Add({P,Target});
        }
    }
    const auto& Pit=Piles[0];
    for (const auto& Job:Fill)
    {
        const double Need=FMath::Max(0.,Job.Target-Height(Job.Point));
        Load Material=SiteIndex==2?Load{}:Surplus.Take(Need);
        if (Material.Volume()<Need)
            Material.Receive(DrawFromPile(Pit,Pit.Center,Need-Material.Volume()));
        Deposit(Job.Point,.49,Material);
        if (SiteIndex==2)
        {
            const int32 Cell=Index(int32(Job.Point.X),int32(Job.Point.Y));
            Edit(Cell).Compact(.28,Wetness(Job.Point));
            UpdateCell(Cell);
        }
    }
    if (Surplus.Volume()>0.)
        Deposit(Area.Center+FVector2D(SiteIndex==5?21.:12.,0.),4.,Surplus);
    for (int32 Tick=0; Tick<600 && ActiveSoilCells(); ++Tick) AdvanceSoil(1./60.);
}
