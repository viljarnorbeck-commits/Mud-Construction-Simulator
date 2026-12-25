# Visuell uppgradering av Valley

Se [material och ljus i Valley](#material-och-ljus-i-valley) för de senaste spelbilderna, inställningarna och mätningarna. [Slutkontrollen i Windows](#slutkontroll-i-windows) längre ned gäller ett tidigare bygge med en annan grafikdrivrutin.

Målet är att kunna läsa skärdjup, fukt, last och markkontakt från förarens vanliga avstånd. Utgå från samma dal, maskinmått och deformerbara mark i varje steg.

## Material och ljus i Valley

Välj **F8** för högsta kvalitet med 100 % intern upplösning. **L** växlar arbetsbelysningen på den valda maskinen. Varje maskin sparar sitt eget läge. En äldre sparfil utan fältet `workLights` startar med lamporna släckta.

| Område | Så fungerar det i spelet |
| --- | --- |
| Brus, normaler och råhet | Markens större färgfält, materialgränser och fina korn ligger i världskoordinater. Spår, schakt, packning och fukt styr ytan även efter arbete. Stenar projiceras från tre håll. Bark och fordonsdelar använder lokala UV-koordinater. Normalerna filtreras i BC5 och råhet läses linjärt. Små detaljer tonas ned med avståndet. |
| Skymning och mjuka skuggor | Materialen dämpar indirekt ljus i små fördjupningar. SSGI hanterar större former. SSAO har 46 cm radie när reservvägen används. Solens vinkelstorlek är 1,08°. F8 använder virtuella skuggkartor med 8 strålar och 6 prov per stråle, plus korta kontaktskuggor på maskinerna. |
| Ljusgenomsläpp och kantljus | Gräs och kronor använder Two Sided Foliage. Lack, glas och vatten får vinkelberoende reflexer från Unreals materialmodell. Glasets täthet ökar vid sned sikt genom rutan. |
| Vattenreflexer | UE 5.7.4:s deferred-väg för Single Layer Water saknar ett steg för plana reflexer i `SingleLayerWaterRendering.cpp` och `SingleLayerWaterComposite.usf`. Vattnet använder tidsfiltrerade skärmreflexer, himmelsljus, strömstyrda normaler och absorption. Föremål utanför bilden kan saknas i reflexen. |
| Ljus på botten | `MudWaterLight.cpp` uppdaterar vattennivå och grumlighet i ett lokalt fält på 96 × 96 m. En ljusfunktion på solen jämför vattenytan med mottagarens aktuella höjd. Två rörliga mönster tonas ned i skugga, i grumligt vatten och på djupet. Jämför med startflaggan `-MudNoCaustics`. |
| Luft och lampor | F8 har volymdimma ut till 145 m med 12 pixlar per cell och 96 djupsteg. F4 och F7 behåller höjddimman. Exponeringen är låst med +0,28 EV kompensation. Bländningens styrka är 0,235 med tröskel 1,35. Samma reglage styr ljuskäglor, lampglas och kontrollampa. |

### Granskning och mätningar

Jämför [arbetsplatsen](qa/optics-valley.jpg) och [omgivningen](qa/optics-environment.jpg). Vänster kolumn visar föregående paket, höger kolumn det nya ljuset. Båda använder samma kameror, 1280 × 720, F8, 100 % renderingsskala och TSR. SSGI höjdes från 2 till 3 och skärmreflexerna från 3 till 4. Hörn, grenar och en del berg är fortfarande kantiga på nära håll.

Kör `./tools/build-windows.ps1 -Target Game` från projektroten. Texturer, material och kartan återskapas före paketeringen. [Ytornas ursprung och användningsvillkor](../art/surfaces/SOURCES.md) omfattar även den genererade barken. Använd en ny utdatakatalog per prov.

```powershell
./tools/verify-valley.ps1 -Output Saved/VisualUpgrade/NextQA
./tools/render-material-review.ps1 -Lighting -Offscreen -Width 1280 -Height 720 -Output Saved/VisualUpgrade/NextLight
./tools/render-material-review.ps1 -Environment -Offscreen -Width 1280 -Height 720 -Output Saved/VisualUpgrade/NextWater
./tools/render-material-review.ps1 -Work -Offscreen -Width 960 -Height 540 -Output Saved/VisualUpgrade/NextWork
# Sätt $paket till Windows-katalogen från bygget.
./tools/measure-valley.ps1 -Package $paket -Preset Quality -Seconds 10 -Approach -Output Saved/Performance/NextQuality
./tools/measure-valley.ps1 -Package $paket -Preset Performance -Width 3840 -Seconds 10 -Approach -Output Saved/Performance/Next4K
```

[Arbetsföljden](qa/optics-work.jpg) visar två bladlägen, upptag, lastning, transport, tippning, utjämning och körning i vatten. Den kördes i spelet med skriptade reglage och omplacering mellan momenten. D6 sköt jord framför bladet. L120H tog upp 1,6573 m³, A30G tog emot lika mycket och körde 14,596 m. Efter tippning och planering sparades terrängen till disk, ändrades och laddades tillbaka. Alla 4 218 mätpunkter för höjd och vatten stämde och massfelet var under 0,000001 ton. Fallande material bildar fortfarande ibland rundade klumpar.

Sex Unreal-prov, tolv fristående C++-prov och båda världstesterna i Node gick igenom. Terrängprovet hittade inga lodräta eller degenererade trianglar i de granskade områdena. D6 körde 30,01 m över lösa högar och flyttade 42,24 m³ i det separata schaktprovet. Geometriprovet kontrollerade 17 340 bladlägen. Vid lastning av 1,236 m³ hade skopan minst 6,80 cm frigång mot A30G och 2,02 cm mot FMX. Vid södra vadet kom lastad FMX 0 m före åtgärd och 58,031 m efter omladdning av vägen. Större delen av vägfyllningen lades ut via terrängsystemet.

I miljöprovet följde vattenlinjen grävning och återfyllning (djup 0 → 1,60 → 0 m). Inga glipor hittades i 5 950 strandprov. Vid 28 cm djup syntes det rörliga ljusmönstret på solbelyst grus. Vid växling av effekten ändrades medelvärdet i grön kanal med cirka 8 av 255 steg på gruset och mindre än 0,1 steg i lastbilens skugga, på lera och på torr mark.

[Maskinernas ljus](qa/optics-light.jpg) visar D6 släckt och tänd, två förarvyer och övriga tre maskiner. Den mörka jämförelsen sänker enbart sol och himmelsljus i testet. D6 fick flyttade lampor för att undvika reflexer i motorhuven. Instrumentens belysta text använder samma kantberäkning som motorns RobotoDistanceField. De 70 registrerade arbetsbilderna hade identiska positioner, reglagevärden, last och exponering före och efter.

Windows-paketet `0.1.1-ea3e5cba1c` innehåller alla 140 genererade resurser enligt cook och paketeringslista. UE 5.7.4 rapporterade tre ospecificerade `Condition failed` innan kartan öppnades i editorn. Cook avslutades med noll fel och fyra varningar om städning av temporära mappar. Bilderna av arbetskedjan och miljön togs före den sista justeringen av instrumentens text. Alla 105 ljusbilder och prestandaproven kördes om i slutpaketet.

#### Bildtider i Windows

RTX 4070 Laptop, 8 188 MiB, drivrutin 621.47. DX12, renderat utan synligt fönster, ett varv med fyra scener à 10 sekunder. De första tre sekunderna i varje scen uteslöts. FPS är antalet bilder delat med deras sammanlagda tid. P99 är 99:e percentilen av samtliga uppmätta bildtider. Grafikminnet avser högsta avlästa värde på hela kortet under respektive körning. [Mätvärden per scen](qa/optics-performance.csv) visar även CPU- och GPU-tider.

| Paket och profil | Bild / intern upplösning | FPS | Medel / P99 | Grafikminne |
| --- | --- | ---: | ---: | ---: |
| F8 före (7ab1880a07) | 1920 × 1080 / 1920 × 1080 | 23,84 | 41,94 / 78,16 ms | 1 559 MiB |
| Ny F8 | 1920 × 1080 / 1920 × 1080 | 20,59 | 48,56 / 76,36 ms | 1 585 MiB |
| Ny F7 | 3840 × 2160 / 2240 × 1260 | 22,88 | 43,71 / 84,76 ms | 1 606 MiB |

Den nya F8-profilen gav 13,6 % lägre FPS än föregående paket i det här provet. Nvidia rapporterade en effektgräns på 20 W vid mätningen, jämfört med 60 W som standard. Ett tidigare referensprov med högre effekt uteslöts. Vattnet var tyngst med 59,81 ms GPU-tid i F8. Vid det obearbetade vadet stod fordonet i praktiken stilla efter infarten. 120 FPS uppnåddes inte. Korta prov säger inget om stabiliteten under flera timmars spel.

I det vanliga Windows-fönstret provades Tab, L på samtliga fem maskiner, C, sänkning av lastarens bom och Esc med pausmenyns tre knappar. F5 följt av släckning och F9 återställde dumperns ljus och kontrollampa. Testvärlden sparades med fem tända maskiner. Den ordinarie sparfilens kontrollsumma ändrades inte.

## Bildreferenser som granskats

- [Dirt Town Demo på Steam](https://store.steampowered.com/app/5471710/Dirt_Town_Demo/) visar hur schaktad jord, grus och gräs skiljer sig åt vid vattnet.
- [Caterpillars D6 i arbete](https://s7d2.scene7.com/is/image/Caterpillar/CM20181017-46459-08769?hei=560&op_sharpen=1&wid=840) visar en blank nedre slityta, kvarvarande färg upptill och separat skärstål.
- [Volvos L120H](https://www.volvoce.com/united-states/en-us/products/wheel-loaders/l120h/) visar däckens mönster, den rundade motorhuven och kontrasten mellan skopa, lyftarmar och lack.
- [H&K Groups arbetsplats](https://www.hkgroup.com/files/photogallery/preview/caterpillar-d6-dozer-hk-group-landis-deck.jpg) visar skalan på jordklumpar, uppkörd mörk jord och ljusare planerad mark. Bilderna används bara som referens.

## Första steget

- Första jämförelsen kördes i UE 5.7.4 på en RTX 4070 Laptop 8 GB med DX12 SM5, TSR och fyra skuggkaskader. Se avsnittet om dagsljus för nuvarande inställningar.
- [Befintliga CC0-skanningar](../art/surfaces/SOURCES.md) ger färg, råhet och normaler. Jord får större tonvariation i världskoordinater. Bladets slitage följer lokal höjd och bredd. Bara ytnormalerna rundas över bladets profil. Skäregg, leder, kollisionsyta och massor är oförändrade.

## Upprepa jämförelsen från projektroten

```powershell
./tools/build-windows.ps1 -Target Editor
./tools/render-material-review.ps1 -Visual -Offscreen -Width 1280 -Height 720 -Output Saved/VisualUpgrade/Next
```

Bygget kopierar `world/42` till `Content/World`. `bootstrap-unreal.py` kör materialimporten och sparar `Valley.umap` samt resurser i `Content/Generated`. Ändra generatorerna i källkoden. Windows-bygget har `Generated` i AlwaysCook och `World` i NonUFS. Separat Windows-cook gav 564 paket med bland annat Valley, Ground, DozerMouldboard och de fyra texturerna för jord och lera. En tidigare installation får ändringarna först med ett nytt spelpaket.

Lokala serier ligger i `Saved/VisualUpgrade/Before` och `After`. Använd ny mapp för varje steg. Kamerapositioner skrivs i `Render.log`. Bilderna använder 100 % renderingsskala, utan HUD, extraljus eller profilinläsning.

| PNG | Kontroll |
| --- | --- |
| work | Grävarens vanliga följavstånd 12 m och 80° synfält |
| ground | Mark 82 cm under kameran framför banden |
| dozer | D6 med bladet vridet −12° och tiltat 4° |
| loading | L120H med höjd skopa vid A30G:s flak, uppställd bild |
| shore | Vattenlinjen vid vadet på y = 1560 m |

## Mark och bearbetning

De sju ytparen har 2048 × 2048 texlar med färg och råhet i BC7, normaler i BC5 och medelvärdesbildade mipnivåer. De ligger kvar i grafikminnet eftersom den dynamiska marken saknar förberäknad texturtäthet. De tar tillsammans cirka 75 MiB. Högsta texturkvalitet använder 16× anisotropisk filtrering.

- `prepare-surfaces.mjs` ger sand, lera och krossberg egna normaler. Blöt lera får även veck från den våta skanningen. Jord och grus har grundskalorna 1,85 respektive 1,32 meter per textur. Två förskjutna skalor blandas i världskoordinater. Detaljnormalerna tonas ned mellan 4,2 och 37 meter.
- `BuildTile` skickar vegetation, grus, spårslitage och fukt i RGBA. UV1 innehåller schakt och fyllning, UV2 sand och lera, UV3 berg och översta lagrets packning. Markmaterialet använder samma data efter redskapsarbete och omladdning.
- På jämna obearbetade branter dämpas steg i belysningen med en bredare normal. Terrängen kastar dynamiska skuggor. Skärmbaserade kontaktskuggor från själva höjdfältet ritade ut trianglar på sandhögen och är avstängda för marken. Maskinerna behåller sina kontaktskuggor. Höjdkarta, hjulkontakt, redskapskontakt, massor och sparformat är oförändrade.

Kör efter ett editorbygge, med en ny målmapp för varje serie.

```powershell
./tools/render-material-review.ps1 -Ground -Offscreen -Width 1280 -Height 720 -Output Saved/VisualUpgrade/GroundNext
./tools/review-terrain.ps1 -Audit -Output Saved/VisualUpgrade/AuditNext
node tests/earthworks-world.mjs
```

Jämför `Saved/VisualUpgrade/GroundBefore` och `GroundVerified` på samma dator. `dry` och `work` visar gården. `wet`, `pit` och `valley` visar lerområdet vid (410, 1540) på tre avstånd. `minerals` visar provhögar. `tipped` visar en förlastad lastbil efter tippning, med ändrad kameravinkel i slutserien. `cut` visar schaktning tvärs över en terränggräns. Förebildens `graded` motsvarar slutseriens `released`. Slutserien har ett separat utjämningspass före de tre bilderna i sidled, `travel-a`, `travel` och `travel-b`.

Vid fem kontrollplatser stämde 27 909 delade kantpunkter överens i normaler och material. Inga lodräta eller degenererade trianglar hittades där. 54 separata strålar mot Chaos på sex platser träffade inom 0,01 mm från beräknad kontakthöjd. Windows-cook gav 567 paket med alla 14 marktexturer och inga varningar eller fel.

I den skriptade körningen tömdes 9 m³ grus. Bladet samlade högst 5,99 m³. Efter 2,54 m backning flyttade utjämningen 1,10 m³ och sänkte mittpunkten 20,6 cm. Massfelet var under 0,001 ton. De tre rörelsebilderna täcker bara 11 cm kameraförflyttning. Kontrollera längre körning och 4K separat. För en snabb kontroll av sidoljus på högar kan `-Ground` ersättas med `-PilesOnly`.

## Vatten, skog och arbetsplatser

Kör efter editorbygget från projektroten. De 20 lokala referensbilderna och loggen ligger i `Saved/VisualUpgrade/ValleyEnvironment`. Testet kör Valley med ordinarie dagsljus och utan spelarprofil.

```powershell
./tools/render-material-review.ps1 -Environment -Offscreen -Width 1280 -Height 720 -Output Saved/VisualUpgrade/EnvironmentNext
```

| Granskat område | Bilder och kontroller |
| --- | --- |
| Start och grusdepå | `yard` vid arbetsboden (127, 1631), `depot` efter 11,70 m körning längs upplaget. |
| Skog öster om starten | `forest`, `cab-a`, `cab` efter 9,71 m körning, `branches` vid (201, 1677), `grove-a` och `grove` under kamerarörelse. `fallen` visar trädet från (211, 1673). |
| Vegetation och block | `grass` och `cut` från samma kamera vid (151, 1666). `cover` visar 4 m³ grus på en annan gräsyta. Båda gräsinstanserna doldes. `rock` visar blocket vid (237, 1623) där ett kontaktprov gav utslag. |
| Bäck och älv | `source` vid bäckens början, `creek` vid (652, 1319), `approach` efter 8,72 m körning ned i vattnet. `shore`, `dug` och `filled` visar samma utsnitt vid vadet nära (968, 1560). `river` visar ytan i låg vinkel. |

Bäckens äldre höjdprofil låg som mest drygt 46 m ovanför bottnen. Nivån begränsas nu vid inläsning av ursprunglig botten, angivet djup och föregående nivå uppströms. Högre partier kan därför vara torra. Vattenytan tonar ned mot ytterkanten. Spelet använder fortfarande en föreskriven vattennivå utan dynamisk översvämning. Samtliga 5 950 kontrollerade sidopunkter låg vid eller under mark. Den torra stranden fick 1,60 m djup efter urgrävning. Efter 40 m³ grus stack fyllningen upp över vattnet vid den intilliggande provpunkten. Djupdata i vattenytan följde marken inom 1 mm i de tre proven.

Träden har två kronformer med gemensam höjdskala för stam och krona. Separata Chaos-prov bekräftade fällning, motstånd hos ett grövre träd, rotunderminering, fri rotplats efter flytt och stammens läge efter omladdning. Windows-cook gav 572 paket utan fel eller varningar, inklusive kvisttextur, båda trädkronorna, gräs, sten och vatten.

## Kvar efter bildkontrollen

Körsträckorna är separata och skriptade. Schaktning och fyllning använder spelets terrängfunktioner direkt. Enstaka kvistar har ännu kantiga silhuetter på nära håll. Den motsatta älvbanken ser jämn och mörk ut. Bildparen räcker inte för att utesluta flimmer och plötsliga detaljbyten under längre körning. Kontrollera även leveransporten, fler vad, lösa massor, fordonen och bildrutetider i 4K i sluttestet.


## Maskiner och redskap, 18 december 2026

Alla fem byggs av spelkoden i `MudMachineVisuals.cpp` och `MudMachine.cpp`. Nästa bygge använder samma geometri utan extern modellimport. D6 har en separat vridram för vinkling och en tvärställd cylinder för sidolutning. L120H har infällda skopfästen och kontakt mot flakets lister i flakets eget koordinatsystem. EC300E har ny motvikt, ledplåtar och rör. A30G har välvda skärmar och utvändiga tippcylindrar. FMX har en teleskopcylinder framför flaket och förstärkt baklucka.

Utöver referenserna ovan granskades [EC300E](https://www.volvoce.com/europe/products/excavators/ec300e/), [A30G i profil](https://bigmachinery.nl/app/uploads/2026/01/WhatsApp-Image-2026-01-27-at-11.42.38.webp) och [FMX](https://www.volvotrucks.com/en-en/trucks/models/volvo-fmx.html). Måttunderlag finns för [L120H](https://www.volvoce.com/-/media/volvoce/global/products/wheel-loaders/wheel-loaders/brochures/l110-l120h/brochure_l110h_l120h_stagev_en_21_20057313_j.pdf?v=6FBnPw), [EC300E](https://www.volvoce.com/-/media/volvoce/global/products/excavators/crawler-excavators/brochures/brochure_ec300e_stagev_en_21_20059439_e.pdf?v=UW9dPw), [A30G](https://www.volvoce.com/-/media/volvoce/global/products/articulated-haulers/brochures/brochure_a25g_a30g_t3_en_30_20053063_b.pdf?v=AnFFPw) och [FMX](https://www.volvotrucks.com/content/dam/volvo-trucks/markets/master/p2764/trucks/models/volvo-fmx/landing/Volvo-FMX-infosheet-EN-Global.pdf). Spelmodellerna behåller sin arbetsräckvidd. L120H har 3,30 m hjulbas, 2,90 m skopa och 4,47 m hög skopled vid fullt lyft. EC300E har kortare bom och bandställ än förlagan.

### Upprepa i Valley

Bygg Editor för UE 5.7. Kör från projektroten. Testläget använder de spelbara maskinerna före profilinläsning. Bildserien visar front, sida, bakdel, arbetskamera, förarplats och två lastningar. Filmerna har 12 bildrutor/s. Rörelserna styrs av granskningskoden. Lastningarna i filmen börjar med färdigfylld skopa och använder spelets tömningsfunktion.

```powershell
& ./tools/render-material-review.ps1 -Fleet -Offscreen -Output Saved/VisualUpgrade/FleetChecked -Width 1280 -Height 720
& ./tools/render-material-review.ps1 -Film -Offscreen -Output Saved/VisualUpgrade/FleetMotion -Width 960 -Height 540
& 'C:/Program Files/Blender Foundation/Blender 5.2/blender.exe' --background --factory-startup --python-exit-code 1 --python tools/encode-fleet-review.py -- Saved/VisualUpgrade/FleetMotion
```

`tests/dozer-mechanics.cpp` provar 17 340 lägen. Minsta beräknade marginal mellan lyft- och vinklingscylindrarnas höljen var 3,58 cm för de provade vinklarna. `tests/loader-rig.cpp` provar 32 351 kombinationer. I spelmotorn kontrollerades 2 475 lägen för kolvslag och infästningar, inklusive 13 punkter längs D6-skärets kant per bladläge.

`-MudWorldValidation` klarade bland annat högar, sneda skär, återställning och massbalans. `-MudLoaderValidation` körde upptag, lyft, framkörning, tippning och återgång med 1,236 m³ till vardera flaket. Minsta uppmätta frigång mot listerna var 6,80 cm för A30G och 2,03 cm för FMX. Kontrollen använder redskapens profiler och flakkanternas mått. Den kan missa kontakt mellan smådelar vid andra infallsvinklar. Slutprova i installerad version och med manuell körning på ojämnt underlag.

## Fordonsmaterial, 18 december 2026

`prepare-surfaces.mjs` skapar maskerna och normalerna via `machine-surfaces.mjs`. `bootstrap-unreal.py` bygger fordonsmaterialen via `unreal_materials.py` och `unreal_machine_materials.py`. Se [kanaler och import](../art/surfaces/SOURCES.md). Basplattan är 1,6 m i lokala UV-koordinater, med finare struktur i hytten. Skopornas böjar delar normaler och båglängd. Däckets omkrets har ett helt antal upprepningar.

`MudMachineFinish.cpp` skickar jord, väta och damm via Custom Primitive Data 0–2. Index 4 korrigerar skalan på standardformer. `surfaceFilm` är valfritt i varje fordons JSON-rad och innehåller de tre värdena för vänster, höger, underrede och redskap eller flak. Äldre sparningar börjar med rena ytor. Hjul på samma sida delar tillstånd. Naven och flakens utsidor dämpar avlagringen. Fallande material tar nu med sig lastens fuktvärde. Äldre sparningar kan läsas utan de nya uppgifterna.

Kör `./tools/render-material-review.ps1 -Finish -Offscreen -Output Saved/VisualUpgrade/FinishReview`. Provet använder en avgränsad lerbana i Valley och en skuggkastare som bara finns i provläget. Det kör varje maskin från torrt underlag till ett separat lerprov och sparar tio vyer per maskin. `contact.csv` redovisar körsträckor och JSON-kontrollen. Fem maskiner gav fyra aktiva grupper vardera och samma värden efter serialisering, även i Win64 Shipping. I det blöta provet körde D6 0,28 m och L120H 0,10 m innan band respektive däck mest slirade. Provet visar inte hur de klarar en lång lersträcka.

De lokala bilderna finns i `Saved/VisualUpgrade/FinishFleet` och `FinishShipping`. Windows-paketeringen omfattade 575 paket. Två varningar gällde gamla temporära cook-kataloger. Profildata laddades aldrig i granskningsläget.

## Markarbete i rörelse

Kör `tools/render-material-review.ps1 -Work -Offscreen -Output Saved/VisualUpgrade/Earthwork -Width 1280 -Height 720` efter ett editorbygge. Läget startar Valley utan att läsa eller skriva spelarens profil. Det använder maskinernas körning, redskapsstyrning och markfysik. Provledaren placerar maskinerna mellan momenten och förbereder en blandad hög och en grund grusbädd i sista vadet. Kamerorna visar arbetet utifrån, från hytten och på nära håll. Tiden är komprimerad och bildserien är inget prestandaprov.

* `MudLoadSurface.cpp` beräknar skopans och flakets yta efter lastens volym. Flaket använder samma yta vid nästa träff. `MudMachine.cpp` följer det vinklade skäret och beräknar avläggningen oberoende av högens ritade ytterkant.
* `MudPourVisuals.cpp` bygger en sammanhängande yta runt massorna i luften. Stänk, damm, spårmönster och små klumpar är dekorativa. Markens sättning, komprimering och bestående spår ligger kvar i markmodellen.
* Sparningen behåller lastens fukt och träffpunkt på flaket samt fukten hos fallande material. Markens färg väger samman de översta 6,5 cm efter packning. Markändringar nära maskinen uppdaterar även angränsande rutor och vattenytor.
* Kontrollera `Work review PASS`, vattenkontakt och alla 420 PNG-filer. Kör `tools/encode-fleet-review.py` i Blender med bildkatalogen efter `--` för att skapa `Earthwork.mp4`.

Slutprovet i Valley gav 5,183 m³ som mest framför bladet. L120H tog upp 1,657 m³ och A30G tog emot samma mängd, körde 14,60 m och tömde flaket. D6 jämnade ut materialet. Största uppmätta massfel var under 0,000001 ton. Se `Saved/VisualUpgrade/Earthwork/Render.log`. Det separata lerprovet med fem maskiner finns i `Saved/VisualUpgrade/WorkClayFinal` och kördes i Windows-paketet `Dist/EarthworkRelease`. D6 och L120H slirade nästan stillastående i lera. Lastarens upplyfta armar skymmer delar av flaket från förarstolen.

## Dagsljus och spelkameror

* DX12 SM6 med TSR, [virtuella skuggkartor](https://dev.epicgames.com/documentation/en-us/unreal-engine/virtual-shadow-maps-in-unreal-engine?application_version=5.7), SSGI 2 och SSR 3. SM5 finns med i paketet för kaskadskuggor. Nya profiler använder 100 % renderingsskala. Sparade val gäller. F7 väljer 58,33 %, F4 väljer 75 % och F8 väljer 100 %. `-MudHighResolution` styr bara fönstret.
* [Hårdvaru-Lumen](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-technical-details-in-unreal-engine?application_version=5.7) gav fler speglingar i vattnet men mörkare hydraulik och instrument. UE 5.7 bygger om strålspårningsgeometrin när procedursektioner ändras. De saknar avståndsfält för mjukvaru-Lumen. [Skärmbaserat ljus](https://dev.epicgames.com/documentation/en-us/unreal-engine/screen-space-global-illumination-in-unreal-engine?application_version=5.7) följer den synliga ytan. Utanför bild finns himmelsljus kvar men lokala studsreflexer kan försvinna.
* Återskapa Valley med `bootstrap-unreal.py`. Sol 4,15 vid 38° höjd, himmel 2,25, kontaktskuggor 11 cm och avståndsdis från 34 m. `MudDaylight.h` ger fast exponering +0,28 EV, 6350 K och ingen rörelseoskärpa. Rutorna har separat ytljus och vattnet högre råhet.
* Arbetskameran följer chassi och redskap med 76–78° synfält. Hytten använder 87–96°. Nära klippgräns är 4 cm. D6 har siktpinnar på bladets båda hörn. Huven skymmer fortfarande skärets mitt när bladet går lågt.
* Kör `./tools/render-material-review.ps1 -Lighting -Offscreen -Width 1280 -Height 720 -Output Saved/VisualUpgrade/LightChecked`. Provet använder ordinarie spelkameror, en separat värld och 1/12 sekund per simulerad bild. Det kontrollerar 70 bilder, körning, redskapsarbete, hyttbyte, tömning och fast exponering. Jämför 064, 078, 090 och 102 för vändningen på 135° och återgången. Se även `renderer.txt` och `lighting.csv`. Provet mäter inte bildfrekvens.

Jämförelserna ligger i `Saved/VisualUpgrade`. `ValleyDayViews/Daylight.png` visar ursprungsvyn till vänster och den paketerade versionen till höger. `LightOnly` visar enbart belysning. `LightWarm` och `LightRTDrive` visar hårdvaru-Lumen i stillbild och under arbete. `ValleyDay/CabFix.png` visar A30G:s instrument före och efter höjningen. Bygget `ValleyDay` är en äldre ljusreferens. För aktuellt spel används sökvägen som Windows-bygget skriver ut.

Slutkontroll i Valley, 1280 × 720. `ValleyDayEditor` och `ValleyDay` gav identiska mätfiler för 70 bildlägen. D6 schaktade, L120H lyfte 3,40 m³ och EC300E grävde 0,73 m³. A30G och FMX fick vardera 4,20 m³ i provets startläge och tömde flaken. Mellan bild 090 och 102 efter kameravändningen ändrades medelljusstyrkan högst 0,07 av 255 i bildstickproven. Se `ValleyDay/Motion.png`. Det utesluter inte lokala reflexförändringar.

## Prestanda i Valley

**Körning och profiler.** Bygg med `./tools/build-windows.ps1 -Target Game` och öppna `Windows/MudConstructionSimulator.exe` i resultatmappen. F8 ger hög kvalitet som standard, F4 balanserad och F7 prestanda. F6 växlar fönsterläge. Valet sparas i Unreals `GameUserSettings.ini`. Profilbyte lämnar fönsterstorlek, bildfrekvenstak och VSync i fred. Testa omstart utan `-MudPreset`, som annars väljer en ny profil.

**Jämförelse vid 1920 × 1080.** Windows Shipping, UE 5.7.4, DX12 SM6, RTX 4070 Laptop med 8 188 MiB och drivrutin 610.47. TSR med skärpning 0,14. Intern storlek läses från renderingsvyn före uppskalning. Medelvärden i fps från fyra separata körningar utan synligt fönster, 12 sekunder per scen. De första tre sekunderna och inläsningen efter scenbyte ingår inte.

| Profil | Internt | Körning | Skog | Vad | Schakt | Högsta VRAM, hela datorn |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Före ändringar | 1920 × 1080 | 9,08 | 7,73 | 5,85 | 7,46 | 2 925 MiB |
| F8 Hög | 1920 × 1080 | 8,80 | 7,66 | 6,61 | 8,82 | 2 940 MiB |
| F4 Balanserad | 1440 × 810 | 16,66 | 15,66 | 13,72 | 16,82 | 2 503 MiB |
| F7 Prestanda | 1120 × 630 | 24,71 | 24,15 | 20,03 | 24,85 | 2 453 MiB |

F8 visar detaljer längre bort än utgångsläget. Körning och skog blev marginellt långsammare. Vid vadet gick speltråden från 137,2 till 39,5 ms och terränguppdateringen från 98,8 till 36,2 ms. Vid schaktning gick samma tider från 50,5 till 8,0 ms respektive från 18,2 till 4,7 ms. GPU-tiden i de två scenerna blev 147,6 och 111,1 ms. Speltråd, rendertråd och GPU arbetar parallellt. Terrängtiden ingår i speltråden.

* Markprover har nu en begränsad cache på cirka 17 MiB. En ändring ogiltigförklarar kontaktprover omedelbart. Upprepade uppdateringar av samma cell samlas per bildruta. Vattnet uppdateras lokalt och bandens geometri följer sista fysiksteget i varje bild.
* Ostörd banksluttning använder sitt ursprungliga stöd. Schaktad bankfot och pålagda massor kan fortfarande rasa. Vid vadet sjönk antalet aktiva jordceller i snitt från 4 167 till 34. Kontrollera `SettledBank` i `tests/soil-transport.cpp` innan detta ändras.
* Kontrollera `Saved/Performance/FinalMap/User/Saved/Survey/Valley.png` lokalt. Bildserien omfattar tre arbetsplatser, sex upplag, nio utmaningar, fyra lerhål, två vad, sexton översikter och närbilder. Den inlästa testkopian innehöll 683 ändrade markceller. Utanför spelgränsen fortsätter berget som en visuell kuliss. Skyltar och boddelar delar instanser per förankring. Materialen måste stödja instanser även i paketerat spel.
* `Saved/VisualUpgrade/PerfFleet` innehåller 31 bilder med maskinvinklar och tippning i båda flaken. `PerfMotion` innehåller 70 bildlägen under rörelse och kamerabyte för D6, L120H, EC300E, A30G och FMX. Bildserierna använder fast tidssteg och ingår inte i fps-provet.

### Upprepa mätningen

```powershell
$game = 'Dist/0.1.1-782a77992f/Windows'
./tools/measure-valley.ps1 -Package $game -Output Saved/Performance/Run01 -Preset Performance -Seconds 20 -Passes 4 -Visible
./tools/measure-valley.ps1 -Package $game -Output Saved/Performance/Atlas01 -Atlas -Width 1280 -SaveCopy Saved/Performance/Run01/User/Saved/Survey/Work/Valley.json
```

Byt till den nya byggmappen vid ombygge. Ange en oanvänd resultatmapp varje gång. `-Preset Saved -Profile <GameUserSettings.ini>` provar en kopia av en sparad profil. Testet kör gas, backning, styrning, hydraulik och kamerarörelse i spelet. Det flyttar maskinen mellan delsträckorna och lägger ut en ny grushög för varje schaktprov. Dumpern står fast i djupt vatten vid vadet. Provet mäter belastning där, inte en genomförd överfart. Automatisk sparning är avstängd i mätläget och en separat testvärld skrivs vid slutet.

`profile.txt` visar den verkliga bildstorleken. `frames.csv` innehåller en rad per bildruta. `summary.csv` och `passes.csv` visar scen- och varvresultat. `gpu.csv` samplar hela grafikkortet ungefär en gång per sekund med nvidia-smi. Originalmätningarna finns lokalt i `Saved/Performance/{BaseRoute,High,Mid,Fast}`.

### Återskapa resurserna

Windows-bygget använder UE 5.7, C++-verktygen i Visual Studio 2022 och Node.js. Det kopierar `world/42` till `Content/World`, bygger editormodulen och kör `tools/bootstrap-unreal.py`. Materialimporten kör `node tools/prepare-surfaces.mjs`, sparar tillgångarna och kartan i Unreal och paketerar sedan via BuildCookRun. Vid omgenerering i en tom arbetskatalog fick alla tolv framställda texturkartor identiska filhashar. [Ytor och maskinkartor](../art/surfaces/SOURCES.md) och [förarmodell](../art/operator/SOURCES.md) dokumenterar CC0-källor och bearbetning. Detta steg tillför ingen ny extern resurs.

I den här byggningen fanns alla 131 genererade Unreal-paket med i IoStore-listan. De tre lösa filerna i `Windows/MudConstructionSimulator/Content/World` hade samma SHA-256 som originalen. Cook rapporterade noll fel och tre varningar om befintliga temporära kataloger i `Saved/Cooked/_Del`. Separat loggade editorn tre ospecificerade `LogAutomationTest: Condition failed` före motorstart. Import och paketering avslutades med kod 0. Se `Saved/Performance/FinalBuild.log`.

Tolv fristående C++-prov och fem Unreal-prov med NullRHI godkändes. Se `Saved/VisualUpgrade/Tuned*.log`. D6 körde 30,01 m över småhögar, schaktade 42,24 m³ i skjutprovet och kunde backa efter snedskär. Lastarprovet och schaktprovet gav båda 0,000000000 ton rapporterat massfel. Ytprovet mätte 0,00000000 m största kontaktfel i sina stickprov.

### Längre körning i delbygget 0.1.1-782a77992f

`LongRun` körde med synligt fönster, återläst F7 och 1920 × 1080. Fyra varv med fyra scener à 20 sekunder gav 5 578 mätta bildrutor under 5 min 20 s speltid inklusive uppvärmning. Snittet var 20,50 fps. 99 procent av rutorna tog högst 82,62 ms. Den långsammaste tog 103,46 ms. Per varv blev det 20,42 / 20,49 / 20,41 / 20,68 fps. Spelprocessens genomsnittliga arbetsminne var 2 852 / 2 868 / 2 893 / 2 826 MiB. Ingen ihållande ökning syntes under dessa varv. Ett flertimmarsprov återstår.

| Scen | fps | P99 ms | Speltråd ms | Rendertråd ms | GPU ms | Terräng ms | Ritanrop per ruta |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Körning | 21,26 | 84,22 | 7,06 | 3,37 | 44,51 | 4,95 | 2 318 |
| Tät skog | 21,69 | 87,36 | 2,68 | 2,19 | 42,41 | 1,21 | 731 |
| Vad | 17,25 | 82,37 | 20,37 | 5,05 | 54,19 | 18,11 | 2 105 |
| Schaktning | 21,81 | 60,80 | 8,84 | 3,53 | 41,76 | 6,46 | 2 275 |

På körsträckan varierade x från 135,23 till 177,55 m. Vid skogs- och vattenmätningarna stod dumpern kvar på samma koordinater vid gaspådrag och kamerarörelse. D6 sköt som mest 3,63 m³ framför bladet. Slutvärlden innehöll 1 004 ändrade markceller. Högsta samplade grafikminne var 2 312 MiB för hela datorn.

`UltraHD` återläste F4 i separat profil och renderade 2880 × 1620 till 3840 × 2160 utan synligt fönster. Körning, skog, vad och schaktning gav 4,54 / 4,17 / 3,65 / 4,66 fps. Längsta ruta var 314,84 ms. Högsta samplade grafikminne var 3 216 MiB.

**Begränsning.** Datorn har Intel Core Ultra 9 185H. RTX-kortet låg vid 210 MHz trots nära 100 % belastning. NVIDIA rapporterade P8, 10 W aktuell gräns mot 60 W standard, aktiv `SW Power Cap` och `SW Thermal Slowdown` vid 52 °C. Orsaken till begränsningen är inte fastställd. Ingen effekt- eller säkerhetsinställning ändrades. Vid denna gräns är 20 fps i snitt vid 1080p F7 ett provisoriskt mål. Vadet ligger under målet. Upprepa mätningen vid normal GPU-effekt innan ett mål för 4K fastställs.

**Kontroll av rörelse.** Den paketerade startfilen körde `PerfFinalMotion` och avslutades med kod 0. Alla fem maskiner flyttade sig i de 70 bildlägena. D6 sköt 2,75 m³ som mest i denna sekvens, L120H lyfte 3,40 m³ och EC300E grävde 0,73 m³. A30G och FMX tömde vardera 4,20 m³. Se `Saved/VisualUpgrade/PerfFinalMotion/Working.png`.

Det separata miljöprovet `./tools/render-material-review.ps1 -Environment -Offscreen -Width 1280 -Height 720 -Output Saved/VisualUpgrade/PerfEnvironment` godkändes i Unreal med 20 bilder. FMX körde 11,70 m vid depån, 9,71 m i skogen och 8,30 m fram till vattnet. Direkt grävning och återfyllning genom terrängsystemet gav 0 → 1,60 → 0 m vattendjup. Vattenytans djupdata följde ändringen. Gräset doldes vid schaktning och överfyllning. Se `Locations.png` och `Render.log`. En del kvistar och bergskanter är fortfarande kantiga på nära håll. Kontrollera de branta upplagen och den mörka motsatta älvbanken vid nästa genomgång.

## Slutkontroll i Windows

**18 december 2026** · UE 5.7.4 Win64 Shipping · DX12 SM6 · `Dist/0.1.1-7ab1880a07/Windows/MudConstructionSimulator.exe` · `/Game/Generated/Valley` · `earthworks-v4-42`. Kontrollen av paketeringen hittade 131 av 131 genererade resurser i manifestet och samma kontrollsummor för de tre världsfilerna som i källan. Byggmappens suffix ändras vid varje bygge.

[Arbetsvy, mark, strand, blad och lastare före och efter](qa/valley-before-after.jpg) · [Gruslast och vad före och efter](qa/valley-crossing.jpg) · [Schaktning till utjämning samt båda lastflaken](qa/valley-work.jpg)

**Mus och tangentbord i det paketerade spelet.** Esc öppnade menyn under körning med FMX. Efter korrigeringen tar vyn emot första musklicket. Fortsätt återgick till körning. Spara världen och Spara och avsluta skrev identiska filer åtta sekunder isär under paus. Fönstret stängdes. Omstart utan tvingad grafikprofil återställde FMX på grusvägen med 19,2 m³ och behöll F7 i inställningsfilen. Testet använde en separat kopia med 12 006 ändrade markceller. Den ordinarie sparfilen behöll sin kontrollsumma.

**Styrda prov i spelmotorn.** D6 körde 30,01 m över småhögar. Ett separat schaktprov flyttade 42,24 m³. L120H överförde 1,236 m³ till vardera A30G och FMX med 6,80 respektive 2,02 cm minsta frigång vid flakkanten. Den nya lastytan sprider höga gruslaster och kontaktberäkningen använder samma trianglar som bilden. Vid 80 och 100 procent fyllning i båda flaken var uppmätt kontaktfel 0,000000 cm. I den filmade kedjan tog A30G emot 1,6573 m³, körde 14,596 m och tippade före utjämningen. Slutligt massfel var 0,000000000 ton.

**Södra vadet.** Samma FMX med 19,2 m³ tog sig 0,000 m före vägbygget och 58,031 m efter sparning och återläsning. Provet körde redskapen för lastning, transport, tippning och utjämning. Terrängsystemet flyttade huvuddelen av fyllningen direkt i testet. Hela vägen byggdes alltså inte för hand. Lasten behölls och slutligt massfel var 0,000000000 ton.

**Reproduktion.** Kör från projektroten i Developer PowerShell med VS 2022. Använd nya resultatmappar och ersätt paketets sökväg med den byggskriptet skriver ut.

```powershell
node tests/earthworks-world.mjs
node tests/highlands-world.mjs
$bin = (New-Item -ItemType Directory -Path Saved/FinalQA/Physics -Force).FullName
Get-ChildItem tests/*.cpp | ForEach-Object {
    $out = Join-Path $bin $_.BaseName
    cl.exe /nologo /std:c++17 /EHsc /O2 /ISource/MudConstructionSimulator/Public "/Fo$out.obj" "/Fe$out.exe" $_.FullName
    if ($LASTEXITCODE) { throw $_.Name }
    & "$out.exe"
    if ($LASTEXITCODE) { throw $_.Name }
}
./tools/build-windows.ps1 -Target Game
./tools/verify-valley.ps1 -Output Saved/FinalQA/DeliveryTests
./tools/render-material-review.ps1 -Work -Offscreen -Width 960 -Height 540 -Output Saved/VisualUpgrade/DeliveryWork
./tools/render-material-review.ps1 -Film -Offscreen -Width 960 -Height 540 -Output Saved/VisualUpgrade/DeliveryFilm
```

Båda världstesterna, alla tolv C++-program och sex Unreal-prov godkändes. De sex kördes utan grafik. Bilderna och filmsekvenserna spelades in separat med rendering. För filmkodning används Blender-kommandot ovan en gång per bildmapp. Bygget lyckades. Före motorstart skrev editorn tre ospecificerade `LogAutomationTest: Error: Condition failed`. Paketeringens cook avslutades med noll fel och tre varningar om gamla kataloger i `Saved/Cooked/_Del`. Dessa meddelanden är inte utredda.

### Prestanda i leveransbygget

Intel Core Ultra 9 185H, RTX 4070 Laptop 8 188 MiB, drivrutin 610.47. F7 med TSR. Varje scen förladdades och de första tre sekunderna undantogs. `DeliveryRoute` körde tre varv i synligt fönster med 1120 × 630 internt och 1920 × 1080 ut. Av 1 657 mätta rutor blev snittet 12,53 fps, 79,84 ms per ruta, P99 127,57 ms och längsta ruta 158,98 ms.

| Scen | fps | P99 ms | Speltråd ms | GPU ms | Terräng ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Körning | 13,16 | 129,57 | 15,33 | 67,74 | 12,20 |
| Tät skog, stillastående | 12,98 | 125,87 | 4,86 | 69,03 | 2,53 |
| Vad, stillastående | 10,65 | 145,00 | 33,29 | 80,91 | 29,74 |
| Schaktning, upp till 3,42 m³ | 13,31 | 102,43 | 13,01 | 67,94 | 8,96 |

Varvens snitt sjönk från 13,01 till 12,66 och 11,90 fps. Processens RAM-toppar var 3 264, 3 081 och 3 099 MiB. Ingen stigande topptrend i detta korta prov. Grafikminnet för hela datorn nådde 3 140 MiB. NVIDIA rapporterade 210 MHz i alla 175 stickprov och 100 % medianbelastning. Nätström var ansluten. Aktiv gräns var 10 W mot 60 W standard, med både effekt- och temperaturbegränsning rapporterad vid 52–54 °C. Ingen systeminställning ändrades. Orsaken till begränsningen är okänd. Kör om vid normal effekt innan du bedömer datorns kapacitet.

**Återläst F7 på alternativ sträcka.** `DeliveryApproach` gav 12,94 fps i 1080p med P99 108,71 ms. FMX körde i skogen med en uppmätt x-förflyttning på 8,63 m. Vid det obearbetade vadet stod den nästan stilla under mätfönstret (0,05 m). Det är ett belastningsprov vid älven. Körningen över en färdig väg verifierades separat. `Delivery4K` renderade samma prov utan synligt fönster, 2240 × 1260 internt till 3840 × 2160. Snitt 5,12 fps, P99 296,43 ms, längsta ruta 307,75 ms och högst 3 430 MiB grafikminne för hela datorn. 120 fps uppnåddes inte.

[Varv för varv i 1080p](qa/valley-passes.csv) · [Mätvärden per scen för samtliga tre prov](qa/valley-scenes.csv)

```powershell
$game = 'Dist/0.1.1-7ab1880a07/Windows'
./tools/measure-valley.ps1 -Package $game -Output Saved/Performance/DeliveryRoute -Preset Performance -Seconds 14 -Passes 3 -Visible
$profile = 'Saved/Performance/DeliveryRoute/User/Saved/Config/Windows/GameUserSettings.ini'
./tools/measure-valley.ps1 -Package $game -Output Saved/Performance/DeliveryApproach -Preset Saved -Profile $profile -Approach -Seconds 12 -Visible
./tools/measure-valley.ps1 -Package $game -Output Saved/Performance/Delivery4K -Preset Saved -Profile $profile -Width 3840 -Seconds 12 -Approach
```
