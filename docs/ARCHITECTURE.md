# Architecture de Helix

Tout ce qui décide, calcule ou dessine est en C++ (`app/src/main/cpp`). Le Java
(`app/src/main/java`) se limite à ce qu'Android impose : les activités, les services, l'accès à la
galerie, et une vue vide que le C++ remplit.

## Modules

Un module ne dépend que de ceux qui sont au-dessus de lui dans ce tableau.

| Dossier | Rôle | Dépend de |
|---|---|---|
| `core/` | Données pures : durées, configuration, fichier de sauvegarde | rien |
| `i18n/` | Textes français et anglais, formats de nombres | `core` |
| `gfx/` | Dessin anticrénelé et texte | `core` |
| `engine/` | Quand et où cliquer : `Planner` décide, `ClickEngine` exécute, `ColorWatch` lit l'écran | `core` |
| `ui/` | Les vues : accueil, panneau, curseurs ; `ui/menu/` pour les pages de réglages | `core`, `i18n`, `gfx` |
| `app/` | `App` relie le tout ; `Platform` décrit ce qu'Android doit fournir | tous |
| `android/` | Pont JNI, sans aucune logique ; écriture des images et des vidéos avec le NDK | `app` |

## Règles

- **Les vues ne modifient rien.** Elles lisent `UiState` et demandent via `Actions`.
- **`Planner` ne connaît ni thread ni horloge** : le temps lui est passé en paramètre.
- **Un seul geste à la fois.** Android annule le geste en cours si on en envoie un autre : tous
  les curseurs partagent donc le même `Gesture`, jusqu'à 20 appuis.
- **Deux façons de cliquer.** Le doigt simulé passe par `Gesture` ; le clic direct (`DirectClick`)
  demande au bouton de s'activer, sans toucher l'écran, et part en parallèle. Le `Planner` décide
  des deux, et repasse au doigt quand l'appli n'expose aucun bouton.
- **Un nombre de clics avec une condition de couleur est une série** (`CursorPlan::inRounds()`). La
  suivante demande une image de l'écran d'après le dernier clic, et une série interrompue repart de
  zéro. Un tel curseur n'a donc jamais fini.
- **Une image prise juste après un clic ment** : l'appli n'a pas encore réagi. `Planner::screenAllows()`
  ne croit que celles demandées `ScreenCondition::settle` après la fin du clic. `TargetActivity`, dans les
  versions d'essai, mesure les clics en double sur un vrai téléphone.
- **On sait quand l'utilisateur pose un doigt, jamais quand il le lève** : Android ne le dit pas.
  La pause au toucher se termine donc par un délai.
- **Les positions sont des fractions de l'écran**, valables après rotation ou changement d'écran.
- **Le centre d'un curseur en marche est transparent** : c'est là que l'écran est lu. Une capture
  n'est crue que 600 ms après un changement de nos fenêtres (`App::updateHold()`).
- **Helix ne clique jamais sur lui-même** : `App::plan()` écarte les curseurs sous le panneau,
  `App::touch()` ignore nos clics sur l'écran principal, le menu suspend le moteur.
- **Threads** : tout est sur le thread principal, sauf ce qui est marqué « tout thread » dans
  `app/app.h`, le thread de `ClickEngine`, et le thread de capture.
- **Style visuel** : les couleurs et arrondis viennent de `ui/theme.h`, repris de helix.kim.

## Recettes

**Ajouter un réglage**

1. Un champ dans `core/config.h`.
2. Sa ligne dans `core/config_store.cpp` (`visitGlobals`, `visitTiming` ou `visitCursor`). Rien ne
   signale un oubli : le réglage serait perdu au redémarrage. L'ajouter à `richConfig()` dans
   `tests/test_core.cpp` fait échouer l'aller-retour dans ce cas.
3. Son texte dans `HELIX_TEXTS`, et sa ligne dans une page de `ui/menu/`.
4. S'il change les clics : `CursorPlan` (`engine/click_plan.h`), sa copie dans `click_plan.cpp`,
   puis `engine/planner.cpp`.

**Ajouter une condition de clic**, comme la condition de couleur : tout ce qui précède, et

- `Cursor::customised()`, pour que le curseur prenne le style personnalisé ;
- `Planner::mayClick()`, seul endroit où se décide si un curseur dû a le droit de cliquer. Il ne
  voit que le curseur lui-même : ce qui dépend d'un autre curseur se range dans `Progress`, depuis
  `wakeFollowers()` ;
- `Planner::finished()`, si la condition peut devenir fausse pour toujours ;
- si elle désigne un autre curseur : `Config::removeCursor()` et `repairLinks()`
  (`core/config_store.cpp`), pour ne pas garder un lien vers un curseur supprimé.

**Ajouter un choix à une énumération** de `core/config.h` : sa valeur, la constante `kLast…` juste
en dessous, et le numéro ne change plus jamais, il est écrit dans les fichiers des utilisateurs.

**Ajouter un texte.** Une ligne dans `HELIX_TEXTS`, dans `i18n/strings.h`.

**Ajouter une langue**

1. `Language` et `kLastLanguage` dans `core/config.h`.
2. Une colonne dans `HELIX_TEXTS`, puis `i18n/strings.cpp` : textes, séparateur décimal, débit.
3. Son nom dans `ui/menu/general_page.cpp`, et le sélecteur de `ui/home_view.cpp`, prévu pour deux.
4. Un dossier `res/values-xx` avec sa clé `language`, lue dans `init()` de `jni_bridge.cpp`.

**Ajouter un outil**

1. Son interrupteur dans `Tools` (`core/config.h`) et `config_store.cpp`.
2. Son bouton dans `PanelView::slots()`, `draw()` et `touch()`, et son action dans `Actions`.
3. Sa page dans `ui/menu/`, sa ligne dans `GeneralPage::addTools()`, et sa carte dans `ui/tool_grid`
   (`drawCard()`, `details()`), à la suite de `kTools`.
4. S'il reste actif après l'appui : `App` l'arrête quand le panneau est masqué, quand le service se
   coupe et quand son bouton est retiré. Rien ne tourne sans un bouton visible pour l'arrêter.

**Ajouter une fenêtre flottante.** Un `SurfaceId` dans `app/platform.h`, puis `App::windows()`,
`App::draw()`, `App::touch()` et `App::refresh()`. Rien à changer côté Java.

## Tests

`tests/` compile le même C++ sur PC, avec un faux Android :

- `test_core`, `test_engine`, `test_menu`, `test_views`, `test_app` : un exécutable par module ;
- `preview` : dessine les écrans dans des images, pour juger le rendu sans téléphone.

## Mise à jour depuis GitHub

- `core/update_flow` décide : version plus récente ou non, annonce, étapes. `core/version` compare.
- `App` cherche une version à l'ouverture de l'écran principal et en touchant le panneau, au plus toutes
  les dix minutes (une minute après un échec), et jamais si l'utilisateur l'a coupé.
- `App::searchUpdate()` cherche à la demande, sans ces limites. `Updater.check()` répond donc toujours :
  `releaseFound()` ou `updateSearchFailed()`. `UpdateFlow::search()` garde la réponse à afficher.
- `ui/update_dialog` montre l'annonce ; `PanelView` pose la pastille sur le logo ; la page générale
  du menu y mène.
- `GitHub.java` lit la dernière release et télécharge l'APK, seulement depuis les serveurs de GitHub.
  `Updater.java` vérifie taille, paquet, version et signature, puis confie l'APK à Android.
- Pour essayer sans rien publier, voir `Updater.useTestSource` : sans effet dans une version publiée.
- `scripts/publier.sh` compile et envoie l'APK signé sur la branche `publication` ; GitHub en fait une
  release (`.github/workflows/publier.yml`).

## Glissement

- Un curseur en `Motion::Swipe` a deux bouts : sa position et `Cursor::swipeTo()`. Chacun a sa
  fenêtre (`kFirstCursorSurface`, `kFirstSwipeSurface`) et se déplace sans l'autre.
- `ui/trajectory` dessine le chemin dans une seule fenêtre, `kPathSurface`, sur tout l'écran et
  toujours traversée par les doigts. Elle s'efface si elle passe là où un curseur lit une couleur.
- `engine/swipe_path` donne le tracé à Android, qui ne sait le parcourir qu'à vitesse constante :
  les attentes au départ et à l'arrivée sont donc des allers-retours de quelques pixels.

## Journal des modifications

`CHANGELOG.md` est compilé avec l'appli (`core/changelog`) : le menu y lit les nouveautés de la
version installée. La même section devient le texte de la release.

## Configs

- `Setup` contient ce qui change d'une config à l'autre : curseurs, temps, pause. `Config` en hérite :
  ses membres sont la config active, et tout le code la lit sans savoir qu'il y en a d'autres.
- `Config::profiles` garde les autres, générales ou propres à une appli. `Config::activate()` est le
  seul endroit qui échange les contenus. Un nouveau réglage va dans `Setup` s'il dépend de l'appli,
  dans `Config` sinon.
- `App::followApp()` charge la bonne config et arrête les clics quand elle change. `AppWatcher.java`
  dit quelle appli est affichée ; Android ne le prévient que si une config en dépend.

## Capture d'écran

- Android ne laisse aucune appli lire l'affichage directement, même en C++ : la mémoire de l'écran et
  SurfaceFlinger sont réservés au système. `AccessibilityService.takeScreenshot` est la seule porte qui
  ne demande pas d'accord à chaque image. `ScreenCapture.java` s'arrête là : il reçoit la mémoire
  graphique et la passe au C++.
- `android/image_file` lit les pixels sur place et écrit l'image, en PNG à `kLossless`, en JPEG en dessous. Si le téléphone réserve cette mémoire à
  la puce graphique, Java en fait d'abord une copie, et le C++ écrit celle-ci.
- `App::takeScreenshot()` efface les fenêtres de Helix, et suspend les clics, jusqu'à
  `screenshotTaken()` ; `screenshotDone()` vient après, une fois le fichier écrit.
- Les fenêtres protégées (`FLAG_SECURE`) restent noires. C'est voulu.

## Vidéo de l'écran

- `RecordActivity` obtient l'accord de l'utilisateur, exigé par Android pour chaque vidéo. Pendant la
  demande, `App::helixInTheWay()` suspend les clics : Helix ne doit jamais accepter à sa place.
- `RecordService` ouvre l'écran et le son, puis tout passe au C++ : `android/screen_recorder` encode,
  `android/mp4_file` écrit, `android/sound_source` lit le son. Un thread par encodeur.
- Chaque seconde, `RecordService` demande si la vidéo avance encore et s'il reste de la place : sinon il
  la termine, car un MP4 interrompu est illisible. Pour la même raison, une mise à jour attend la fin
  de la vidéo (`App::installUpdate()`).
- `core/pauses` dit où ranger chaque image quand la vidéo a été mise en pause. `App` s'en sert pour le
  chronomètre, `ScreenRecorder::place()` pour le fichier. Les images que l'encodeur finissait au moment
  de la pause sont gardées, serrées : la suite en dépend, et resterait sinon figée à la reprise.
- L'heure d'un son vient d'`AudioRecord.getTimestamp` (`SoundSource::heardAt()`), pas de l'instant où il
  est lu : il attend un moment dans les tampons.
- Pour vérifier une vidéo sur un téléphone : le métronome de `TargetActivity`, puis
  `VideoCheckActivity`, tous deux dans les versions d'essai seulement.
- `core/video_plan` donne les formats à essayer, du meilleur au plus modeste.
- L'écran n'envoie d'image que s'il change : le chronomètre du panneau, redessiné chaque seconde, évite
  qu'une vidéo d'un écran immobile soit plus courte que prévu.
- Les fonctions du NDK plus récentes que `minSdk` sont liées faiblement (`ANDROID_WEAK_API_DEFS`) et
  appelées derrière `__builtin_available` : la bibliothèque se charge encore sous Android 7.

## Notif en haut de l'écran

`App::announce()` montre un message dans `BannerView`, sa propre fenêtre (`kBannerSurface`), jamais
touchable. Elle s'efface pendant une capture, et tant qu'un curseur en marche lit une couleur dessous.

## Recherche d'image

- `ScreenCondition` dit ce qu'un curseur attend à l'écran : une couleur (`ColorWatch`), une image
  (`ImageWatch`) ou un texte (`TextWatch`). Tous rendent un `ScreenSample` ; `Planner::screenAllows()` en décide, et
  `Planner::spotOf()` dit où cliquer.
- `engine/image_search` compare d'abord l'écran et l'image réduits, à la clarté seule et partout, puis
  examine les meilleurs endroits en couleur, de plus en plus près. Même taille seulement. `tests/test_image`
  mesure la vitesse et les images manquées : à relire avant de toucher aux constantes du début du fichier.
- Un cadre dépasse presque toujours du bouton : `Pattern` compare l'image entière, et aussi son cœur sans
  le bord, sauf si ce cœur est uni.
- Un nouveau curseur n'est créé qu'une fois l'image validée : ajouter une fenêtre juste avant une capture
  ferait reposer le menu, et l'ancien se verrait dessus (voir aussi `OverlayWindows.hideReplaced`).
- `ui/crop_view` fait entourer l'image sur l'écran figé. `app/picture_store` la range dans un fichier à côté
  des réglages, sous un numéro qui ne resservira pas, et supprime celles dont plus rien ne se sert.
- Pendant la recherche, les curseurs s'effacent : ils couvriraient ce qu'on cherche. Un endroit sous le
  panneau n'est jamais cliqué.

## Lecture de texte

- La lecture elle-même vient de ML Kit, modèle compris dans l'APK. Il ne s'appelle qu'en Java :
  `TextReader` rend des mots et leurs places, et rien d'autre. Tout le reste est en C++ : `core/screen_text`
  retrouve un texte et comprend un nombre, `engine/text_watch` dit quoi lire et rend un `ScreenSample`.
- `essence()` retire d'un texte ce qu'une lecture confond d'une fois sur l'autre. Pas de ressemblance
  réglable : « Vendre » ne doit jamais passer pour « Rendre », ni « Niveau 2 » pour « Niveau 3 ».
- Un nombre est lu toujours au même endroit, et seule cette partie de l'écran est lue : bien plus rapide.
  Illisible, il ne déclenche jamais de clic, ni dans un sens ni dans l'autre.
- `ui/text_pick_view` montre l'écran figé dès la capture ; les textes arrivent ensuite, par
  `App::pickRead()`.
- ML Kit envoie à Google des statistiques d'utilisation. Il ne se met donc en route qu'à la première
  lecture : son démarrage automatique est retiré du manifeste. Tout changement ici doit rester vrai dans
  `service_description`, le README et `Text::ReaderNote`.
- Une seule architecture est livrée, et les bibliothèques sont compressées : l'APK reste léger. R8 retire
  le code inutile de ML Kit ; `proguard-rules.pro` garde les classes que le C++ appelle par leur nom.

## Avant et après un autre curseur

- Un curseur lié (`Cursor::linked()`) n'a pas d'échéance à lui. « Après » : `Planner::wake()` lui en donne une
  quand l'autre a cliqué. « Avant » : `Planner::turnOf()` le fait passer devant quand l'autre est dû, et
  `hold()` retient celui-ci le temps du délai. Le rythme de l'autre ne change pas.
- Un curseur « avant » que sa propre condition arrête ne retient pas l'autre.

## Scénarios

- `Scenario` : des conditions (`ScreenCondition`, les mêmes que pour un curseur), des actions (`Step`), et ce
  qui se passe ensuite. Les curseurs servent de briques : un clic avec tous ses réglages.
- `makeScenarios()` prépare tout en pixels. Chaque condition y regarde l'écran comme un curseur, sous un
  numéro négatif (`conditionId()`) : `ColorWatch`, `ImageWatch` et `TextWatch` n'ont rien à savoir des
  scénarios.
- `ScenarioRunner` choisit et joue, sans thread ni horloge, comme le `Planner`. Un seul scénario à la fois, le
  premier rempli dans l'ordre ; tant qu'une condition plus prioritaire n'est pas encore lue, il attend.
- `ClickEngine` donne la main au `ScenarioRunner` d'abord, puis au `Planner` : un seul geste à la fois.
- Ce qui n'est pas un clic (capture, notif) part du thread du moteur, passe par `Platform::callBack()`, et se
  fait dans `App::called()`, sur le thread principal.
- `ConditionRef` désigne une condition où qu'elle soit, ou une à créer : la pipette, le cadre et la lecture de
  texte servent ainsi aux curseurs comme aux scénarios. `ui/menu/condition_rows` en donne les lignes.

Pour ajouter une action : une valeur à la fin de `StepKind` (et `kLastStepKind`), son cas dans
`ScenarioRunner::play()`, son nom et sa note dans `ui/menu/scenario_page.cpp`, ses textes. Le compilateur
signale les `switch` incomplets.

## Chercher une erreur de mémoire

Visual Studio compile aussi les tests, avec AddressSanitizer :

```
cmake -S tests -B build/asan -G "Visual Studio 18 2026" -A x64 "-DCMAKE_CXX_FLAGS=-fsanitize=address -Zi -EHsc -utf-8 -DNOMINMAX -w"
cmake --build build/asan --config RelWithDebInfo --target test_menu test_app
```
