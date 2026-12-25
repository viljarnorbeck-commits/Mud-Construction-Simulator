# Markmaterial

De fyra 2K-materialen används i marken och på lassens ytor. Färgtexturen innehåller albedo i RGB och råhet i alfakanalen. Normaltexturerna använder DirectX-orientering.

- Jord [Dirt Floor](https://polyhaven.com/a/dirt_floor)
- Blöt lera [Brown Mud 02](https://polyhaven.com/a/brown_mud_02)
- Grus [Gravel Floor 02](https://polyhaven.com/a/gravel_floor_02)
- Gräsmark [Grass Ground](https://polyhaven.com/a/grass_ground)

Materialen är hämtade från Poly Haven under [CC0](https://polyhaven.com/license).

`tools/prepare-surfaces.mjs` skapar reproducerbara, filtrerade 2048px-varianter i `Prepared/`.
Sand härleds från jordskanningen, lera från den våta lerskanningen och berg från gruset.
För de tre härledda materialen ger periodiska höjdfält sandkorn, veck och brottytor.
Samma fält styr färg, råhet och egna DirectX-normaler. Höjdfälten används bara för ljussättning.
Alla sju material har 2048 × 2048 texlar. De fyra originalparen ligger kvar oförändrade.
Se [den visuella genomgången](../../docs/VISUAL_UPGRADE.md) för jämförelsebilder och kontroller.


### Barrskog

`tools/prepare-surfaces.mjs` skapar barkens två sömlösa 1024 × 1024-kartor från ett eget periodiskt höjdfält. `Bark_Color` lagrar sRGB-färg i RGB och linjär råhet i alfa. `Bark_Normal` använder DirectX-normaler i BC5. Stammens lokala UV följer med vid fällning.

`tools/unreal_materials.py` ritar grenmasken `ConiferSpray` vid importen. Rött är täckning, grönt barrens ljushet och blått ved. Dessa tre kanaler är linjära. Barr och gräs använder Unreals tvåsidiga vegetationsmodell. Den synliga veden blockerar genomlysning i grenmasken. Ingen extern bild har tillkommit.

### Fordon

`tools/machine-surfaces.mjs` framställer två egna sömlösa datakartor på 2048 × 2048 pixlar vid normal förberedelse. `Machine_Masks` innehåller avlagringsmönster i rött, ytvariation i grönt, nötningsspår i blått och stänk i alfa. Importen använder linjär BC7. `Machine_Normal` använder BC5 med tangentnormaler längs UV-axlarna. Den befintliga lerskanningen ger smutslagret färg och ytterligare relief. Grundfärger för metall och lack anges i linjärt ljus. Maskerna har ingen inbakad belysning.
