#!/bin/bash
# empaqueter.sh — fabrique un DMG prêt à installer pour ChatIA.
#
#   ./empaqueter.sh              → dist/ChatIA-3.0-universal.dmg
#   ./empaqueter.sh 3.1          → dist/ChatIA-3.1-universal.dmg
#
# Le DMG contient « ChatIA.app », à glisser dans Applications : double-clic,
# et ChatIA s'ouvre dans une vraie fenêtre (Cocoa, rendu CoreText). Le binaire
# est universel (arm64 + x86_64) : Mac Intel comme Mac Apple silicon. libcurl
# est chargée à l'exécution, rien d'autre à installer.
#
# Le mode texte reste disponible : « ChatIA.app/Contents/MacOS/chatia-bin
# --texte » (utile par ssh, ou pour les copies d'écran de terminal).
#
# Limite connue : la signature est ad hoc, sans notarisation. Au premier
# lancement d'un DMG téléchargé, macOS demande une confirmation (clic droit →
# Ouvrir) ou :
#   xattr -dr com.apple.quarantine /Applications/ChatIA.app
set -euo pipefail

version="${1:-3.0}"
ici="$(cd "$(dirname "$0")" && pwd)"
cd "$ici"

tomc="../build/tomc"
if [ ! -x "$tomc" ]; then
    echo "empaqueter : $tomc introuvable ; lance « make » à la racine du dépôt." >&2
    exit 1
fi
for outil in hdiutil lipo iconutil sips codesign; do
    if ! command -v "$outil" >/dev/null 2>&1; then
        echo "empaqueter : $outil est nécessaire (macOS)." >&2
        exit 1
    fi
done

travail="$ici/build-empaquet"
dist="$ici/dist"
rm -rf "$travail"
mkdir -p "$travail" "$dist"

echo "1/6 · compilation arm64 et x86_64"
for arch in arm64 x86_64; do
    TOM_CC="clang -arch $arch -framework Cocoa" "$tomc" build main.tom --backend c11 \
        --link natif/chatia_reseau.c --link natif/chatia_terminal.c \
        --link natif/chatia_fenetre.m \
        -o "$travail/chatia-$arch" >/dev/null
done

echo "2/6 · binaire universel"
lipo -create "$travail/chatia-arm64" "$travail/chatia-x86_64" \
    -output "$travail/chatia-bin"

echo "3/6 · application ChatIA.app"
app="$travail/ChatIA.app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
mv "$travail/chatia-bin" "$app/Contents/MacOS/chatia-bin"

# Le lanceur ouvre ChatIA dans sa fenêtre. « open -a » ne demande aucune
# autorisation d'automatisation, contrairement à osascript.
cat > "$app/Contents/MacOS/ChatIA" <<'LANCEUR'
#!/bin/sh
# ChatIA.app — ouvre ChatIA dans sa fenêtre Cocoa.
ici=$(cd "$(dirname "$0")" && pwd)
exec "$ici/chatia-bin" --fenetre
LANCEUR
chmod +x "$app/Contents/MacOS/ChatIA"

cat > "$app/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key>
    <string>ChatIA</string>
    <key>CFBundleDisplayName</key>
    <string>ChatIA</string>
    <key>CFBundleIdentifier</key>
    <string>fr.tom.chatia</string>
    <key>CFBundleExecutable</key>
    <string>ChatIA</string>
    <key>CFBundleIconFile</key>
    <string>ChatIA</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleInfoDictionaryVersion</key>
    <string>6.0</string>
    <key>CFBundleShortVersionString</key>
    <string>$version</string>
    <key>CFBundleVersion</key>
    <string>$version</string>
    <key>LSMinimumSystemVersion</key>
    <string>11.0</string>
    <key>LSUIElement</key>
    <true/>
    <key>NSHighResolutionCapable</key>
    <true/>
    <key>NSHumanReadableCopyright</key>
    <string>ChatIA — portage TOM du client Android : interface ZeroKit, réseau en C.</string>
</dict>
</plist>
PLIST

echo "4/6 · icône"
python3 outils/icone.py "$travail/icone-1024.png"
iconset="$travail/ChatIA.iconset"
mkdir -p "$iconset"
for taille in 16 32 128 256 512; do
    sips -z "$taille" "$taille" "$travail/icone-1024.png" \
        --out "$iconset/icon_${taille}x${taille}.png" >/dev/null 2>&1
    double=$((taille * 2))
    sips -z "$double" "$double" "$travail/icone-1024.png" \
        --out "$iconset/icon_${taille}x${taille}@2x.png" >/dev/null 2>&1
done
iconutil -c icns "$iconset" -o "$app/Contents/Resources/ChatIA.icns"

echo "5/6 · signature ad hoc"
codesign --force --sign - --timestamp=none "$app/Contents/MacOS/chatia-bin" >/dev/null
codesign --force --sign - --timestamp=none "$app" >/dev/null

echo "6/6 · DMG"
etape="$travail/etape"
mkdir -p "$etape"
cp -R "$app" "$etape/ChatIA.app"
ln -s /Applications "$etape/Applications"
cat > "$etape/Lisez-moi.txt" <<'NOTE'
ChatIA — application macOS
==========================

Installer : glisser ChatIA.app dans le dossier Applications, puis ouvrir
l'application. ChatIA s'ouvre dans sa propre fenêtre : fil des messages à
bulles, saisie, panneaux (IA, conversations, réglages, aide), défilement à
la molette, redimensionnement.

Premier lancement : l'application est signée ad hoc, sans notarisation.
macOS peut refuser de l'ouvrir (« développeur non identifié »). Deux
clics droit → « Ouvrir », ou bien dans le Terminal :

    xattr -dr com.apple.quarantine /Applications/ChatIA.app

Fenêtre : Entrée envoie ; ^C arrête une réponse en cours, puis quitte ;
⌘Q quitte ; ⌘V colle ; molette fait défiler ; « m » change d'IA ;
« c » conversations ; « s » réglages ; « ? » aide.
Mode texte (par ssh) : chatia-bin --texte

Sans clé, le fournisseur « Découverte » répond déjà. Les conversations
sont écrites dans ~/.chatia, en JSON lisible.

Désinstaller : supprimer /Applications/ChatIA.app et, si on veut aussi
effacer les conversations, le dossier ~/.chatia.
NOTE

dmg="$dist/ChatIA-$version-universal.dmg"
rm -f "$dmg"
hdiutil create -quiet -volname "ChatIA $version" -srcfolder "$etape" \
    -fs HFS+ -format UDZO -ov "$dmg" >/dev/null

rm -rf "$travail"
echo
echo "DMG prêt : $dmg"
echo "taille   : $(du -h "$dmg" | cut -f1)"
echo "empreinte: $(shasum -a 256 "$dmg" | cut -d' ' -f1)"
echo "essai    : hdiutil attach \"$dmg\""
