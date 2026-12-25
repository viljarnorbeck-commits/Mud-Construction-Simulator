# Markarbete och körfysik i Valley

**F10** visar grepp, sjunkdjup, slirning, tillgänglig dragkraft, redskapsmotstånd, kontakt under chassit, skärhöjd och flyttad volym per steg. På D6 visar lastvärdet massan framför bladet. **V** växlar automatisk bladhöjd och **G** växlar mellan schaktning och utjämning. Vid stort skärmotstånd går det att lyfta bladet och backa. Vid djup lera behövs bärigare material. [Dirt Town Demo](https://store.steampowered.com/app/5471710/Dirt_Town_Demo/) var referens för arbetsgången att först förbättra vägen, sedan köra med last.

## Modell och gränser

- Maskiner och redskap använder 60 fysiksteg/s. Reglagen integreras över steget. Efter en bildtid över 250 ms begränsas ikappkörningen. Däckens respektive bandens stöd styr lutning och belastning. Lastens höjd och läge påverkar stöd, bromsning och vältrisk.
- Den gamla fartgränsen för schaktning kunde lämna D6 med bladkontakt utan bearbetning vid krypkörning. Skär och motstånd mäts nu i 12 remsor längs samma blad. Framdrivning och hydraulrörelse ger ett svep. Vid stopp kan jorden ge efter en begränsad sträcka. Jordkilen ger skärmotstånd och räknas separat från lyft last.
- Skopan behöver röra sig skärande i materialet. Flaket kan fånga material under rörelse. En portion bokförs i mark, redskap, luft eller flak. Partiklar är dekorativa. Markmodellen använder meter, m², m³ och ton. Unreal-geometri anges i cm. Höjdändring är ändrad bulkvolym delad med cellarea. Packning ändrar bulkvolymen vid bibehållen massa. Instabila lager omfördelas lokalt efter material, väta och packning.
- Befintlig värld och höjddata behålls. Sparformat v3 får ett valfritt fält `motion` v1 för bland annat flak, blad och vältning. Läsaren accepterar äldre v3 och v2. Kör prov i separata profiler.
- Fördefinierade gränser i SoilValidation per material är 10⁻⁶ t absolut och 10⁻⁸ relativt. DynamicsValidation jämför 2 cm position, 0,02 m/s fart, 0,001 m³ bearbetad volym, 2 mm höjd och 10⁻⁵ t massbalans.

## Reproducerbara prov i Unreal 5.7.4

Kör från projektroten i PowerShell med nya utdatakataloger. De sju scenarierna kör spelkoden utan rendering. Bildserien kör separat med rendering.

```powershell
./tools/build-windows.ps1 -Target Editor
./tools/verify-valley.ps1 -Output Saved/ValleyPhysics
./tools/render-material-review.ps1 -Work -Offscreen -Width 960 -Height 540 -Output Saved/ValleyImages
./tools/build-windows.ps1 -Target Game
```

| Prov | Uppmätt med spelkoden |
|---|---|
| A–C. Blad och lastmotstånd | 9,392 m höjt och 4,248 m sänkt på plan mark. 0,005923 m³ även vid krypfart. D6 körde 30,06 m över småhögar. Motståndet ökade från 98,88 till 153,76 kN vid överlast. Maskinen stannade och backade därefter 3,014 m. Alla fyra kombinationer av ±25° vinkel och ±8° sidolutning gav rätt fall. |
| D. FMX | Bromssträcka från 4 m/s var 1,152 m tom och 1,938 m med 16 m³ grus. Lasten sänkte farten på 9 % motlut. Båda fastnade i våt lera, sjunkdjup 0,50 respektive 0,57 m. På 61 % tvärfall välte en fixerad last med flaket vid 47°, stabil med sänkt flak. Största höjdsteg 3,34 cm. |
| E–F. Lastkedja | Stilla grävare tog 0,725 m³ med skoprörelse. Enbart sänkning gav 0. L120H lastade 1,317 m³ i vardera A30G och FMX. Efter 4,45 respektive 4,61 m tippades hela mängden. Båda tog emot 0,200 m³ i rörelse. Även överfyllning och sparning med material i luften provades. |
| G. Passage | Samma lastade FMX tog sig 0 och sedan 58,020 m. Provet påskyndar grovschakt och bulkfyllning via markens materialbokföring. Det kör sedan lastning, 16,079 m transport, tippning, D6-utjämning, omladdning och passage med spelkoden. |
| H–I. Balans och återläsning | Största avvikelse per material i SoilValidation var 9,92 × 10⁻¹⁴ t eller mindre, relativt 2,67 × 10⁻¹⁵ eller mindre. TerrainAudit hittade inga lodräta eller degenererade trianglar i granskade ytor, inga avvikande materialskarvar och inget mätbart höjdfel. Trädets gamla rotpunkt blev fri efter fällning. |
| J. Tidsstyrda indata | 30, 60, 120 bilder/s samt en serie med 100 ms långa bildrutor gav 300 steg, 2,89148 m förflyttning i X och 13,356888 m³ sammanlagt arbete inklusive omflyttningar. Detta är simulerade bildtider. |

De 12 fristående C++-proven kördes med MSVC. På Linux finns `tools/run-physics-tests.sh`. Båda världstesterna kördes med Node (`tests/earthworks-world.mjs`, `tests/highlands-world.mjs`).

## Renderad kontroll

I den skriptade bildserien lastades 1,5817 m³. Samma mängd nådde flaket, transporten var 14,667 m och återläsningen av 4 218 markprov gav 0,00000000 m största höjdskillnad. Bilderna visar D6 i två lägen, upptag, lastning, transport, tippning, utjämning och vadet.

![Arbetskedjan i Valley](qa/physics-work.jpg)

### Spelfönster i Windows

Jag startade Win64 Shipping `0.1.1-a95028c734` med separat testprofil i 1440 × 810. Jag slog på F10, grävde med EC300E, sparade med F5, tippade med I och återställde skoplasten med F9. Jag växlade med Tab, körde A30G, FMX och L120H och provade piltangenter för flak och lyftarm. På D6 vinklade och sänkte jag bladet, schaktade tills jordkilen bromsade maskinen, höjde bladet, körde vidare och jämnade ut med G och V. Jag granskade körningen utifrån och från hytten. Esc och musklick på **Spara och avsluta** lämnade en värld med 799 celler registrerade i sparfilen, 0,726 m³ kvar i grävaren och D6 i utjämningsläge. Överföring till båda flaken och hela vägprovet verifierades genom de skriptade körningarna ovan.

Spelet återläste även en isolerad kopia av en äldre v3-värld. Originalets SHA-256 var oförändrad. Alla 140 genererade resurser fanns i paketeringens manifest. Unreal loggade tre ospecificerade `Condition failed` före motorinitiering. Paketeringen slutfördes med noll cook-fel och fyra varningar om tillfälliga kataloger.

## Prestanda under arbete

Tre varv i två processer, Quality, 1920 × 1080 även internt, RTX 4070 Laptop 8 GB, drivrutin 621.47. NVIDIA angav 20 W tillämpad effektgräns, 60 W standard, 100 % GPU och aktiv effektbegränsning vid avläsning på nätström. Inga systeminställningar ändrades. Högsta uppmätta minnesanvändning på grafikkortet var 3 941 MiB för hela systemet.

```powershell
./tools/measure-valley.ps1 -Package Dist/0.1.1-a95028c734/Windows -Output Saved/ValleyPerf -Preset Quality -Seconds 10 -Approach -Passes 2
```

Byt paketkatalog till sökvägen från ditt bygge. Kör även med en ny utdatakatalog och `-Passes 1` för motsvarande tre varv. Spelet renderades utanför skärmen. Tre sekunder av tio per scen undantogs för uppvärmning. [Mätvärden per varv](qa/physics-performance.csv).

| Scen | FPS | P99 ms | Speltråd ms | GPU ms | Terränguppdatering ms |
|---|---:|---:|---:|---:|---:|
| Körning | 20,10 | 144,29 | 24,96 | 45,42 | 20,91 |
| Skog | 16,13 | 187,78 | 14,38 | 60,74 | 9,61 |
| Vad | 11,62 | 223,56 | 48,68 | 77,19 | 42,64 |
| Schaktning | 15,98 | 159,01 | 14,32 | 58,12 | 9,44 |

Totalt 1 347 bildrutor, 15,95 FPS, P99 196,61 ms. Schaktningen varierade mellan 9,10 och 21,38 FPS per varv. GPU-tiden var högst vid vadet. Terränguppdateringen där kostade samtidigt 21–65 ms per bildruta i varvsmedel. Den omfattar bland annat mesh, vatten, vegetation och detaljnivåer. Det separata mätvärdet för senaste sättningssteget var i snitt 0,014 ms vid vadet. CPU och GPU kan överlappa. Exakt andel per del i terränguppdateringen är inte isolerad. Den lokala markberäkningen ligger kvar på CPU. Korta tester bekräftar varken långtidsprestanda eller 120 FPS.
