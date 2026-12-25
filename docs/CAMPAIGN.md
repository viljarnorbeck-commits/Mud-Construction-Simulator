# Vägen genom dalen

Efter regnen har din firma fått uppdraget att återställa vägen. Maja samordnar arbetsplatserna. Erik ansvarar för att leden fungerar med tung trafik. Vägförslaget är cirka 468 m långt från depån till den övre planen.

## Starta och fortsätt

Öppna spelets vanliga Windows-program. Standardvärlden använder profilen `earthworks-v4-42-maja1`. Första gången står du i en Cat D6 med utjämning vald. **Tryck V, låt bladet gå ned och kör rakt fram med W.** För jorden över krönet och ned i svackan. Stanna när Maja bekräftar jobbet. Inför djupare skär kan du växla arbetssätt med G. Vid motstånd kan du lyfta bladet och ta ett nytt skär.

| Spel | Tangentbord | Spelkontroll |
|---|---|---|
| Sänk eller höj bladet | V | X |
| Kör framåt | W | Höger avtryckare |
| Uppdragsbok | O | Styrkors vänster |
| Välj och följ | Upp/ned, Enter eller klick | Styrkors eller vänster spak, A |
| Karta | 9 | View |
| Arbetslinjer | H | Meny |
| Byt maskin | Tab | Styrkors höger |
| Lasta vid upplag | R | Styrkors upp |
| Tippa | I | B |
| Ny kampanj i boken | N | Y |

Välj ett öppet eller tidigare avklarat uppdrag för att visa det på kartan. Krysset visar var det återstår arbete eller var nästa provkörning börjar. Den gula linjen är ett vägförslag. När du nått sista målet kan du fortsätta i samma värld.

Vid raset kan ett djupt skär stoppa D6. Lyft med uppåtpilen, ta grundare skär och sprid massorna med I. Knappen 3 slår på och av farthållaren. Justera farten med 1 och 2. Att D6 kommer över krönet är bara första steget. Kontrollera kanten i uppdragsboken innan du hämtar lastbilen.

F5 sparar och F9 läser in den senaste sparningen. Spelet sparar automatiskt efter ett kapitel och var femte minut. Det fortsätter vid nästa start. **Ny kampanj** kräver bekräftelse och flyttar föregående kampanj till `Valley-<id>.json` bredvid den nya sparfilen. Tidigare frispel finns kvar i en egen profil. Starta samma program med `-MudFreePlay` för den världen. Vanliga sparningar ligger i `%LOCALAPPDATA%/MudConstructionSimulator/Profiles`.

![Uppdragsboken med första uppdraget valt](qa/campaign-journal.jpg)

## Arbeten och godkännande

| Arbete | Kontroll |
|---|---|
| 1. Få igång startdepån | Ansluten 8 × 8 m arbetsyta, högst 45 cm höjdskillnad. |
| 2. Öppna materialvägen | Schakta raset och håll infarten till gruset fri. Även lastsvängen med 13 m radie mäts. Provkör med FMX eller A30G. |
| 3. Förstärk den mjuka sträckan | Över minst 4 × 8 m krävs 14 cm grus eller kross, minst 3 % packning i båda hjulspåren och en provkörning med minst 6 m³ last. |
| 4. Gör bäckpassagen körbar | Jämna till båda tillfarterna. Håll vattendjupet inom 24 cm över en 4 m bred passage och provkör. Ett mindre grusupplag ligger söder om bäcken. |
| 5. Bygg vägen uppför sluttningen | Välj en sammanhängande linje. Kontroll av sju möjliga stråk inom ±5 m från vägförslaget, följd av provkörning. |
| 6. Förbered övre arbetsplatsen | Ansluten vänd- och lossningsyta 20 × 20 m med högst 60 cm höjdskillnad. |
| 7. Kör den första leveransen | Vid depån lastar R upp till 6,5 m³ nytt grus i FMX. Följ leden, kör in på planen och tippa minst 6 m³ inom 8 m från målet. |

Vägproven följer hela tvärsektioner, höjdskillnader mellan hjul och mitt, lutning över fyra meter, vatten, grepp, nedsjunkning och hinder. Kör norrut från infarten genom mitten till utfarten för varje prov. Du kan göra arbeten i förväg. Tidigare godkännanden ligger kvar även när leden behöver repareras. Inför sista lossningen kontrolleras även vändytan. Grushögen som levereras får sedan ligga kvar där.

För slutleveransen får grus en identitet när det kommer i flaket i depåområdet. Den följer last, rörelse genom kontrollsektioner, utflöde, fångat spill och andelen grus som faktiskt träffar varje markcell. Återställning av FMX avbryter körningen. Tidigare dellass kan inte läggas ihop genom att köra om. Återvänd med tomt flak om ett försök misslyckas.

## Teknik och prov

`MudCampaignStory.cpp` innehåller stabila id:n och dialog. `MudCampaignTerrain.cpp` definierar skador, vägförslag, kontroller och krav. `MudCampaign.cpp` och `DeliveryTrip.h` hanterar framsteg. `MudCampaignHUD.cpp` och `MudCampaignMenu.cpp` visar dem. Kampanjdata har eget versionsnummer i världens sparfil. Terräng och fordon återställs innan det aktuella skicket beräknas. Granskningen använder ändringsräknare per delsträcka och en periodisk ommätning.

Kör från projektroten. Använd nya utdatasökvägar.

```powershell
./tools/build-windows.ps1 -Target Editor
./tools/verify-valley.ps1 -Output Saved/ValleyChecks
./tools/review-campaign.ps1 -Output Saved/StoryReview -Width 1280
./tools/review-campaign.ps1 -Output Saved/JournalHD -Tests JournalValidation -Width 1920
```

- **CampaignValidation** startar med sex underkända arbetsplatser, provar D6 från start, alternativ väg i backen och skador på tidigare godkänd väg och platå. Den sparar under provkörning, mellan kapitel, under leveransen, med 0,0305 m³ i luften och efter avslut. Provlasten räknades som 0 m³ levererat. Den riktiga leveransen gav 6,49996 m³ i målzonen. `Trial.json`, `Dispatch.json` och `Arrival.json` i testets `Saved/CrossingTest` kan kopieras som `Valley.json` till en separat testprofil för interaktiv kontroll.
- **JournalValidation** skickar syntetiska mus-, tangentbords- och handkontrollhändelser till Slate i det renderade spelet. Den kontrollerar bland annat fokus, stoppad maskin, låsning, val och avbruten omstart. Två kapitel görs tillfälligt tillgängliga under själva valprovet.
- **CampaignTour** är en skriptad grafisk genomgång. Den kör D6 på gården och FMX längs leden två gånger via spelets reglage. Grovarbetet för uppdrag 2–6 byggs med testverktyg som använder schaktning, fyllning, packning och material från upplaget. Maskinerna ställs i ordning mellan körningarna. Den manuella provkörningen är separat. Bildserien använder simulerad tid och är inget prestandatest.

![Start, karta, schaktning, provkörning, vad, stigning och leverans i den skriptade genomgången](qa/campaign-route.jpg)

## Provkörning av Windows-versionen

Jag provade Win64 Shipping `0.1.1-b9bc506580` med kvalitetsprofilen i 1440 × 810. Båda körningarna använde separata testprofiler.

- På ny mark visade uppdragsboken 65 cm höjdskillnad. Jag valde ett låst uppdrag med musen, gick tillbaka med piltangent och öppnade kartan. Jag sänkte bladet med V och körde med farthållaren på 3. Maja godkände gården och vägvisningen bytte till raset. Där stannade D6 i ett djupt skär. Jag höjde bladet, schaktade och provade F5 och F9 med 5,13 m³ framför bladet. Spelet visade fortfarande en 42 cm kant som behövde åtgärdas. Ny kampanj arkiverade kapitel två i en egen fil. Jag sparade och avslutade från pausmenyn.
- Från provets `Arrival.json` valde jag den tidigare stigningen och återgick till leveransen. Jag tippade 6,5 m³ med I. Efter F9 låg högen kvar, flaket var tomt och 7 av 7 var klara. Jag dolde markeringarna, bytte till L120H med Tab och sänkte skopan. Efter avslut innehöll sparfilen `finished` och den valda maskinen.
- Jag har inte byggt hela sträckan i kapitel 2–6 för hand eller provat en fysisk handkontroll. Det återstår att bedöma tidsåtgång och svårighetsgrad för en hel sådan genomspelning.

Alla 13 C++-prov, två världskontroller och åtta Unreal-scenarier gick igenom. Hjullastaren överförde 1,317 m³ till både FMX och A30G i separata prov. Samtliga 140 genererade resurser fanns i paketets manifest. Editorn loggade tre ospecificerade `Condition failed` före motorstart, även i förra bygget. Paketeringens cook-steg rapporterade noll fel och fyra varningar om tillfälliga kataloger.
