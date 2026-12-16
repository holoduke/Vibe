# Beeldkwaliteit bij gelijke frametijd

Review van 16 december 2026 op de lokale renderer van `7329bb91`. De twee nieuwere commits op `origin/main` veranderen de onderzochte shaders niet. De animatiewijzigingen staan apart klaar. De oorspronkelijke bevindingen en proeven hieronder beschrijven de situatie vóór de wijzigingen.

## Tweede controle na 91a305d8

De keuze tussen TAA, TAAU, FSR 2, FSR 3 en DLSS loopt nu via `upscale_plan::frame_source`. De engine bereidt de uitvoer voor aan het begin van het frame. Dezelfde keuze stuurt de bewegingsvectoren, de texturefiltering en de bron voor compose. Bij een bronwissel vervalt de oude historie. TAAU verwerpt ook historie bij camerawissels.

| Bevinding | Wijziging | Controle op de doel-GPU |
| --- | --- | --- |
| Bij TAA en TAAU kwam de wolkenlaag boven land te laat. Bij uitschakelen kon de vorige wolkentextuur nog zichtbaar zijn. | Bereken de atmosfeer vóór het eerste gebruik. Teken wolken vóór de actieve reconstructiestap en lees alleen de huidige wolkenlaag. | Vlieg langs een berg in en boven de wolken. Schakel wolken uit en weer aan. Controleer ook sterren en lensflare. |
| Zonnestralen verzwakten op korte afstand alleen in de late pass. | Eén functie berekent de lichtbijdrage voor beide paden. | Kijk door bomen tegen de zon met en zonder `VIBE_SHAFTS_LATE=1`. |
| Bij gelijktijdige ruimtelijke en temporele filtering las TAA dezelfde kleuren twee keer. | Eén 5×5 lus leest 24 kleuren naast het centrum. Bij de standaardinstelling staat het ruimtelijke filter al uit. | Vergelijk stilstand, draaien en stoppen met beide filters aan. Controleer gras en haar tegen de lucht. |
| De resolutie van het beeld na postprocessing kon verschillen van de dieptetextuur. | TAA zet transmissie op geometrie op nul vóór interpolatie. Kleur en dekking delen de bemonstering. | Vergelijk rook langs daken met TAA en TAAU op 67% en 100%, met en zonder bewegingsonscherpte. |
| Het bloomfilter negeerde de straal. Uitgeschakelde bloom gebruikte een Vulkan-clear zonder de vereiste transferbestemming. | De grootste tapafstand volgt de instelling in renderpixels. Tot en met 32 pixels combineert het filter negen bilineaire lezingen tot vier. Daarboven blijft het brede filter actief. De uitgeschakelde pass verzorgt alleen de eerste layouttransitie. | Test 0 en normale sterkte, wissel tussen 16, 32 en 64 pixels en controleer met Vulkan-synchronisatievalidatie tijdens vensterwijzigingen. |
| Bij externe reconstructie zonder bloom las geen enkele pass het TAA-resultaat. | Sla de TAA-pass en bijbehorende parameterupload dan over. | Controleer GPU-tijden en het eerste beeld na opnieuw inschakelen van bloom. |

`tools/perf/check_clarity.py` controleert nu 50 shadermodules en vergelijkt de gewichten van het compacte bloomfilter met het oorspronkelijke filter op even en oneven afmetingen. Afronding in de hardware kan afwijken. De tests in `tests/test_upscale_inputs.cpp` dekken onder andere 96 combinaties van bronkeuze en beschikbaarheid. De Windows-SDK's en de frametijden zijn op deze Mac niet getest.

## Eerste ronde

- **1–7**. Compose leest een passend bronbeeld direct. Bij breking blijft reconstructie beschikbaar. De verscherping begrenst uitschieters per kleurkanaal. TAA en TAAU begrenzen randcoördinaten, slaan onbruikbare historie over en behouden de transmissie bij lucht en rook. De dieptetest vergelijkt nu het verschil ten opzichte van de afstand tot de verre dieptewaarde. De oude deler lag voor bijna alle oppervlakken dicht bij één. De renderer voert TAAU alleen uit als compose de uitvoer gebruikt.
- **3 en 9**. Bij het opnieuw koppelen van de uitvoer volgt de materiaalsampler de nieuwe schaal. Het oorspronkelijke samplerobject blijft geldig voor andere gebruikers. De filterlimiet blijft 4×. Met `VIBE_LOG_TEX_STREAM=1` meldt de log ook hoeveel texturen achterlopen op het gevraagde detailniveau.
- **8, 10 en 11**. Het terrein vervangt verouderde helderheid sneller. De gedeelde diepte- en kleurcode voor bomen kiest iets fijnere mips voor middelgrote bladgroepen. De marge aan de rand van een boomtegel verandert geleidelijk. Controleer met name de vorm van kruinen bij langzaam inzoomen.
- **12 en 13**. `VIBE_GRASS_WIND_MOTION=1` activeert een proef met de vorige windstand tot 24 meter. Laat de variabele weg voor de referentie. De correctie benadert de buiging aan het raakpunt en modelleert geen indrukking door voertuigen. Voor gebladerte berekent de vertexshader al een vorige positie met de vorige windtijd. De kleurtransmissie boven de lucht is geen algemeen FSR-masker voor veranderlijke dekking. Er is geen geschikt bestaand masker gevonden. Extra FSR-maskers blijven uit tot opnames van bewegende bladeren en rook een probleem aantonen.
- **14–18**. De verstrooiing op huid en kleding weegt kleurgrenzen mee. Lokale schaduwen verwerpen grotere sprongen in diepte en de SVGF-filter reageert geleidelijker op helderheidsveranderingen. De standaardsterkte voor bewegingsonscherpte is 0,25. Opgeslagen waarden blijven geldig. Wolken reageren sneller op dekkingsverschillen. Filmkorrel neemt in middentonen tot 30% af. Dithering en de dichtheid van wolkenschaduwen blijven gelijk.

De lokale controle met `python3 tools/perf/check_clarity.py` compileerde en valideerde in de eerste ronde 46 SPIR-V-modules en controleerde de tegelmarge op 4.001 niveaus. Een afzonderlijke CPU-proef met de RCAS-functie en GLM gaf 4,556 voor de hieronder beschreven HDR-piek. De 25 combinaties van beweging en backend zijn met gesimuleerde logregels gecontroleerd. Beeldvergelijkingen en frametijden op de doel-GPU staan nog open.

## Advies

Begin bij het laatste kleurbeeld en de verwerking van beweging. De grootste kans op tegelijk meer detail en minder werk zit bij een beeld dat al op schermresolutie staat. De 12-punts ruimtelijke reconstructie is daar overbodig voor een onverschoven pixel. Bij een lagere bronresolutie blijft deze reconstructie relevant. De tweede prioriteit is voorkomen dat de verscherping een dun hooglicht uitbrandt of een donkere rand zwart maakt.

Maak onderscheid tussen interne rendergrootte, resolutie van het terrein en de uiteindelijke uitvoer. De vijf presets in `src/engine/vk_engine/core/gfx_quality.cpp` vragen 50, 50, 50, 59 en 72 procent per as. De terreinschaal daarboven is 50, 50, 75, 100 en 100 procent. Bij twee schalen van 50 procent is het terrein voor de reconstructie een kwart zo breed en hoog als het scherm. Dat is 1/16 van het aantal pixels. De feitelijke waarden hangen af van opgeslagen instellingen en backend. `src/engine/upscale_plan.h` geeft FSR 3 een eigen ondergrens, standaard 77 procent. Leg voor elk meetbeeld alle drie de resoluties en de werkelijk gekozen backend vast.

## Proeven buiten de game

De proefvarianten zijn apart gebouwd met `glslc --target-env=vulkan1.3 -O` en gecontroleerd met `spirv-val`, met en zonder `VIBE_REVZ=1`. Onderstaande aantallen zijn statische instructies uit SPIR-V, geen gemeten GPU-tijd. Een instructie in een lus kan vaker draaien en een vertakking kan haar overslaan.

| Experiment | Uitkomst | Betekenis |
| --- | --- | --- |
| Compose met directe kleurlezing in plaats van EASU | 105 → 94 OpImageSample, 7.296 bytes kleiner in beide dieptemodi | 11 minder sample-instructies in de gespecialiseerde variant. Een dynamische conditie geeft niet automatisch dezelfde besparing. |
| HDR-begrenzing in RCAS met de bestaande vijf kleuren | 105 → 105 OpImageSample, 260 bytes groter | Geen extra texturelezingen. De extra rekenstappen moeten nog op een GPU worden gemeten. |
| Grenzen van de 5×5 TAA-kernels bewaken | 15 → 15 OpImageFetch, 164 bytes groter | Voorkomt lezen buiten het scherm. |
| Grenzen van 3×3 TAAU bewaken en de buurt na het afkeuren van historie lezen | 5 → 5 OpImageFetch, 112 bytes groter | De lus kan bij een ongeldige vorige positie vervallen. |

De rekenproef met de formule uit `shaders/compose_upscale.glsl` gebruikte grijswaarden, vier gelijke buren en de standaardsterkte 0,916, die in compose wordt gehalveerd. Een centrum van 4,0 tussen vier buren van 0,1 wordt in deze functie ongeveer 999 vóór verdere verwerking. De latere begrenzing op 64 beperkt de uitschieter, maar herstelt het oorspronkelijke detail niet. Een centrum van 0,1 tegen 1,0 valt terug tot 0. Een vlak van 0,1 blijft correct 0,1. Dit is een synthetische stresstest, geen waarneming van een specifieke scène. Test vooral sneeuw, haar, glimmende randen, draden en natte stenen. Bloom leest eerder in de keten zijn eigen bron en is geen gevolg van deze late piek.

## Eerste ronde met de beste verhouding tussen risico en opbrengst

1. **Sla ruimtelijke reconstructie over bij gelijke resolutie.** `shaders/compose.frag` rond 784, 830 en 846. Het FSR-pad met ingevulde lucht vervangt het resultaat al door een directe kleurlezing. Op geometrie in het DLSS-pad kan EASU wel blijven staan. Test native, TAAU, FSR en DLSS apart. Controleer de afmetingen met `textureSize` en `pc.viewport.zw`. In `render/frame.cpp` rond 1724 bevatten x en y verpakte kleurinstellingen. Behoud de bestaande bemonstering bij verschoven uv’s voor regen, hitte en onderwaterbeelden tot die apart vergeleken zijn.
2. **Begrens RCAS per lokale kleuromgeving.** Gebruik het minimum en maximum van centrum en buren in de gecomprimeerde ruimte. Laat een kleine uitloop toe voor microcontrast en verklein die richting wit. De proef gebruikte maximaal 12,5% van het lokale bereik en 10% van de resterende ruimte tot wit. Controleer op verlies van fijn contrast. Behoud de uitsluiting van lucht bij silhouetten.
3. **Werk de mipkeuze bij als de schaal verandert.** `places/world_textures.cpp` rond 2037 berekent de bias met de verhouding tussen render- en schermbreedte. De enige aangetroffen aanroep staat in `vk_engine.cpp` bij initialisatie. `core/settings.cpp` en `core/setup.cpp` herbouwen de renderdoelen. Vergelijk na een wissel dezelfde scène met een koude start. Bij 50% is de formule −2 en bij 77% ongeveer −1,38. Ververs bij een verschil ook de streaming- en overgangssamplers en hun descriptors. Vernietig geen sampler zolang frames hem kunnen gebruiken.
4. **Voer TAAU alleen uit als de uitvoer wordt gelezen.** `render/post.cpp` selecteert TAAU pas na DLSS, FSR 3 en FSR 2. `render/frame.cpp` rond 1605 en 1964 controleert alleen de instelling en pipeline. Gebruik de effectieve bronkeuze en maak historie ongeldig bij de wissel. De winst geldt alleen bij overlappende instellingen. Gewone TAA levert ook invoer voor `render/bloom.cpp`.
5. **Herstel de buitenste pixels van TAA en TAAU.** `shaders/taa.frag` gebruikt ongeklemde coördinaten in de 5×5 variantie- en ruimtelijke filters. `taau.frag` doet hetzelfde in de 3×3 buurt. Klem de integercoördinaten op de bronafmetingen. Vergelijk alle vier de hoeken en een helder object dat uit beeld loopt.
6. **Bewaar transparantie in TAAU.** De invoer is de gewone kleurhistorie volgens `render/taa.cpp` rond 587. TAA bewaart de transmissie van effecten voor de lucht. TAAU schrijft altijd alfa 1. Bovendien leest compose bij verschillende resoluties alfa uit een andere texelbuurt dan de diepte. Gebruik op dit pad een bij de kleur passend transmissiesignaal. Test rook tegen de lucht en de randen van daken. Behandel DLSS-alfa apart.
7. **Laat nutteloze historische filtering vervallen.** In TAA wordt de variantiebuurt al gelezen vóór de controles op bruikbare historie. Controleer eerst geldigheid, positie en beweging. Houd het centrum, de eventuele ruimtelijke filter en de luchtalfa intact. Bij 3,5 interne pixels beweging per frame bereikt het normale TAA-gewicht nul. TAAU gebruikt 8 pixels. Test hoe vaak dit echt voorkomt en wat de vertakking kost.

## Scènes waarin scherpte verloren kan gaan

8. **Terrein.** `terrain_rm_resolve.frag` kiest met geldige historie een bilineaire huidige kleur. De ondergrens voor de huidige bijdrage is 0,006 vóór eventuele verdere correcties. Vergelijk stilstand, wegrijden en stoppen bij bestrating. Test een snellere verversing uitsluitend bij afwijkende lokale details. Laat het aantal raymarchstappen gelijk.
9. **Rotsen en wegen.** De wereldsampler is bewust begrensd op 4× anisotropie. Behoud die grens. Controleer eerst de verhouding tussen gewenste en beschikbare mip in `core/tex_stream_gpu.cpp` tijdens snel rijden. Een verscherpingsfilter kan een nog ontbrekende mip niet terughalen.
10. **Bomen dichtbij.** `veg_leaf.glsl` gebruikt voor de atlas expliciete gradiënten. De procedurele bladuitsnede bouwt tussen 34 en 62 meter af. Vergelijk op 30, 45 en 65 meter bedekking, vorm en textuur afzonderlijk. Houd de uitsnede in diepte en kleur gelijk. Verander de eerdere reductie van driehoeken pas als de geometrie aantoonbaar de oorzaak is.
11. **Bomen op afstand.** De impostors gebruiken al een scherptecorrectie tot 0,38 mip en een aflopende alfagrens. De tegelmarge gebruikt boven mip 2 een afgerond mipniveau. Onderzoek een sprong bij mip 3 met een langzame zoom. Test een continue, veilige marge binnen de atlas en controleer lekkage uit de buurtegels. Houd het aantal kijkrichtingen en de zichtafstand gelijk.
12. **Gras.** `grass_raymarch.frag` behandelt de wind voor bewegingsvectoren als subpixelbeweging. Vergelijk zonder en met wind bij dezelfde camerabeweging. Pas alleen bij zichtbare sporen de bewegingsvector aan met de bestaande buigfunctie. Houd dichtheid, paarse velden en zichtafstand gelijk.
13. **Bewegende bladeren en effecten.** `render/fsr3.cpp` geeft lege maskers voor reactieve en transparante oppervlakken door. Onderzoek eerst hergebruik van bestaande informatie over bewegende dekking. Een extra schermvullend masker vraagt geheugen en tijd. Test alleen als de bestaande bewegingsvectoren aantoonbaar onvoldoende zijn.
14. **Huid en kleding.** `skin_blur.frag` verdeelt licht op huid en kleding apart en slaat kleine bijdragen al over. Controleer gezicht, haarlijn, kraag en vingers vóór en na deze pass. Beperk bij lekkage eerst de gewichten over materiaal- en diepteovergangen. Behoud zachte huidverlichting.
15. **Schaduwen en indirect licht.** De eerdere optimalisaties hergebruiken berekeningen per 2×2 blok en vereenvoudigen verre schaduwgeometrie. Controleer contact onder voeten, kantelen bij het kasteel en schaduw onder bomen. Vergelijk foutieve historie bij zichtbaar wordende oppervlakken voordat het aantal stralen wordt verhoogd.
16. **Bewegingsonscherpte.** Het standaardprofiel zet `motion_blur` op 0,5. `mblur.comp` kijkt naar beweging uit een buurt van tegels. Vergelijk 0, 0,25 en 0,5 bij een wandelaar voor een stil hek en tijdens autorijden. Behoud de afzonderlijke instelling voor draaien van de camera. Dit is een stijlkeuze.
17. **Wolken en lucht.** `clouds.comp` gebruikt een geschiedenisgewicht tot 0,72 en wijst sterke dekkingssprongen af. Vergelijk dunne wolkenranden tijdens pannen met de lucht achter takken. Laat de gekoppelde schaduwdichtheid ongemoeid.
18. **Kleur en lens.** Isoleer filmkorrel, bloom, lensflare en belichting één voor één. Gebruik voor de proef minder korrel in middentonen en controleer of asfalt, donkere kleding en huid er rustiger uitzien. Houd subtiele dithering apart om kleurbanden te vermijden. Controleer ook de HDR-uitvoer.

## Acceptatie op een spelcomputer

Gebruik dezelfde GPU, driver, scène, tijd, seizoen, route, renderafmetingen en upscaler. Schakel framegeneratie en dynamische schaal tijdens de vergelijking uit. Wissel referentie en kandidaat af na het opwarmen van shaders en streaming. Herhaal elke meting minstens driemaal. Vergelijk de mediaan en het 99e percentiel van de echte frametijd, de afzonderlijke GPU-passes en het geheugengebruik. Behoud alleen wijzigingen met een zichtbaar voordeel en zonder reproduceerbare vertraging buiten de spreiding van de referentieruns.

Gebruik de bestaande controle voor poort, binnenplaats, daken en bos in beide seizoenen. Geef voor elke run een nieuwe uitvoermap mee.

```sh
python3 tools/perf/castle_winter.py --exe build/vibe.exe --out build/beeld-referentie --frames 1500
```

Gebruik voor de gewijzigde build ook de volgende varianten. Gebruik bij een vergelijking dezelfde benchmark en dezelfde profiler in beide builds. De extra regel met percentielen vereist de wijziging in `cpu_prof.cpp`. P50 en p99 gebruiken histogramstappen van 0,05 ms en zijn begrensd op 99,95 ms. De eerste 600 frames en frames met een screenshot tellen niet mee. Controleer de werkelijk gebruikte backend in de log bij een automatische terugval.

```sh
python3 tools/perf/castle_winter.py --out build/beeld-native --timings --backend taa
python3 tools/perf/castle_winter.py --out build/beeld-bos --timings --backend taau --scale 0.77 --views forest --motion sprint
python3 tools/perf/castle_winter.py --out build/beeld-rit --timings --backend fsr3 --scale 0.77 --views gate --motion drive
python3 tools/perf/castle_winter.py --out build/beeld-gezicht --timings --views gate --motion face
```

Herhaal de rit met `VIBE_TEST_ENGINE_SMOKE=0.3`. Isoleer effecten door telkens één van `VIBE_PFX_GRAIN`, `VIBE_PFX_BLOOM`, `VIBE_PFX_FLARE` en `VIBE_PFX_AUTO_EXPOSURE` op nul te zetten. Vergelijk ook `VIBE_PFX_MOTION_BLUR` op 0, 0.25 en 0.5. Controleer bij de gezichtsproef of de camera een lopende NPC heeft gevonden. Voeg langzaam pannen en een stop toe. Vergelijk opeenvolgende beelden op ware grootte. Houd bij elke proef de bestaande [bosmetingen](FOREST_PERFORMANCE.md) en [lichtmetingen](LIGHTING_PERFORMANCE.md) als referentie. De lokale Mac kan de volledige Vulkan-route met ray queries niet meten.

## Indirect licht en SVGF

De forward- en deferred-paden bewaren elk hun eigen indirecte licht. De optionele SVGF-filter werkt daarna op de scènekleur. De filter behoudt de oorspronkelijke alpha voor lucht en effecten. Bij een onderbreking of resolutiewissel begint de filter met nieuwe helderheidsstatistieken.

De verwijderde RGBA16F-texture scheelt 8 bytes per renderpixel. De twee RG32F- en twee RGBA16F-textures van de filter worden pas bij eerste gebruik aangemaakt. Tot die tijd is de totale besparing 40 bytes per renderpixel, circa 79 MiB op 1920×1080 en 316 MiB op 3840×2160. Dit betreft de interne renderresolutie en sluit uitlijning door de driver uit. Na uitschakelen blijven de vier textures beschikbaar tot de renderdoelen opnieuw worden aangemaakt.

Controleer met `python3 tools/perf/check_clarity.py` de shadervarianten en hun bindings. Hiervoor zijn glslc, spirv-val en spirv-dis nodig. Vergelijk op de doel-GPU met dezelfde camera en resolutie de tijden van `deferred_lighting`, `skin_blur` en `svgf`. De oude meting `deferred_blit` bevatte ook de kopie die nu is vervallen. Zie de [renderreview](RENDER_REVIEW.md) voor de meetresultaten en de vergelijkingsprocedure. Test bij een bewegende camera ook boomkruinen tegen de lucht, rook, felle lampen, aan- en uitzetten en een resolutiewissel.
