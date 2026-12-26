# Journal des modifications

## 0.0.15 — 27 décembre 2026

### Nouveau
- **Scénarios** : si l'écran montre ceci, faire cela. Dans la page Autoclick, « Ajouter un scénario ».
  - **Si** : un texte, une image, une couleur ou un nombre, présent ou absent. Plusieurs conditions
    possibles : toutes, ou une seule.
  - **Alors** : autant d'actions que voulu, dans l'ordre. Cliquer dessus, à un endroit, sur un autre texte ou
    une autre image, jouer un curseur, attendre, prendre une capture, prévenir, tout arrêter.
  - Avec plusieurs scénarios, le premier qui convient joue. Sans condition, un scénario sert de « sinon ».
  - « Tester maintenant » dit s'il se jouerait.
- **Avant un autre** : un curseur peut cliquer juste avant un autre, et plus seulement après.

## 0.0.14 — 26 décembre 2026

### Nouveau
- **Cliquer sur un texte** : dans la page Autoclick, touchez ce bouton. L'écran se fige, touchez le texte
  voulu, validez. Helix le cherche ensuite sur tout l'écran et clique dessus, même s'il s'est déplacé.
- **Attendre un nombre** : si vous choisissez un nombre, Helix clique « à partir de » la valeur voulue, ou
  « jusqu'à » elle. Il comprend « 1 250 », « 1.2K » ou « 3,5M ».
- **Tester maintenant** dit si le texte est là, ou quel nombre est lu.
- En entourant une image ou en choisissant un texte, une flèche déplace la barre qui cache le bas de
  l'écran.

### Changé
- Helix demande maintenant un téléphone 64 bits.
- Le texte est lu sur votre téléphone par un outil de Google. Il envoie à Google des statistiques
  d'utilisation, jamais votre écran ni le texte. Sans curseur réglé sur un texte, il ne démarre pas.

## 0.0.13 — 26 décembre 2026

### Nouveau
- **Cliquer sur une image** : dans la page Autoclick, touchez ce bouton, entourez le bouton du jeu avec le
  doigt, validez. Helix le cherche ensuite sur tout l'écran et clique dessus, même s'il s'est déplacé.
- Pas besoin d'être précis : un cadre un peu large convient, même si le décor autour change.
- Le rond dans le cadre montre où Helix cliquera : déplacez-le où vous voulez sur l'image.
- **Tester maintenant** cherche l'image tout de suite, et dit à quel point elle ressemble. La ressemblance
  demandée se règle.
- Un curseur peut aussi attendre que l'image disparaisse.

### Changé
- Dans les réglages d'un curseur, « Attendre à l'écran » remplace « Condition de couleur » : une couleur,
  comme avant, ou une image.

## 0.0.12 — 26 décembre 2026

Capture, vidéo, pause et son ont été essayés sur un vrai téléphone.

### Corrigé
- Quand Android demande s'il peut filmer l'écran, Helix s'efface : le panneau cachait le bouton pour
  accepter.
- Après une pause, la vidéo reprend tout de suite. L'image restait figée une seconde.
- Le son est calé sur l'image. Il avait un dixième de seconde de retard.

## 0.0.11 — 26 décembre 2026

### Corrigé
- **Clics en double sur une couleur** : quand un bouton mettait plus de 300 ms à disparaître après un clic,
  Helix le voyait encore et cliquait une seconde fois. Il laisse maintenant à l'appli le temps de réagir
  avant de revérifier la couleur.

### Nouveau
- **« Attendre après un clic »**, dans la condition de couleur d'un curseur : 500 ms d'office. À augmenter
  si un jeu est plus lent, à baisser pour cliquer plus vite.

## 0.0.10 — 26 décembre 2026

### Nouveau
- **Qualité des captures** au choix, de 10 à 100 %. À 100 %, d'office, chaque pixel est gardé tel quel, en
  PNG ; en dessous, l'image est plus légère, en JPEG.
- **Une notif en haut de l'écran** après chaque capture et chaque vidéo : réussie ou ratée, et où la
  retrouver.
- **Pause** : pendant une vidéo, un bouton de plus la met en pause, puis la reprend. La pause ne se voit
  pas dans la vidéo.
- **Le logo passe au rouge** quand Helix filme, et à l'orange en pause, même panneau replié.

### Changé
- Les vidéos sont maintenant au mieux d'office. Elles pèsent plus lourd : « Normale » et « Légère »
  restent dans les réglages.

## 0.0.9 — 26 décembre 2026

### Nouveau
- **Rechercher une mise à jour** soi-même, en haut des réglages. Helix répond « À jour », propose la
  nouvelle version, ou dit que GitHub ne répond pas.

### Changé
- La recherche automatique a lieu toutes les 10 minutes d'utilisation au plus, au lieu de 30. Après un
  échec, faute de réseau par exemple, elle recommence au bout d'une minute.

## 0.0.8 — 26 décembre 2026

### Changé
- **Écran principal plus sobre** : tout en noir et blanc, une grande icône par outil, son nom et son
  état. Un appui sur une carte l'allume ou l'éteint, un appui long ouvre ses réglages.

## 0.0.7 — 26 décembre 2026

### Nouveau
- L'appli s'appelle maintenant **Helix**. Vos réglages sont conservés.
- **Capture d'écran** : un bouton dans le panneau. Chaque pixel est enregistré sans perte, en PNG,
  dans l'album Helix de la galerie. Helix n'apparaît pas sur l'image.
- **Vidéo de l'écran** : trois qualités, 30 ou 60 images par seconde, sans son, avec celui des applis
  ou avec le micro. Android demande votre accord avant chaque vidéo.
- **Écran principal en cartes** : une par outil, à allumer ou éteindre, avec ses réglages. Tous
  ensemble, ou un seul : le panneau ne montre que ceux qui sont allumés. Il y a de la place pour les
  prochains.
- **Nombre de clics et couleur** : une fois le nombre atteint, Helix regarde l'écran et recommence tant
  que la couleur est là. Réglé sur 1, il clique une fois, vérifie, reclique. Pour qu'il s'arrête pour
  de bon comme avant, désactivez « Recommencer » dans la condition de couleur.

### Changé
- Les réglages de l'autoclick, configs comprises, sont dans la page « Autoclick ».
- Masquer le panneau arrête aussi la vidéo en cours, et l'enregistre.
- Helix demande l'accès au micro seulement si vous choisissez une vidéo avec du son.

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
