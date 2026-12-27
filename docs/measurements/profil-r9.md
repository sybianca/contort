# R9 : profil du moteur

## Revue du protocole

Les [mesures CPU](profile-review.txt) utilisent désormais la fréquence indiquée dès la préparation du moteur. Les transitions incluent le coût de la commande et distinguent aller et retour, p99 et maximum. La colonne steady_p50 mesure le régime avant chaque changement.

Lors d’une bascule simultanée de type, qualité, Drive et coupures à 192 kHz, les maxima CPU aller/retour valent 64,8/57,0 % par blocs de 32, 43,7/41,1 % par blocs de 128 et 114,8/106,4 % par blocs de 512. Une compilation a chevauché une partie de la campagne. Ces chiffres décrivent cette exécution sur M4 et ne constituent pas une garantie de performance.

Le [test cadencé court](paced-review.csv) couvre deux secondes par configuration sur Apple M4. Les échéances restent fixes. À 192 kHz pour 128 puis 512 échantillons, le calcul dépasse le budget sur 21 puis 23 blocs. On compte respectivement 28 et 47 fins de bloc tardives, plus deux périodes entièrement sautées dans chaque cas. Aucun dépassement observé dans les quatre autres configurations. Cette fenêtre courte sert à reproduire le problème. Elle ne permet pas de comparer les taux à ceux de la campagne initiale.

Le [banc AUv2](../../tools/AuProbe.cpp) charge le composant installé sans périphérique audio. Après quatre secondes de chauffe, il alterne ×4 Fuzz et ×8 Distortion sur les trois bandes environ toutes les 100 ms avec Auto Gain actif. Le chronomètre inclut les écritures et le rendu. Le contrôle des paramètres et de la latence déclarée intervient ensuite. Les pourcentages rapportent le temps écoulé au budget d’un bloc. Un dépassement hors ligne ne démontre pas une coupure audible.

```sh
build/dev/contort-profile
build/dev/contort-profile realtime-quick
build/macos-release/contort-au-probe 60
```

### Résultat de l’AU installé

[Mesures brutes](au-review.csv), 60 secondes audio par cas, build universel Release exécuté en arm64. Les 39 noms de paramètres sont distincts. L’hôte a relu la qualité et les trois types après chaque changement. La latence déclarée est restée à 84 échantillons. Les sorties sont finies et non silencieuses.

| Hz | Bloc | p99 mural | Maximum mural | Dépassements |
|---:|---:|---:|---:|---:|
| 48 000 | 32 | 7,51 % | 26,39 % | 0 / 90 000 |
| 48 000 | 128 | 7,37 % | 9,23 % | 0 / 22 500 |
| 48 000 | 512 | 7,37 % | 19,71 % | 0 / 5 625 |
| 192 000 | 32 | 30,15 % | 369,10 % | 3 / 360 000 |
| 192 000 | 128 | 29,46 % | 33,14 % | 0 / 90 000 |
| 192 000 | 512 | 28,97 % | 39,21 % | 0 / 22 500 |

Les deux bancs diffèrent par leur cadence, leur signal et leur environnement d’exécution. Le temps mural inclut d’éventuelles interruptions du thread. La cause des dépassements reste indéterminée. R9 reste ouverte pour les essais dans Live et Reaper.

## Campagne initiale (ancien protocole)

27 décembre 2026, Apple M4, build natif arm64 Release, charge moyenne de la machine entre 1 et 3. Outil [Profile.cpp](../../tools/Profile.cpp). Aucun code du moteur modifié, aucun seuil changé. **R9 reste ouverte.**

```sh
cmake --build build/dev --target contort-profile
build/dev/contort-profile
taskpolicy -b build/dev/contort-profile
build/dev/contort-profile realtime
```

Sorties brutes : [étages](profil-r9-etages.txt), [cœurs économes](profil-r9-coeurs-economes.txt), [temps réel](profil-r9-temps-reel.txt).

## Coût de calcul, thread au premier plan

Régime établi à 48 kHz, ns par trame stéréo. 100 % d’un cœur vaut 20 833 ns.

| Qualité | Saturation | Overdrive | Distortion | Fuzz |
|---|---|---|---|---|
| ×2 | 328 | 379 | 428 | 347 |
| ×4 | 482 | 607 | 727 | 557 |
| ×8 | 824 | 1044 | 1302 | 1003 |

Répartition en ×4, Saturation (482 ns) :

| Poste | ns | Part |
|---|---|---|
| 3 voix suréchantillonnées (88 chacune) | 264 | 55 % |
| 3 Post, DC, Tone, Auto Gain (34 chacun) | 102 | 21 % |
| Séparateur | 18 | 4 % |
| Reste, par différence : mélange, gains, retards, ducking | ~98 | 20 % |

Auto Gain actif ou non ne change rien : la mesure tourne toujours.

Les transitions font tourner deux voix par bande. À 192 kHz par blocs de 32, le chiffre de 43 % publié initialement correspond à une médiane de maxima dans un seul sens. Il ne borne pas le coût d’un bloc. Le tableau initial de régime établi extrapolait la colonne 192 kHz depuis 48 kHz.

## Sensibilité à l’ordonnancement

- Sous `taskpolicy -b` (tâche de fond), le même moteur coûte **4,6 à 5,9 fois plus**. Les transitions à 192 kHz atteignent 318 %. C’est une borne défavorable, pas la situation d’un hôte.
- Thread temps réel cadencé (politique time-constraint, sans audio workgroup), 30 s par cas, deux exécutions : aucun dépassement à 48 kHz, ni à 192 kHz / 32. **Dépassements à 192 kHz / 128 (18 189 puis 27 772 blocs sur 45 000) et 192 kHz / 512 (1 746 puis 2 882 sur 11 250).** La médiane y est 4 à 12 fois le coût établi mesuré au premier plan.

L’écart entre 32 et 128 échantillons n’est pas expliqué. L’hypothèse est que macOS choisit un cœur ou une fréquence bas pour ce thread peu chargé ; le cœur utilisé n’a pas été relevé. Cette émulation ne reproduit pas un hôte, qui rattache ses threads à un audio workgroup. **À vérifier dans Live et Reaper à 192 kHz / 128 et 512**, en changeant l’Oversampling pendant la lecture.

## Gains possibles dans le moteur

| Piste | Gain estimé | Effet sur le son |
|---|---|---|
| Demi-bandes en SIMD sur les deux canaux | Filtre 31 % plus rapide (14,4 → 9,9 ns), soit environ 8 % du moteur en ×4, 12 % en ×8 | Aucun : sorties identiques bit pour bit sur l’essai |
| Courbe Distortion (deux `pow` par échantillon, 14 ns contre 3 à 7 pour les autres) | Jusqu’à la moitié du coût en ×8 Distortion | Change le calcul : R4 à revalider |
| Gains constants recalculés à chaque échantillon (`pow`, `log10`) | Non mesuré isolément, compris dans le « reste » | Aucun si mis en cache à l’identique |

Écartés par la mesure : `Voice::prepare` coûte 0,2 à 0,4 µs par appel, et la reconstruction de la courbe pendant une rampe de Drive environ 4 ns par trame.

Aucune de ces pistes ne rattrape un facteur 5. Elles ne suffiront donc pas, seules, à fermer R9 dans les conditions défavorables ci-dessus. Ordre proposé : d’abord la mesure en hôte, puis la piste SIMD si la marge manque.
