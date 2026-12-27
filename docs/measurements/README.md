# Recette locale — C01 à C06

macOS arm64, Apple Clang 21.0.0, CMake 4.3.4, Ninja Release, calcul double, 48 kHz sauf indication. [Commandes de reproduction](../../README.md). Les sept suites CTest passent. Le contrôle de charge R9 est exécuté séparément. La session DAW et les écoutes humaines ne font pas partie des résultats ci-dessous.

## R1 et R7 — séparation

Sur cinq balayages logarithmiques de 20 s à −18 dBFS, soustraction de deux passe-tout du second ordre, calculés séparément en forme directe I. Les résidus RMS relatifs en dB sont respectivement −226,14 (40/400), −250,10 (200/4000), −294,77 (2000/4000), −293,86 (2000/16000) et −226,14 (40/16000). Reproduire avec `build/contort-tests '20 s*' -s`.

[Réponses complexes](response.csv) obtenues par transformée directe d’une impulsion sur 12 000 trames, 301 fréquences par paire. Écart maximal de la somme inférieur à 1e−9 dB. Phase en degrés repliée, hors délai hôte. La modulation utilise ici des biquads transposés. Les tests de mouvement à 20 Hz de 44,1 à 192 kHz vérifient le rapport, la finitude et les crêtes. Sur un cycle de changements à 20 Hz, la comparaison avec un second calcul mobile en série à 48 kHz donne −227,31 dB de résidu. La modulation continue doit encore être écoutée.

## R2 et R3 — alignement

| FIR par étage | Rejet par étage en dB | Écart maximal à 18 kHz ou moins, ×2 / ×4 / ×8 | Pic après compensation |
|---|---|---|---|
| 129/65/33, candidat écarté | 104,6 / 58,0 / 33,4 | 0,0001 / 0,0219 / 0,3915 dB | 84 |
| 97/97/97, prototype retenu | 81,55 / 81,55 / 81,55 | 0,0015 / 0,0029 / 0,0044 dB | 84 |

Comparaison exploratoire des impulsions par FFT 262144 points. Les tests du candidat retenu contrôlent aussi directement la symétrie, le pic et la phase centrée jusqu’à 18 kHz par pas de 100 Hz, et le rejet sur 4097 fréquences. Les coefficients sont reproductibles avec la recette SciPy dans [Oversampler.h](../../engine/Oversampler.h). Les retards avant complément valent 48, 72 et 84 échantillons. Le complément coûte 36, 12 et 0 échantillons respectivement. La déclaration à l’hôte reste à tester.

Les neuf combinaisons de Mix sont testées avec un clip retardé, ainsi que Solo, bypass et réduction injectée. La dernière colonne du CSV de réponse simule un mélange **figé à 50 %** entre somme neutre et bypass brut aligné. À 200/4000 Hz, le point de grille à 191 Hz chute à −60,31 dB. Cette opposition de phase ne mesure pas la perte temporelle du fondu réel. Sur le fondu linéaire complet de 10 ms déclenché après une seconde de sinus, le rapport RMS sortie/entrée retardée vaut −0,16 dB à 80 Hz et −4,76 dB à 191 Hz. Le creux dépend de la phase de départ. Le bypass stabilisé restitue bien le signal brut retardé.

## R4 — repliement spectral

Les [24 mesures statiques](reference.csv) et les [24 mesures avec mémoire et retrait DC](dynamic.csv) passent les seuils. À −6 dBFS, Drive +12 dB et Character 50 %, la pire marge vaut 0,58 dB sur Fuzz à 997 Hz en ×8. La troisième harmonique d’une fondamentale Low de 90 Hz reste au-dessus de −35 dBc à 270 Hz. Les harmoniques peuvent donc dépasser la coupure de 200 Hz.

| Moteur dynamique | 997 Hz ×2 / ×4 / ×8 en dBc | 7001 Hz ×2 / ×4 / ×8 en dBc |
|---|---|---|
| Saturation | <−150 / <−150 / <−150 | −69,44 / −95,82 / −95,82 |
| Overdrive | −65,58 / −65,59 / −65,59 | −32,73 / −64,52 / −87,15 |
| Distortion | −84,94 / −85,05 / −85,03 | −40,19 / −59,70 / −88,51 |
| Fuzz | −48,69 / −50,58 / −50,58 | −17,36 / −27,68 / −42,83 |

Référence indépendante des FIR de production, calculée sur 3 072 000 phases à ×64. Les deux fréquences entières parcourent la grille dans un ordre différent. La projection conserve le continu et les harmoniques sous Nyquist, puis applique la phase du retard déclaré. Pour la variante dynamique, réponse analytique du passe-bande à 900 Hz en régime établi, contrôle que la porte ne se ferme pas et retrait DC à la fréquence hôte. Les mesures de sortie couvrent une seconde après trois secondes de chauffe.

La colonne alias_dBc mesure le résidu après retrait de la composante continue et des harmoniques légitimes du signal mesuré. La colonne reference_error_dBc inclut aussi les variations de ces composantes face à la référence idéale. Le critère de repliement porte sur le premier chiffre. Exemple Fuzz ×8 à 997 Hz, −50,58 dBc de repliement pour −41,42 dBc d’écart total. En dessous de −120 dBc, traiter les résultats comme un plancher numérique.

Les [mesures Parseval initiales](alias.csv) et celles du [candidat 129/65/33](candidate-alias.csv) restent archivées avec les charges courtes [97/97/97](cpu.csv) et [129/65/33](candidate-cpu.csv). Le coût ×8 supérieur du filtre de 97 coefficients est justifié par R2 et le rejet minimal par étage.

## R5 et R7 — états, stabilité et transitions

Les [24 essais aux limites](stability.csv) croisent les quatre moteurs, Character 0/50/100 % et Drive effectif −36/+60 dB. Chaque essai injecte des valeurs invalides, une impulsion ±16 puis trois secondes de sinus à 997 Hz et 60 secondes de silence, en ×4 à 48 kHz. Valeur absolue maximale de la moyenne gauche sur la troisième seconde de sinus, 3,34 × 10⁻¹⁵. Crête des deux canaux nulle sur la dernière seconde. Aucun échantillon de sortie non fini ou dénormalisé.

La transition Saturation ×2 vers Overdrive ×8 est comparée à deux voix calculées séparément avant un état Post commun, à 80 Hz. L’erreur respecte −75 dB. Les rafales de demandes convergent vers le dernier choix. Les tests de contrôle incluent les gains d’entrée et sortie, Solo multiple, les neuf couples de Mix dans les trois qualités et le suivi de la porte sur les deux canaux. L’ordonnancement de vrais événements d’hôte reste en C07.

## R6 — basse et kick

Le détecteur est vérifié à 44,1/48/96/192 kHz. Le compteur commence à la trame 84. Les essais vérifient les points à une constante de temps, le statut après 500 ms de silence, la coupure du bus et la reprise. En intégration, une clé sur le canal gauche commande les deux canaux. L’oracle isole la cellule Low et la somme Mid + High, puis applique une enveloppe indépendante à la cible voulue. L’écart maximal doit rester sous 1e−10 en amplitude à Mix 0 et 100 %. Le test de changement de cible contrôle les 480 trames du fondu à 48 kHz.

Les rendus de six secondes emploient 60/900/9000 Hz et un kick synthétique. La [trace de réduction](kick.csv) est alignée sur les WAV. La disparition du bus à 2 s laisse 0,00445 dB à 3 s. Après reconnexion à 4 s, la réduction atteint 9,51 dB à 4,1 s. Les fichiers de commande et de sortie restent séparés.

## R11 — préparation d’écoute

Les [20 rendus](loudness.csv) utilisent cinq sources synthétiques de dix secondes. Les trims sont constants et externes au moteur. L’écart maximal observé entre deux moteurs sur une même source est de 0,1 LU après égalisation. La plus forte crête échantillonnée est de −1 dBFS. Les essais d’Auto Gain vérifient le suivi à 2 dB/s, le gel porte fermée, le rapport 2:1, puis les variations de Level et Output de +3 dB et le ducking de −12 dB à correction stable. Le seuil d’identification de 15/20 demande encore un auditeur.

## Arbitrage des filtres

Le [banc indépendant SciPy](filters.csv) applique à chaque étage une interpolation et une décimation complètes. Ses mesures temporelles concernent uniquement cette implémentation hors ligne. Les CPU C++ sont mesurés séparément. La dispersion est l’étendue du retard de groupe jusqu’à 18 kHz. La fraction d’énergie avant le pic renseigne sur la réponse précoce, sans prédire sa perception.

- La série 193/97/49 impose 126 échantillons en ×8 avant tout complément. Elle sort du budget de 84, et son dernier étage n’atteint que 45,92 dB de rejet.
- L’IIR elliptique respecte 82 dB de rejet et donne un pic à 6 échantillons en ×8. Sa dispersion de 5,98 échantillons creuse le mélange à 50 % jusqu’à −10,24 dB malgré le recalage du pic.
- La cascade 97/97/97 reste à 84 échantillons en ×8. Le minimum au mélange se situe à −0,0022 dB et la part d’énergie avant le pic à 0,343 %. C’est le seul des quatre candidats qui satisfait simultanément R2, le rejet minimal R4 et la latence fixée.

## R9 — qualification séparée du temps réel

Chaque combinaison de facteur, fréquence et taille de bloc traite 60 secondes de signal après chauffe. Une valeur de 100 % correspond à la durée du bloc. Le chronomètre mural inclut les interruptions. Le temps CPU du thread fournit un second indicateur sans exclure les dépassements muraux du verdict. Les bancs ont été exécutés localement sous macOS, pas dans un callback Core Audio. Une partie des campagnes exploratoires a partagé la machine avec la compilation et les tests. Les campagnes finales de calcul ont été lancées séparément.

**Conversion isolée C04.** Les campagnes [initiale](c04-full.csv) puis [au premier plan](c04-foreground.csv) ont relevé au moins une échéance manquée dans respectivement 7 et 5 configurations. La [dernière campagne instrumentée](c04-final.csv) sur les trois Fuzz statiques mesure un p99 maximal de 16,58 % et un maximum CPU du thread de 65,28 %. Neuf blocs dépassent leur durée murale dans une seule configuration, ×2 à 192 kHz par blocs de 32, sans dépassement CPU du thread. La validation stricte de R9 reste ouverte.

**Moteur complet.** Trois Fuzz, Auto Gain en service, alternance toutes les 100 ms environ avec trois Distortion et une autre qualité, plus changements de coupures, gains et timbre. La colonne factor désigne la qualité de départ. Le facteur alternatif est ×8 pour ×2 et ×4, et ×4 pour ×8. Les 10 ms de chauffe et les 20 ms de fondu sont incluses. Le [premier essai](engine-full.csv) a relevé 668 dépassements muraux, dont 281 blocs avec temps CPU excédentaire. Les optimisations suivantes comprennent le calcul direct du genou à p=2, le court-circuit de la porte fermée et le partage des tangentes lors du mouvement des coupures. Les différences de charge entre campagnes empêchent d’attribuer toute la variation à ces changements.

Sur la [campagne finale](engine-final.csv), 36 p99 sur 36 respectent les objectifs. Le p99 maximal vaut 40,48 %. Au point 48 kHz, 128 trames, départ ×4, p99 de 10,28 % et maximum de 11,32 %. Sur 2 806 209 blocs, 112 dépassements muraux répartis sur sept configurations, dont 78 pendant les transitions. Deux blocs à 192 kHz et 512 trames ont aussi dépassé le budget CPU du thread, au maximum 110,34 %, lors de transitions ×4/×8. Les autres dépassements sont compatibles avec un retard de planification, sans preuve de sa cause.

**Temps réel et écoute.** Aucun appel aux opérateurs ordinaires C++ new/delete instrumentés sur le trajet statique ni pendant les 10 s de transitions dynamiques testées. Cette instrumentation ne couvre pas toutes les API d’allocation de la plateforme. Le critère de zéro dépassement reste insatisfait. Rejouer le même protocole sous planification audio dans l’hôte, notamment à 192 kHz, et mesurer la durée des deux chemins actifs avant tout changement de budget. L’éditeur, Intel et les autres OS restent à qualifier.

La page de familiarisation et de test aveugle a été parcourue avec Chromium en mode muet. Les 20 WAV distincts se chargent. Répondre systématiquement Saturation donne bien 5/20 et le redémarrage revient au premier essai. Ce contrôle ne constitue pas un résultat d’écoute humaine.

**Campagne C07.** [engine-c07.csv](engine-c07.csv) rejoue `engine-full` après les modifications d’intégration du moteur. 36 p99 sur 36 passent (maximum 40,18 %), mais 26 dépassements muraux et 5 dépassements CPU du thread subsistent, et `check_cpu.py` échoue sur deux configurations ×2 à 192 kHz. R9 reste ouverte. Comparaison dans [HANDOFF](../HANDOFF.md).

**Profil du moteur.** [profil-r9.md](profil-r9.md) détaille le coût par étage et l’effet de l’ordonnancement.
