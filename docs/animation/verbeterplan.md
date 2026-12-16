# Animatie voor speler en NPC’s

## Nulmeting op het spelmodel

Het CPU-rapport met `assets/character/soldier.qanim` bevat 451 clips en 105 scenario’s. Gebruik de [bouwinstructies](movement_review.md) en draai daarna in de projectmap

```sh
build-gait/vibe_gait_report assets/character/soldier.qanim --details > beweging.csv
```

| Scenario | Glijden in cm/s | Meetparen | Voetframes met steun | Wat eerst bekijken |
| --- | ---: | ---: | ---: | --- |
| walk | 0,363 | 337 | 48,9% | Referentie voor vlakke grond |
| lab_ramp10 | 16,404 | 96 | 5,9% | Piek van 565,7 cm/s en 2,56 spiegelwissels per seconde |
| rock50_walk | 10,347 | 159 | 35,0% | Overgang naar de lagere ondergrond |
| lab_stairs | 7,020 | 388 | 19,7% | Welke trede draagt de voet bij de piek van 621,5 cm/s? |
| lab_turn180 | 0,280 | 119 | 15,1% | Linkerbeen rond 4,5 s en 30,5% gekruiste voetplaatsingen |
| hill60_across_run | onbekend | 0 | 0,0% | Controleer eerst of het personage hier steun hoort te hebben |

Een meetpaar vereist dezelfde steunvoet op twee opeenvolgende frames en vergelijkbare grondhoogte. In 24 scenario’s ontbreekt zo’n paar. Bij een sprong kan dat kloppen. Een enkele foutieve contactvlag kan het gemiddelde sterk verhogen. Bekijk de betreffende frames voordat je de IK sterker maakt. De rotatiepiek meet de verandering van de rotatie per frame en hangt dus af van de meetfrequentie.

## Lokaal uitgevoerd

1. **Gelijkmatig herstel.** `impact_layer` berekent de gedempte beweging analytisch. In de geïsoleerde proef daalde de grootste afwijking tegenover 120 fps bij 30 fps van 8,08 mm tot onder 0,5 mm. De proef vergelijkt elke 100 ms en blijft onder de gewrichtslimiet.
2. **Begrensde uitslag.** Op de hoeklimiet blijft de snelheid terug naar de rusthouding behouden. Alleen de uitgaande component verdwijnt.
3. **Minder werk per personage.** Alleen reagerende gewrichten bewaren hoek en snelheid. Opeenvolgende impulsen delen dezelfde toestand per gewricht. Zodra dit gewricht tot rust komt verdwijnt het uit de lijst.
4. **Hergebruik van een skelet.** Bij teleporteren worden oude reacties, heupvering en gebeurtenistellers opnieuw ingesteld. De test zag voorheen 20,4 cm verschil bij het hoofd.
5. **Herstel buiten beeld.** Op detailniveau 3 lopen bestaande reacties uit zonder een nieuwe pose te berekenen. Gebeurtenissen tijdens die periode worden bij terugkeer overgeslagen.
6. **Loslaten van steunpunten.** Bij overgang naar niveau 3 vervallen de voetankers, klimcontacten, bekkenhoogtecorrectie en lopende overgang tussen detailniveaus.
7. **Terug naar lopen.** Ook tijdens zitten en vaste clips loopt de vering van het bekken uit. Zo blijft de eerste stap na een lange actie vrij van een oude inzinking.
8. **Controleerbare loopmetingen.** De optie `--details` voegt meetvelden toe, waaronder meetparen, pieksnelheid, tijdstip van de grootste rotatiesprong, stapbreedte en langste periode los van de grond. De standaarduitvoer blijft gelijk.

## Steun en gewichtsverplaatsing

9. **Glijmoment.** `GaitMeter` geeft tijd, voet (0 links, 1 rechts), clipnummer, tijd in de clip en grondverschil bij de glijpiek. De nulmeting wees voor de trap en helling naar clip 163 op 2,699 s. De frame-export toonde een afgebroken herstelstap bij het omkeren vanuit stilstand.
10. **Contactcontrole.** `contact_conflicts` telt geclaimde contacten buiten de hoogteband of met meer dan 0,65 m/s verticale snelheid. Dit is een diagnose. Een bewegende vloer kan ook zo’n verschil veroorzaken.
11. **Afrollen.** Afzonderlijke meetparen voor de voorvoet en de geschatte hiel maken de invloed van afrollen zichtbaar. De hiel ligt in deze benadering op het verlengde van de lijn tussen teen en enkel. Het model heeft geen afzonderlijke hielsensor.
12. **Dragende trede.** Een vastgezette voet behoudt de hoogte van zijn steunvlak bij een plotselinge trede van 6,5 tot 32 cm binnen het bereik van het been. Het anker volgt verticale platformbeweging.
13. **Zwaaivoet.** Bij een bevestigde stoeprand controleert `feet` ook het punt op driekwart van de stap en voegt zo nodig extra teenruimte toe. Dit gebeurt alleen dichtbij.
14. **Afstap.** Zodra een lagere trede binnen bereik ligt en het andere been steun heeft, zakt het bekken maximaal 3,2 cm vooruitlopend op de stap.
15. **Ontbrekende gronddata.** `WalkContact` overbrugt één volledig ontbrekende meting na stabiele steun. Een sprong of snelle daling voorkomt die overbrugging.
16. **Dwarshelling.** De hoogte van beide voetankers stuurt een begrensde zijwaartse balanscorrectie.
17. **Klimsteun.** De laatst bruikbare hand blijft belast zolang beide zolen los zijn en de andere hand nog onvoldoende steun neemt. Een anker dat achter het lichaam verdwijnt mag los.
18. **Misstap.** Na kort steunverlies boven een nabije vloer krijgt de vrije voet bij herstel een boog van 0,23 s. De correctie vervalt bij een echte vlucht, snelle val of sprong.

## Bochten, tempo en lichaamstaal

19. **Spiegelkeuze.** Bij rustig lopen kost een spiegeling die de dragende voet verwisselt extra. Een gewijzigde route, snelle loop of zijwaartse beweging houdt voorrang.
20. **Draaipunt.** `turn_in_place` vergelijkt knieruimte en voetankers. De gekozen voet houdt iets langer steun. Een sterkere voorkeur verhoogde het glijden bij `scene_turn_step` en is teruggedraaid.
21. **Tussenpas.** Bij een voorspelde omkering verhoogt de animator het pasritme en geeft de vrije voet zijruimte. Bij een snelle draai begrenst hij daarnaast abrupte veranderingen in de zwaaibeweging.
22. **Remmen.** Bij een geplande stop worden de passen in de laatste 0,8 s geleidelijk korter door de cadans te verhogen. Dit is een tijdsbenadering van de laatste twee stappen. De routebesturing blijft eigenaar van de eindpositie.
23. **Eerste stap.** Bij een rechte start kiest de matcher zo mogelijk een spiegelvariant die de actuele gewichtsverdeling bewaart. Een afgebroken stap uit rust kan meteen weer steun nemen en laat de resterende voetlift geleidelijk los.
24. **Onderbroken acties.** Bij terugkeer uit een stoel of actie naar lopen begrenst `Inertializer` grote snelheidsverschillen in de armketen en verkort daar de overgang. Dit garandeert geen botsingsvrije handbaan langs elk meubel.
25. **Blikrichting.** De eerste voorspelde bocht stuurt na 90 ms consistente richting de bestaande oog-, nek- en borstbeweging. Expliciete blikdoelen houden voorrang.
26. **Armen bij muren.** Voor nabije voetgangers controleren gespreide metingen beide zijden op statische obstakels. Alleen de vrije arm aan de muurzijde zwaait minder ver.
27. **Draaggewicht.** NPC’s met een tas of gereedschapskist gebruiken de bestaande tegenhelling van `hold_layer`, afhankelijk van hand en voorwerp.
28. **Ademhaling.** Klimmen en hardlopen bouwen inspanning op. De ademdiepte loopt na afloop langzamer terug dan ze opbouwt.

## Groepen en schaalbaarheid

29. **Passeren.** De schouder aan de kant van de buur draait extra mee. De armzwaai wordt aan die kant kleiner.
30. **Passeerkant.** De vermijdingsberekening geeft maximaal 0,55 s na de laatste uitwijking een voorkeur aan de gekozen kant bij dezelfde tegenligger. Bij blokkade wordt opnieuw gekozen.
31. **Wachtrij.** Een bijna stilstaande voorganger lokt een korte aansluitpas of gewichtsoverdracht uit. Na 1,6 s krijgt het gewone uitwijken weer ruimte om een blijvend obstakel te passeren.
32. **Licht contact.** De schouder reageert bij voldoende onderlinge naderingssnelheid. Dezelfde wandelaar reageert vervolgens gedurende 0,65 s niet opnieuw.
33. **Groepsritme.** Wandelclips krijgen bij activering een individuele beginfase. Daarna volgt hun tijd de daadwerkelijk gelopen snelheid.
34. **Terugkeer.** Rustige herhalende activiteiten gebruiken de lokale animatieklok en een eigen fase. Die klok loopt door als het skelet is vrijgegeven. De bestaande stadsimulatie bepaalt welke activiteit nu geldt. Er wordt geen geschiedenis van afzonderlijke happen bijgehouden.
35. **Skeletten activeren.** De afstandsgesorteerde lijst laat per frame zes nieuwe zichtbare en twee andere lichamen toe. Onder 13 m, bij actieve handelingen en voor politie geldt die vertraging niet.
36. **Gedeelde poses.** Onder 32 pixels op niveau 2 delen gewone lopers een cache van 64 lokale poses per animatieset. De tijd wordt afgerond op 1/30 s. Spiegeling, lichaamsbouw en alle persoonlijke correcties komen daarna. Een bezette cacheplaats blokkeert geen andere werkthread.
37. **Beeldbeweging.** De verwachte verplaatsing van handen en voeten op het scherm bepaalt of een ver personage één update mag overslaan. Het systeem spreidt die updates over even en oneven frames.
38. **Regressiecontrole.** `tools/anim/compare_gait.py` vergelijkt twee rapporten met dezelfde scenario’s. Het geeft exitcode 1 bij achteruitgang buiten de toleranties. Minder contactdekking kan geen verbetering van de glijscore opleveren. De looptijd van de CPU-proef is informatief.

## Resultaten met het spelmodel

| Scenario | Glijden voor en na in cm/s | Grootste positieschok voor en na in cm |
| --- | --- | --- |
| lab_ramp10 | 16,404 → 6,247 | 18,849 → 16,639 |
| lab_stairs | 7,020 → 2,949 | 18,780 → 15,888 |
| lab_turn180 | 0,280 → 0,280 | 25,094 → 23,260 |
| strafe_run | 0,089 → 0,089 | 18,922 → 13,843 |
| rock50_walk | 10,347 → 10,351 | 7,378 → 7,378 |

De positieschok is de verandering van de gewrichtssnelheid omgerekend naar een frame van 1/60 s. Bij de helling bleven 96 meetparen beschikbaar en op de trap 388. De 24 scenario’s zonder meetparen blijven buiten de glijvergelijking. De alternatieve lokale LaFAN-set heeft 760 clips. In `strafe_run` bleef het glijden daar na beperking van de herstelstap tot starts uit rust op 1,971 cm/s.

Bij twintig wandelaars met dezelfde clip en verschillende fasen leverden 424 van 1.800 aanvragen een cachetreffer op. De geschatte afwijking op 32 pixels hoogte bedroeg gemiddeld 0,098 pixel en maximaal 0,671 pixel. De lokale poses nemen voor dit skelet maximaal 111.104 bytes aan transformatiegegevens in. In vier afwisselende microproeven van 1.200 frames lag de mediaan van de vier medianen voor twintig clipmetingen op 11,35 µs zonder en 9,73 µs met cache. De spreiding in de langzaamste frames was groter. De totale frametijd en zichtbare kwaliteit in een drukke spelwereld vragen een aparte controle in de renderer.

Bewaar voor een volgende wijziging de uitvoer van `--details` als `voor.csv`. Gebruik na het opnieuw bouwen dezelfde animatieset en dezelfde opties.

```sh
build-gait/vibe_gait_report assets/character/soldier.qanim --details > na.csv
python3 tools/anim/compare_gait.py voor.csv na.csv
build-gait/vibe_gait_report assets/character/soldier.qanim --only=lab_ramp10 --frames=helling.csv
```
