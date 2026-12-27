# Deux lectures du même son

Ouvrir [Studio](studio.html) ou [Matrix](matrix.html) hors ligne. Les deux démarrent sur **Under the Kick**. Init restitue les valeurs de [SPEC](../SPEC.md). Chaque fichier embarque sa police et sa notice. Fenêtre de 1000 px de large comme Confine, barre de 48 px, IBM Plex Sans, fond graphite, courbe bleue et accent orange pour la réduction. Le pied de fenêtre rappelle que les données sont simulées.

| Geste | Studio | Matrix |
|---|---|---|
| Relier spectre et réglages | Trois panneaux de gauche à droite dans le même ordre que les zones. Les largeurs restent fixes. | Spectre pleine largeur, poignées plus faciles à distinguer. Les bandes se lisent de haut en bas. |
| Régler la texture | Courbe à côté du spectre, toute la rangée de commandes reste proche du graphe. | Courbe plus haute à droite. Les trois Drive sont alignés verticalement, pratique pour vérifier Link. |
| Surveiller le kick | Cible sous les courbes et réduction chiffrée dans le pied. | Même lecture sur un axe plus long, fenêtre plus haute. |

**Studio est retenue pour la V1.** Le geste central consiste à trouver le grave, à régler sa texture puis à élargir le ducking en un clic. La correspondance gauche–droite évite de changer de repère. Matrix reste disponible pour comparer les valeurs par colonne lors des essais. Faire réaliser les deux tâches dans un ordre alterné et relever durée et erreurs de bande.

## Essai reproductible

1. Observer la barre orange sous Low. Cliquer Full, puis Kick routed. Le signal de commande disparaît et la réduction revient à zéro. Réactiver le kick.
2. Cliquer la zone High, changer Type et déplacer Character horizontalement. La diagonale reste fixe. Global Drive déforme la courbe sans déplacer Drive.
3. Depuis le preset initial, lier Low et Mid. Sur Drive de Low, appuyer sur Fin. Les valeurs s’arrêtent à 26 et 36 dB. Activer deux Solo et un Bypass.
4. Passer en B, changer la cible, revenir en A. Mettre Global Mix à zéro, cliquer son nom puis charger Init. Le Mix reste nul. Save crée une entrée User en mémoire.
5. Saisir 1800 puis 500 Hz. La seconde coupure reste à 3600 Hz. Ramener la première poignée à 200 Hz, masquer In / Out et essayer Undo après un changement de moteur.

## Portée de la vérification

Chromium sans fenêtre, Playwright, fenêtre navigateur 1280 × 720. Les deux fichiers passent les assertions sur cible, retour au repos, Link en butée, Solo multiple, Bypass, A/B, verrou, rappel, création utilisateur, saisie et glissement, sélection, spectres, moteur et Undo. L’essai a révélé un déplacement du bouton Link à la sélection dans Matrix et un débordement des panneaux dans Studio, corrigés par une grille stable.

Les spectres et le point animé sont illustratifs. Le tracé emploie les lois statiques de SPEC, porte ouverte et contribution du passe-bande nulle. L’enveloppe est approximée au rythme de l’écran. Auto Gain, qualité, Solo et bypass de bande simulent leurs états, sans rendu sonore. Pas de persistance après rechargement, de zoom natif, d’automation hôte ou de validation acoustique. Les mesures R1–R12 restent à réaliser sur le produit.
