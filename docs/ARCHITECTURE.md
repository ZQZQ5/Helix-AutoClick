# Architecture de Helix AutoClick

Tout ce qui décide, calcule ou dessine est en C++ (`app/src/main/cpp`). Le Java
(`app/src/main/java`) se limite à ce qu'Android impose : l'activité, le service d'accessibilité
et une vue vide que le C++ remplit.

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
| `android/` | Pont JNI, sans aucune logique | `app` |

## Règles

- **Les vues ne modifient rien.** Elles lisent `UiState` et demandent via `Actions`.
- **`Planner` ne connaît ni thread ni horloge** : le temps lui est passé en paramètre.
- **Un seul geste à la fois.** Android annule le geste en cours si on en envoie un autre : tous
  les curseurs partagent donc le même `Gesture`, jusqu'à 20 appuis.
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

**Ajouter une fenêtre flottante.** Un `SurfaceId` dans `app/platform.h`, puis `App::windows()`,
`App::draw()`, `App::touch()` et `App::refresh()`. Rien à changer côté Java.

## Tests

`tests/` compile le même C++ sur PC, avec un faux Android :

- `test_core`, `test_engine`, `test_menu`, `test_views`, `test_app` : un exécutable par module ;
- `preview` : dessine les écrans dans des images, pour juger le rendu sans téléphone.
