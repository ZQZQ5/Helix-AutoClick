# Journal des modifications

## 0.0.6 — 24 décembre 2026

### Nouveau
- **Config par appli** : une appli peut avoir ses curseurs, leurs positions et leurs temps. Ils se
  chargent dès qu'elle s'ouvre. À activer dans les réglages, ligne « Configuration », depuis l'appli.
- **Plusieurs configs générales**, pour toutes les autres applis : de 1 à 9, à changer en un appui.
- **Garder l'écran allumé** : pas de veille tant que le panneau est affiché.

### Changé
- Pour les configs par appli, Helix lit le nom de l'appli ouverte. Il ne le suit que si au moins une
  appli a sa config, et n'envoie rien.

## 0.0.5 — 24 décembre 2026

### Changé
- L'intervalle est toujours visible dans les réglages d'un curseur, avec tout son rythme. Il suffit
  de le changer pour qu'il ne vaille que pour ce curseur.
- « Suivre le rythme commun » remplace « Rythme à part », et permet d'y revenir.

## 0.0.4 — 24 décembre 2026

### Nouveau
- **Glissement à deux bouts** : le départ et l'arrivée se déplacent chacun de leur côté, et des
  points montrent la trajectoire entre les deux.
- Tous les temps du glissement se règlent : appui avant de glisser, durée, appui à l'arrivée.
- Tout en haut des réglages, la version installée et ses nouveautés. Quand une mise à jour existe,
  elle prend cette place.

## 0.0.3 — 24 décembre 2026

### Corrigé
- « Prendre la couleur sous le curseur » est de retour dans la condition de couleur, en plus de la
  pipette. La couleur n'était plus prise que la première fois.

## 0.0.2 — 24 décembre 2026

### Nouveau
- **Glissement** : un curseur peut glisser au lieu de toucher. Une flèche à l'écran montre où il
  finit, il suffit de la déplacer. La durée se règle, de 20 ms à une minute.
- Plusieurs curseurs peuvent glisser en même temps.
- **« Accès refusé ? »** : si Android bloque l'accessibilité, Helix explique comment la débloquer et
  ouvre la bonne page.

## 0.0.1 — 24 décembre 2026

Première version.

### Cliquer
- Plusieurs curseurs à la fois, y compris dans deux applis en écran scindé.
- Intervalle libre, de 0 ms à plusieurs heures, fixe ou au hasard entre deux valeurs.
- Réglages propres à chaque curseur : maintenez-le pour les ouvrir.
- Cliquer seulement après un autre curseur, ou seulement si une couleur est présente ou absente.
- Pipette avec loupe ; la couleur sous le curseur est prise d'office.
- Clic direct, au choix pour chaque curseur : Helix active le bouton de l'appli sans toucher
  l'écran. Là où il n'y a pas de bouton à activer, comme dans la plupart des jeux, il simule un
  doigt.
- Pause au toucher : les clics s'arrêtent quand vous touchez l'écran, puis reprennent après le
  délai de votre choix.

### Interface
- Panneau flottant par-dessus les autres applis, repliable en une petite pastille.
- Couleur au choix pour chaque curseur, et style différent pour ceux qui sont personnalisés.
- Français et anglais.

### Mises à jour
- Helix annonce les nouvelles versions à l'ouverture, avec leurs nouveautés, et les installe.
- Pendant l'utilisation, une pastille sur le logo du panneau signale une nouvelle version.
- Internet ne sert qu'à cela. Aucune image, aucun texte lu ni aucun réglage n'est envoyé.
