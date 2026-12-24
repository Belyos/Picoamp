#!/bin/sh
# Builds installers in every flavour NSIS has and checks that all presets come out: nsis.sh presetdir workdir classdir (needs makensis)
set -e; P=$(cd "$1"; pwd); W=$2; mkdir -p "$W"; cd "$W"
for c in zlib bzip2 lzma; do for s in "" "/SOLID"; do for u in true false; do n=$c$(echo $s | tr -d /)-$u
printf 'Unicode %s\nSetCompressor %s %s\nName "Test"\nOutFile "%s.exe"\nInstallDir "$PROGRAMFILES\\Winamp"\nPage directory\nPage instfiles\nSection\nSetOutPath "$INSTDIR\\Plugins\\avs\\Test"\nFile "%s/*.avs"\nWriteUninstaller "$INSTDIR\\u.exe"\nSectionEnd\nSection Uninstall\nSectionEnd\n' $u "$s" $c $n "$P" > $n.nsi; makensis -V2 $n.nsi > $n.log || { cat $n.log; exit 1; }; done; done; done
