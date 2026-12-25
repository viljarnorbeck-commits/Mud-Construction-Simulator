#include "MudCampaign.h"

// Id is the persistence key. Names and dialogue can change independently.
const FMudBrief& MudBrief(int32 Index)
{
    static const FMudBrief Briefs[] = {
        {
            TEXT("yard"), TEXT("Få igång startdepån"), TEXT("Maja"),
            TEXT("Regnet tog vägen genom dalen. Din firma får börja här på gården. Vi måste få ut maskinerna innan vi kan hjälpa arbetslaget längre upp."),
            TEXT("Skjut jord från krönet till svackan med din D6. Jämna till gården och utfarten."),
            TEXT("Nu kommer vi ut med maskinerna. Nästa jobb är att röja vägen till gruset.")
        },
        {
            TEXT("quarry"), TEXT("Öppna materialvägen"), TEXT("Erik"),
            TEXT("Ett ras har stängt vägen till upplaget. Jag behöver en jämn infart så att dumpern kan ta sig dit och hämta grus."),
            TEXT("Schakta bort raset. Använd massorna för att jämna ut båda ändarna och provkör hela vägen."),
            TEXT("Nu når vi upplaget med tung trafik. Vi behöver gruset på den blöta sträckan längre fram.")
        },
        {
            TEXT("clay"), TEXT("Förstärk den mjuka sträckan"), TEXT("Erik"),
            TEXT("En tom bil kan ta sig över leran, men hjulen sjunker när vi kör med last. Vi måste få vägen att bära innan vi kör grus till bäcken."),
            TEXT("Lägg grus över hela vägbredden. Jämna till och packa båda hjulspåren med flera överfarter. Provkör med last."),
            TEXT("Vägen bär med last. Nu kan vi ta med grus ända fram till bäcken.")
        },
        {
            TEXT("ford"), TEXT("Gör bäckpassagen körbar"), TEXT("Maja"),
            TEXT("Vattnet har skurit ur båda stränderna. Om vi bara fyller mitten slår bilen i kanten på väg upp."),
            TEXT("Forma mjuka tillfarter på båda sidor. Fyll där det är för djupt och provkör hela vadet."),
            TEXT("Vi har en körbar passage över bäcken. På andra sidan börjar den branta stigningen.")
        },
        {
            TEXT("ascent"), TEXT("Bygg vägen uppför sluttningen"), TEXT("Erik"),
            TEXT("Rakt upp blir det för brant. Välj en linje där vi kan hålla farten och där bakhjulen får plats genom kurvorna."),
            TEXT("Skär in i högsidan och bygg upp lågsidan med massorna. Bredda kurvorna och provkör uppför."),
            TEXT("Vi kommer upp med transporterna. Nu saknas bara en plats där vi kan vända och lossa.")
        },
        {
            TEXT("plateau"), TEXT("Förbered övre arbetsplatsen"), TEXT("Maja"),
            TEXT("Arbetslaget väntar på första lasset. Där uppe lutar marken och det är för trångt för att vända en lastbil."),
            TEXT("Bygg en plan avlastningsyta med jämn infart. Flytta undan högar som tar plats i svängen."),
            TEXT("Här kan vi både vända och tippa. Erik har beställt den första grusleveransen från depån.")
        },
        {
            TEXT("delivery"), TEXT("Kör den första leveransen"), TEXT("Erik"),
            TEXT("Nu sätter vi hela leden på prov. Hämta grus med lastbilen vid depån och följ vägen du byggt ända till arbetslaget."),
            TEXT("Lasta grus i din FMX vid startdepån. Kör hela leden i ordning och tippa på den övre arbetsplatsen."),
            TEXT("Gruset är framme och dalvägen är öppen igen. Arbetslaget är igång. Du kan fortsätta arbeta fritt.")
        }
    };
    return Briefs[FMath::Clamp(Index,0,static_cast<int32>(UE_ARRAY_COUNT(Briefs))-1)];
}
