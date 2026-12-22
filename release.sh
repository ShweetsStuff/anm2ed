#!/usr/bin/env bash
# Builds, tests and packages a release for Linux (AppImage) and Windows (zip).
# Then it publishes it to GitHub, Gitea and the Steam Workshop (the Windows build, in workshop/resources).
# usage: ./release.sh <MAJOR.MINOR.PATCH> [--dry-run]
# A dry run stops after packaging into release/<version>, with nothing committed, tagged or uploaded.
# Publishing needs `gh auth login`, a Gitea access token in GITEA_TOKEN, and a Steam account name in STEAM_USER.
# That account must have logged in to steamcmd once by hand, so its login is saved.
set -euo pipefail
cd "$(dirname "$0")"

die()
{
    echo "release: $*" >&2
    exit 1
}

VERSION=${1:-}
OUTPUT=release/$VERSION
isDryRun=false
[[ ${2:-} == --dry-run ]] && isDryRun=true

[[ $VERSION =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || die "usage: ./release.sh <MAJOR.MINOR.PATCH> [--dry-run]"
git rev-parse -q --verify "refs/tags/$VERSION" >/dev/null && die "tag $VERSION already exists"
command -v appimagetool >/dev/null || die "appimagetool is missing"

notes=$(awk '/^## Unreleased/ { isIn = 1; next } /^## / { isIn = 0 } isIn' CHANGELOG.md | sed '/./,$!d')
if ! $isDryRun
then
    [[ -z $(git status --porcelain) ]] || die "commit or stash your changes first"
    [[ -n $notes ]] || die "CHANGELOG.md has nothing under \"## Unreleased\""
    gh auth status >/dev/null 2>&1 || die "log in to GitHub first: gh auth login"
    [[ -n ${GITEA_TOKEN:-} ]] || die "set GITEA_TOKEN to a Gitea access token"
    [[ -n ${STEAM_USER:-} ]] || die "set STEAM_USER to the Steam account that owns the Workshop item"
    command -v steamcmd >/dev/null || die "steamcmd is missing"
fi

# Builds a platform from scratch into release/build-<platform>, then runs its tests (Windows' through Wine).
build()
{
    local directory=release/build-$1
    shift
    cmake --fresh -B "$directory" -G Ninja -DCMAKE_BUILD_TYPE=Release -DANM2ED_VERSION="$VERSION" "$@"
    cmake --build "$directory"
    WINEDEBUG=-all ctest --test-dir "$directory" --output-on-failure
}
build linux
build windows -DCMAKE_TOOLCHAIN_FILE=mingw.cmake

rm -rf "$OUTPUT"
mkdir -p "$OUTPUT"
7z a -tzip -bso0 "$OUTPUT/anm2ed-$VERSION-windows.zip" ./release/build-windows/bin/anm2ed.exe ./LICENSE

appDir=release/build-linux/AppDir
rm -rf "$appDir"
mkdir -p "$appDir/usr/bin"
cp release/build-linux/bin/anm2ed "$appDir/usr/bin/"
ln -s usr/bin/anm2ed "$appDir/AppRun"
magick Icon.ico "$appDir/anm2ed.png"
cat >"$appDir/anm2ed.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Anm2Ed
Exec=anm2ed
Icon=anm2ed
Categories=Graphics;
EOF
ARCH=x86_64 appimagetool --no-appstream "$appDir" "$OUTPUT/anm2ed-$VERSION-linux-x86_64.AppImage"

printf '\n%s\n\n' "${notes:-(no notes)}"
ls -lh "$OUTPUT"
$isDryRun && exit 0
read -rp "Publish $VERSION to GitHub, Gitea and the Steam Workshop? [y/N] " answer
[[ $answer == y ]] || exit 0

sed -i "s/^## Unreleased$/## Unreleased\n\n## $VERSION ($(date +%F))/" CHANGELOG.md
sed -i "s|<version>.*</version>|<version>$VERSION</version>|" workshop/metadata.xml
git commit -qm "Release $VERSION" CHANGELOG.md workshop/metadata.xml
git tag -a "$VERSION" -m "$VERSION"
for remote in origin gitea
do
    git push "$remote" HEAD "$VERSION"
done

gh release create "$VERSION" "$OUTPUT"/* --title "$VERSION" --notes "$notes"

# Gitea's API: create the release, then attach each file to it. The token goes in a header file, never the command line.
giteaUrl=$(git remote get-url gitea)
giteaUrl=${giteaUrl%.git}
giteaHost=${giteaUrl%/*/*}
giteaApi=$giteaHost/api/v1/repos/${giteaUrl#"$giteaHost"/}/releases
gitea()
{
    curl -fsS -H @<(echo "Authorization: token $GITEA_TOKEN") "$@"
}
releaseId=$(jq -n --arg tag "$VERSION" --arg body "$notes" '{tag_name: $tag, name: $tag, body: $body}' |
    gitea -H "Content-Type: application/json" -d @- "$giteaApi" | jq .id)
for file in "$OUTPUT"/*
do
    gitea -o /dev/null -F "attachment=@$file" "$giteaApi/$releaseId/assets?name=${file##*/}"
done
# The Steam Workshop: the Windows build replaces the one in workshop/resources, then the whole folder uploads.
# The title, description and visibility stay as they are on Steam.
mkdir -p workshop/resources
cp release/build-windows/bin/anm2ed.exe workshop/resources/
changeNote="$VERSION"$'\n\n'"$notes"
changeNote=${changeNote//\\/\\\\}
changeNote=${changeNote//\"/\\\"}
cat >release/workshop.vdf <<EOF
"workshopitem"
{
    "appid" "250900"
    "publishedfileid" "$(sed -n 's|.*<id>\(.*\)</id>.*|\1|p' workshop/metadata.xml)"
    "contentfolder" "$PWD/workshop"
    "previewfile" "$PWD/workshop/preview.png"
    "changenote" "$changeNote"
}
EOF
steamcmd +login "$STEAM_USER" +workshop_build_item "$PWD/release/workshop.vdf" +quit
echo "Released $VERSION"
