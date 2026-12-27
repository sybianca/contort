# Contort — contrat V1 proposé

Voir [architecture](ARCHITECTURE.md) et [maquettes](ui/README.md). Stéréo, 44,1 à 192 kHz. Le preset Init donne une coloration douce. Le neutre de mesure s’obtient par Mix global nul, Duck nul, gains globaux à zéro et aucun Solo.

## Décisions retenues

[Studio](ui/studio.html) sert de référence à l’éditeur. Contort adopte la [licence AGPLv3](../LICENSE), avec la convention AGPL-3.0-only de Confine. La cible de retard fixe est de 84 échantillons dans les trois modes et en bypass, soit 1,75 ms à 48 kHz. Le prototype confirme ce pic sur impulsion. La compensation en hôte reste à vérifier.

## Registre stable

Préfixer chaque suffixe de bande par low., mid. ou high. Ordre des choix = indices entiers depuis zéro. Tous les paramètres du tableau sont automatisables, continus linéaires dans l’unité affichée sauf mention log (min × (max/min)^u pour u normalisé). Booléens Off/On et choix au cran le plus proche. Valeurs initiales communes aux trois bandes.

| ID | Libellé | Plage ou choix | Initial |
|---|---|---|---|
| .type | Type | Saturation, Overdrive, Distortion, Fuzz | Saturation |
| .drive | Drive | −12…36 dB | 0 |
| .character | Character | 0…100 % | 50 |
| .tone | Tone | −100…100 % | 0 |
| .level | Level | −36…12 dB | 0 |
| .mix | Mix | 0…100 % | 100 |
| .solo | Solo | Off/On | Off |
| .bypass | Bypass | Off/On | Off |
| split.low | Low / Mid | 40…2000 Hz log | 200 |
| split.high | Mid / High | 400…16000 Hz log | 4000 |
| input | Input | −24…24 dB | 0 |
| drive | Global Drive | −24…24 dB | 0 |
| mix | Global Mix | 0…100 % | 100 |
| output | Output | −24…24 dB | 0 |
| autoGain | Auto Gain | Off/On | Off |
| quality | Oversampling | ×2, ×4, ×8 | ×4 |
| bypass | Bypass | Off/On | Off |
| duck.depth | Duck | 0…36 dB | 0 |
| duck.target | Target | Low, Full | Low |
| duck.source | Source | Internal, Sidechain | Internal |
| duck.sensitivity | Sensitivity | −36…36 dB | 0 |
| duck.attack | Attack | 0,1…100 ms log | 5 |
| duck.release | Release | 10…2000 ms log | 180 |

39 ID, par exemple low.drive. Figer ordre Low puis Mid puis High puis communs, version JUCE 1, exporter et contrôler les correspondances numériques avant publication. Ne jamais recycler un ID.

- Coupures à −6,02 dB par paire LR4, pente asymptotique 24 dB/octave. Low part de DC et High va à Nyquist. Axe visible 20 Hz–20 kHz. Glisser ou saisir en Hz limite la poignée active à une octave de l’autre. En automation, conserver les deux demandes bornées, calculer f1 = min(demande basse, demande haute/2), f2 = demande haute, afficher les valeurs effectives. Traiter les événements simultanés ensemble. Interpoler les deux logarithmes sur 30 ms avec le même avancement à chaque nouvelle paire, sans réécriture hôte.
- Autres rampes depuis la valeur courante sur 10 ms en dB, points ou log temps. États Solo, Bypass, Target, Source et Auto Gain par fondu linéaire 10 ms, Type et qualité selon architecture. Au chargement à froid initialiser directement. Solo multiple = union, aucun = toutes. Bypass de bande conserve Solo et Duck. Bypass général coupe aussi Input et Output.
- Link est un bouton par panneau. Pour un geste local sur un des cinq continus liés, borner le delta à [max(minᵢ−vᵢ), min(maxᵢ−vᵢ)] depuis les valeurs au début du geste. Publier un geste par membre et une seule annulation collective. Une bande non liée agit seule. Lecture hôte, preset, restauration et A/B affectent uniquement les ID transmis, sans propagation. Si l’hôte reprend un membre pendant un geste, terminer le groupe avant application. Drive effectif = somme locale et globale, −36…60 dB, sans modifier la base.
- Mix linéaire pour signaux corrélés. Pour le sec s et l’humide w après Level, sortie de cellule audible = s + globalMix × bandMix × (w−s), fractions 0…1. À zéro on entend le sec filtré en phase, ducking inclus.

## Caractères et égalisation

x = entrée de bande interpolée multipliée par 10^(Drive effectif/20), bornée à ±64. c = Character/100. Évaluer à la fréquence interne. Les états sont individuels par bande et canal sauf commande de porte stéréo.

| Type | Loi et mémoire | Effet attendu |
|---|---|---|
| Saturation | b = 0,45c. tanh(x+b) − tanh(b). Sans mémoire. | Pente 1−tanh²(b) au repos, courbure asymétrique et H2 croissante à petit signal. |
| Overdrive | z = x + 1,5c BP(x), passe-bande biquad à gain crête unité 900 Hz Q 0,8. (1−c) atan(2z)/atan(2) + c tanh(3z). | Accent médium avant compression, pente près de zéro de 2/atan(2) à 3, genou plus rapide. |
| Distortion | p = 2+30c. x/(1+abs(x)^p)^(1/p), double, forme équivalente sign(x)/(1+abs(1/x)^p)^(1/p) si abs(x)>1. | Pente unité, symétrie impaire, limite proche du clip dur. |
| Fuzz | b = 1,2c. g × [tanh(12x+b)−tanh(b)]. e suit max(abs(xL),abs(xR)) avec constantes 0,5/25 ms. t = 0,08c². g = 1 si c nul, sinon u²(3−2u), u = clamp((e−t)/t,0,1). | Forte pente porte ouverte, extinction progressive sous le seuil, polarisation asymétrique. |

Après décimation, retirer le continu avec un passe-haut unipolaire 3 Hz normalisé à Nyquist sur chaque humide (même état à travers les changements). Tone applique un plateau haut à 1,5 kHz, pente S=1, gain 12 × Tone/100 dB, identité à zéro. Ni Tone ni la porte ne recoupent les bandes.

Auto Gain par bande avant Level. Comparer les énergies stéréo pondérées K du sec aligné et de la sortie Tone sur 3 s glissantes, correction 10 log10(Esec/Ehumide) limitée à ±12 dB, variation ≤2 dB/s en régime actif. Geler sous −60 dBFS sur l’une des voies de comparaison ou porte fermée. Suivre en arrière-plan, fondre à l’activation. Les gains Level, Output, le mélange et Duck restent hors mesure. Pas de garantie de crête ni de sonie identique pour une transformation extrême.

## Kick de contrôle

Internal après Input avant LR4, Sidechain indépendant d’Input, mono dupliqué. Pour chaque source calculer r = clamp(max(abs(L),abs(R)) × 10^(Sensitivity/20),0,1). Fondre les commandes avant l’enveloppe. Suivi a ← r + (a−r) exp(−1/(Fs τ)), τ = Attack si r>a sinon Release, en secondes. Réduction R = Duck × a en dB. G = 10^(−R/20). Low applique G à toute la cellule grave, harmoniques comprises. Full applique G à la somme sèche et humide. Pour une transition q de Low à Full, interpoler les deux sorties complètes, soit G constant sur Low et 1+q(G−1) sur Mid/High. Afficher la réduction appliquée sur Low et la cible, zéro en bypass stabilisé.

Aux absent = r nul et « No sidechain ». Bus actif mais silencieux sous −90 dBFS pendant 500 ms = « No signal », sans présumer du routage. Relâcher sans secours interne. À Duck zéro, gain unité même si le détecteur continue.

## Identité et interface

Proposition JUCE Cnfp/Cntr, AU aufx/Cntr/Cnfp, bundle et CLAP org.confine.contort, FUID VST3 générés à figer par manifeste. Confine utilise Cnfp/Cnfn et org.confine.confine. Presets .contort sous ~/Library/Audio/Presets/Confine Project/Contort, %APPDATA%/Contort/Presets ou ${XDG_DATA_HOME:-~/.local/share}/Contort/Presets. Usine embarquée en lecture seule, utilisateur par écriture atomique.

JSON UTF-8 product=org.confine.contort, schema=1, kind=preset ou session. Preset contient nom et carte des valeurs physiques sauf bypass global et Solo (remis à Off). Session contient les deux cartes complètes, case active, bypass global commun, indicateurs Link, verrou, sélection, spectres et correction Auto Gain en dB des trois bandes. B initialement absent copie A à la première visite. Undo par case hors session. Clic sur Global Mix ou L verrouille uniquement le rappel de presets, jamais A/B ou l’hôte. Refuser produit étranger, version future ou données invalides sans mutation. ID inconnu ignoré, absent initialisé par défaut, migrations versionnées.

Sélection par zone ou panneau sans événement audio. Courbe commune entrée pré-Drive ±1, sortie moteur avant DC ±2, diagonale unité. Partager la fonction pure du moteur avec ui/, BP au repos (contribution nulle), porte ouverte. Point réel = paire entrée/sortie instantanée du canal le plus fort, pouvant quitter la courbe. Spectres optionnels après Input et après Output, cible marquée indépendamment des poignées. Navigation Tab, flèches, saisie précise, double clic de rappel, Shift pour déplacement fin. Échelle 75–200 %.

## Recette — objectifs et seuils

Voir la [campagne locale C01 à C06](measurements/README.md). Les seuils restent ceux de la conception. Les modes et états propres à l’hôte seront vérifiés lors de son intégration.

Sauf indication, 48 kHz, blocs 128, ×4, stéréo, niveaux crête. Conserver WAV, paramètres, version, matériel et scripts. Niveaux résiduels RMS relatifs au témoin sauf dBFS.

| Test | Stimulus et méthode | Seuil proposé |
|---|---|---|
| R1 | Sweep 20 Hz–20 kHz, 20 s à −18 dBFS, neutre, paires 40/400, 200/4000, 2000/4000, 2000/16000 et 40/16000. Déconvolution puis soustraction de A2(A1(x)) retardé de D. | ±0,05 dB, résidu < −95 dB. Vérifier aussi −6,02 ±0,05 dB à chaque jonction isolée. |
| R2 | Impulsion avec séparateur neutralisé pour isoler D, moteur identité sans DC ni Tone. Chaque qualité, chaque bande, sec et humide, test de pente de phase et pic. Puis bruit avec moteur actif et neuf couples de Mix 0/50/100, comparer aux prises s,w synchronisées. | Pic à D déclaré, écart de groupe <0,1 échantillon jusqu’à 18 kHz, creux identité <0,1 dB, erreur de mélange <−90 dB. D = 84 échantillons dans chaque mode. |
| R3 | Basculer chaque bypass, Solo double et global sur bruit avec Duck, Input et Output actifs. Soustraire les références routées après fondu. | <−95 dB, bypass général égal à l’entrée retardée, autres bandes inchangées. |
| R4 | Chaque moteur isolé, sinus cohérents 997 et 7001 Hz à −6 dBFS, Drive +12, c=0,5, FFT 1 s après 3 s. Sommer puissance hors DC et harmoniques légitimes sous Nyquist, comparer ×2/4/8 et référence ×64 filtrée. Tester aussi Low seul à 90 Hz, Distortion +24. | À 997 Hz alias <−30/−40/−50 dBc respectivement, à 7001 Hz viser −15/−20/−25 dBc. H3 à 270 Hz >−35 dBc sur Low. Mesurer aussi rejet FIR ≥80 dB dès 0,55 Fs de chaque étage (Fs avant doublement). |
| R5 | Chaque moteur, c=0/0,5/1, Drive extrêmes, sinus puis silence 60 s, impulsions ±16, NaN et Inf. Moyenne sur 1 s entière en régime, scan des états. | DC <−80 dBFS, dernière seconde <−120 dBFS, zéro non-fini ou dénormal persistant. |
| R6 | Injecter 60/900/9000 Hz aux cellules, kick gauche externe puis palier unité, Duck 12, Sensitivity 0, Mix 0 et 100. Comparer les gains par branche aux enveloppes calculées, débrancher l’aux avec Internal fort. | Low seul puis trois bandes à −12 ±0,1 dB au plateau, autres à 0 ±0,01 en Low. L/R identiques, 63,2 % attaque et 36,8 % retour à ±1 échantillon après D. <0,1 dB après 5 Release, indication correcte, compteur ±0,2 dB sur plateau. |
| R7 | Alterner limites des coupures à 20 Hz, blocs 1/64/511, inverser ordre d’événements simultanés. Sur sinus 80 Hz à −18 dBFS basculer moteurs, qualités, bypass et cibles, comparer à un fondu de rendus parallèles préamorcés. | Rapport ≥2 à chaque trame, sortie indépendante de l’ordre à 1e−6 près, erreur de transition <−75 dB, aucun saut sur silence >−100 dBFS. |
| R8 | Lier Drive 10/34/0, demander +6 puis Global Drive +6, rejouer les gestes enregistrés, reproduire sur les quatre autres continus aux deux bornes. Tester 100 cycles de presets, verrou, A/B, Undo, session et fichier Confine. | 12/36/2 puis effectifs 18/42/8, aucune double propagation, erreur normalisée ≤1e−6, états discrets exacts, fichier étranger refusé. |
| R9 | Release, M1 de référence puis Intel identifié, 44,1/48/96/192 kHz × blocs 32/128/512 × trois qualités, 60 s après chauffe, trois Fuzz, UI ouverte/fermée et transitions. Instrumenter allocations et files. | p99 <25 % de la durée du bloc à 48/128 ×4, <80 % ailleurs, aucun dépassement, zéro opération interdite, mémoire bornée même UI bloquée 10 s. |
| R10 | auval, pluginval, clap-validator selon format, puis Live VST3/AU et Reaper trois formats avec Confine, routage kick, compensation, sauvegarde et réouverture. | Zéro erreur, deux identités distinctes, aucun preset croisé, décalage résiduel bypass compensé 0 échantillon, R6 et R8 reproduits. |
| R11 | Même extrait autorisé de basse, voix, batterie, bus et mix, rendus des quatre types à ±0,5 LU intégrés par trim externe. Test aveugle après familiarisation. Auto Gain seul sur coloration modérée, comparer après 10 s, puis modifier Level et Output de 3 dB à Mix plein, bande isolée. | ≥15 identifications sur 20 par auditeur, écart Auto Gain ≤2 LU, variation de crête relative au RMS sur attaque <1 dB imputable à la correction, chaque gain manuel +3 ±0,1 dB. |
| R12 | Parcourir les trois panneaux et le graphe au clavier et à la souris aux deux zooms, déplacer les poignées, activer les spectres, échantillonner 257 points par type. | Aucun contrôle masqué, zéro événement audio à la sélection, saisie à 1 Hz, courbe à 1e−5 du noyau en conditions statiques, indicateurs lisibles en gris. |
