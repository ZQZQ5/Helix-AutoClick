#!/usr/bin/env bash
# Publie la version écrite dans app/build.gradle.kts, avec ses nouveautés prises dans CHANGELOG.md.
#
#   scripts/publier.sh --essai   vérifie, compile et montre ce qui serait publié, sans rien envoyer
#   scripts/publier.sh           envoie ; GitHub crée la release, et l'appli la propose
#
# Il faut keystore.properties (la clé de signature, jamais publiée) et un JDK 17 ou plus récent.
set -euo pipefail
cd "$(dirname "$0")/.."

fail() { echo "Arrêt : $*" >&2; exit 1; }
dry=no; [ "${1:-}" = "--essai" ] && dry=yes

version=$(sed -n 's/.*versionName = "\(.*\)".*/\1/p' app/build.gradle.kts)
code=$(sed -n 's/.*versionCode = \([0-9]*\).*/\1/p' app/build.gradle.kts)
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || fail "versionName « $version » n'est pas de la forme 1.2.3"

# Le journal de cette version, sans son titre ni les lignes vides du début.
notes=$(awk -v v="$version" '
    /^## / { inside = ($2 == v); next }
    inside && (NF || started) { started = 1; print }' CHANGELOG.md)
[ -n "$notes" ] || fail "CHANGELOG.md n'a pas de section « ## $version »"

git fetch -q origin main
[ -z "$(git ls-remote --tags origin "v$version")" ] || fail "la version $version est déjà publiée"
# Android refuse une mise à jour dont le numéro interne n'augmente pas.
last=$(git ls-remote --tags --refs origin 'v*' | sed 's|.*refs/tags/||' | sort -V | tail -1)
if [ -n "$last" ]; then
    git fetch -q origin "refs/tags/$last"
    previous=$(git show FETCH_HEAD:app/build.gradle.kts | sed -n 's/.*versionCode = \([0-9]*\).*/\1/p')
    [ "$code" -gt "$previous" ] || fail "versionCode ($code) doit dépasser celui de $last ($previous)"
fi
[ -f keystore.properties ] || fail "keystore.properties manque : l'APK ne serait pas signé"
if [ $dry = no ]; then
    [ -z "$(git status --porcelain)" ] || fail "des changements ne sont pas enregistrés dans git"
    [ "$(git branch --show-current)" = main ] || fail "il faut être sur la branche main"
fi

"${GRADLE:-./gradlew}" --quiet assembleRelease  # GRADLE : un Gradle déjà installé
apk=app/build/outputs/apk/release/app-release.apk
[ -f "$apk" ] || fail "l'APK signé n'a pas été produit"

echo "Version $version (numéro interne $code), $(du -h "$apk" | cut -f1)"
echo "$notes"
if [ $dry = yes ]; then echo "Essai terminé, rien n'a été envoyé."; exit 0; fi

git push -q origin main

# Un seul commit sans historique, remplacé à chaque version : le dépôt ne grossit pas.
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
stage=$work/fichiers
mkdir -p "$stage/.github/workflows"
cp .github/workflows/publier.yml "$stage/.github/workflows/"
cp "$apk" "$stage/Helix-AutoClick-$version.apk"
echo "$version" > "$stage/version"; git rev-parse HEAD > "$stage/commit"; echo "$notes" > "$stage/notes.md"
export GIT_INDEX_FILE="$work/index"
git --work-tree="$stage" add -f -A
commit=$(git commit-tree "$(git write-tree)" -m "Publication de la version $version")
unset GIT_INDEX_FILE
git push -q --force origin "$commit:refs/heads/publication"
echo "Envoyé. La release apparaît en une minute environ dans l'onglet Releases du dépôt."
