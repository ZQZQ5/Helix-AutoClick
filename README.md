# Helix

Des outils pour Android dans un panneau flottant, dans le style de [helix.kim](https://helix.kim) :
autoclick, capture et vidéo de l'écran. Le moteur, l'interface, les images et les vidéos sont traités en
C++ ; le Java se limite à ce qu'Android impose.

## Les outils

Allumez ceux que vous voulez sur l'écran principal : tous, ou un seul. Le panneau ne montre qu'eux.

### Autoclick

- **Plusieurs curseurs** en même temps, y compris dans deux applis en écran scindé.
- **Chaque curseur se règle à part** : maintenez-le pour ouvrir ses réglages.
  - Intervalle libre, de 0 ms à plusieurs heures, fixe ou au hasard entre deux valeurs.
  - Cliquer seulement avant ou après un autre curseur, avec un délai fixe ou au hasard.
  - Cliquer seulement si une couleur est présente, ou absente, avec une pipette à loupe.
  - **Cliquer sur une image** : entourez un bouton, Helix le retrouve n'importe où à l'écran.
  - **Cliquer sur un texte** : touchez-le une fois, Helix le retrouve de même. Ou attendre qu'un nombre
    atteigne une valeur : « à partir de 1 000 ».
  - Durée d'appui et nombre de clics, qui recommence tant que la couleur surveillée est là.
  - Couleur du curseur.
- **Des scénarios** : si ce texte, cette image, cette couleur ou ce nombre est là, jouer ces actions, dans
  l'ordre ; sinon, essayer le scénario suivant.
- **Toucher ou glisser**, au choix pour chaque curseur, avec une arrivée à déplacer sur l'écran.
- **Une config par appli**, chargée dès qu'elle s'ouvre, et jusqu'à neuf configs générales.
- **Clic direct**, au choix : active le bouton de l'appli sans toucher l'écran, quand elle le permet.
- **Pause au toucher** : les clics s'arrêtent quand vous touchez l'écran, puis reprennent.

### Capture d'écran

- **Chaque pixel de l'écran**, sans perte, en PNG, sans le panneau ni les curseurs. Ou plus léger, en
  JPEG, à la qualité de votre choix.
- L'image va dans l'album Helix de la galerie, et une notif le confirme en haut de l'écran.

### Vidéo de l'écran

- **MP4**, en trois qualités, à 30 ou 60 images par seconde.
- Sans son, avec celui des applis, ou avec le micro.
- **Pause et reprise** ; le logo du panneau est rouge quand Helix filme, orange en pause.
- Android demande votre accord avant chaque vidéo.

### Partout

- **Mises à jour depuis l'appli**, avec les nouveautés de chaque version.
- **Panneau flottant** par-dessus les autres applis, repliable en une petite pastille.
- **Français et anglais.** Tous les réglages sont conservés après un redémarrage.

## Installer

Android 7 ou plus récent, sur un téléphone 64 bits ; Android 10 pour la vidéo, Android 11 pour la capture
et pour les curseurs qui attendent une couleur, une image ou un texte.

1. Installez l'APK de la [dernière version](https://github.com/ZQZQ5/Helix-AutoClick/releases/latest),
   ouvrez Helix, puis touchez « Ouvrir les réglages ».
2. Activez **Helix** dans l'accessibilité : Android l'exige pour lire et toucher l'écran à
   votre place. Si Android répond que l'accès est refusé, touchez « Accès refusé ? » dans Helix : c'est
   courant sous Android 13 et plus pour une appli installée hors du Play Store.
3. Activez « Afficher le panneau », placez les curseurs, et démarrez.

Helix ne lit l'écran que pour vos captures, vos vidéos et les curseurs réglés sur une couleur, une image
ou un texte, et les boutons des autres applis que pour les curseurs en clic direct. Il ne suit le nom de
l'appli ouverte que si au moins une appli a sa config. Ce qu'une appli protège, comme celle d'une banque,
reste noir : Helix ne contourne pas cette protection.

Images, vidéos et textes lus restent sur votre téléphone. Internet sert à consulter les versions publiées
ici. Si vous réglez un curseur sur un texte, il est lu sur le téléphone par un outil de Google,
[ML Kit](https://developers.google.com/ml-kit/terms), qui envoie à Google des
[statistiques d'utilisation](https://developers.google.com/ml-kit/android-data-disclosure), jamais l'écran
ni le texte. Sans un tel curseur, il n'est pas mis en route.

## Compiler

Il faut le SDK Android 36, CMake 3.22.1, le NDK 26.3 et un JDK 17 ou plus récent.

```
./gradlew assembleDebug
```

Le C++ se teste aussi sur PC, sans téléphone :

```
cmake -S tests -B build/tests && cmake --build build/tests
ctest --test-dir build/tests -j 6
```

L'organisation du code et la façon d'ajouter un réglage sont décrites dans
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). Les nouveautés de chaque version sont dans le
[journal des modifications](CHANGELOG.md).

## Publier une version

1. Augmenter `versionCode` et `versionName` dans `app/build.gradle.kts`, et compléter
   `CHANGELOG.md`.
2. `scripts/publier.sh --essai` vérifie tout sans rien envoyer, puis `scripts/publier.sh` publie.

La clé de signature est décrite par `keystore.properties` (`storeFile`, `storePassword`, `keyAlias`,
`keyPassword`), qui reste sur la machine qui publie. Sans elle, aucune version installée ne peut plus
être mise à jour : gardez-en une copie.

## Licences

Les polices Inter et JetBrains Mono sont incluses sous la SIL Open Font License 1.1.
