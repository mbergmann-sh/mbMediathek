#!/usr/bin/env bash
# Builds a Debian/Ubuntu package (.deb) of mbMediathek.
#
#   install/debian/build-deb.sh [--no-tests] [--install]
#
# - installs missing build dependencies with apt-get (asks for sudo if needed)
# - builds the program with qmake6 in build-deb/
# - runs the unit tests (skip with --no-tests)
# - stages it with "make install" and packs install/Output/mbmediathek_<version>_<arch>.deb
# - --install installs the finished package afterwards
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="$ROOT/build-deb"
OUTPUT="$ROOT/install/Output"
RUN_TESTS=1
INSTALL_AFTER=0
for arg in "$@"; do
    case "$arg" in
        --no-tests) RUN_TESTS=0 ;;
        --install) INSTALL_AFTER=1 ;;
        -h|--help) sed -n '2,10p' "$0"; exit 0 ;;
        *) echo "Unbekannte Option / unknown option: $arg" >&2; exit 2 ;;
    esac
done

step() { printf '\n\033[1;36m==> %s\033[0m\n' "$*"; }
die() { printf '\033[1;31mFEHLER / ERROR: %s\033[0m\n' "$*" >&2; exit 1; }

SUDO=""
if [ "$(id -u)" -ne 0 ]; then
    command -v sudo >/dev/null || die "Bitte als root ausführen oder sudo installieren / run as root or install sudo"
    SUDO="sudo"
fi

command -v dpkg >/dev/null && command -v apt-get >/dev/null || die "Dieses Skript braucht Debian/Ubuntu (dpkg, apt-get)"

# --- 1. build dependencies --------------------------------------------------------
step "Abhängigkeiten prüfen / checking build dependencies"
BUILD_DEPS=(build-essential qt6-base-dev qt6-base-dev-tools qmake6 qt6-l10n-tools libqt6sql6-sqlite xz-utils
            dpkg-dev pkg-config file)
missing=()
for p in "${BUILD_DEPS[@]}"; do
    if ! dpkg-query -W -f='${Status}' "$p" 2>/dev/null | grep -q "install ok installed"; then
        missing+=("$p")
    fi
done
if [ ${#missing[@]} -gt 0 ]; then
    echo "Fehlende Pakete / missing packages: ${missing[*]}"
    $SUDO apt-get update
    DEBIAN_FRONTEND=noninteractive $SUDO apt-get install -y --no-install-recommends "${missing[@]}"
else
    echo "Alle Pakete vorhanden / all packages present"
fi

QMAKE="$(command -v qmake6 || true)"
[ -n "$QMAKE" ] || QMAKE=/usr/lib/qt6/bin/qmake
[ -x "$QMAKE" ] || die "qmake6 nicht gefunden / not found"
export PATH="$("$QMAKE" -query QT_INSTALL_BINS):$PATH"   # lrelease etc.

VERSION="$(sed -n 's/^[[:space:]]*VERSION[[:space:]]*=[[:space:]]*\([0-9.]*\).*/\1/p' "$ROOT/src/app/app.pro" | head -1)"
[ -n "$VERSION" ] || VERSION=0.0.0
ARCH="$(dpkg --print-architecture)"
PKG=mbmediathek
echo "Version $VERSION, Architektur $ARCH"

# --- 2. build ------------------------------------------------------------------------
step "Bauen / building"
mkdir -p "$BUILD"
cd "$BUILD"
"$QMAKE" "$ROOT/mbMediathek.pro" PREFIX=/usr CONFIG+=release
make -j"$(nproc)"

# --- 3. tests ------------------------------------------------------------------------
if [ "$RUN_TESTS" -eq 1 ]; then
    step "Tests"
    QT_QPA_PLATFORM=offscreen "$BUILD/tests/tst_core/tst_core" -o -,txt
    QT_QPA_PLATFORM=offscreen "$BUILD/tests/tst_v1/tst_v1" -o -,txt
    QT_QPA_PLATFORM=offscreen "$BUILD/tests/tst_app/tst_app" -o -,txt
fi

# --- 4. stage --------------------------------------------------------------------
step "Paket zusammenstellen / staging package"
STAGE="$BUILD/debroot"
rm -rf "$STAGE"
make -C "$BUILD/src/app" install INSTALL_ROOT="$STAGE"
strip --strip-unneeded "$STAGE/usr/bin/mbMediathek"
ln -s mbMediathek "$STAGE/usr/bin/mbmediathek"

DOC="$STAGE/usr/share/doc/$PKG"
install -d "$DOC"
install -m 644 "$ROOT/README.md" "$DOC/README.md"
cat > "$DOC/copyright" <<EOF
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: mbMediathek
Source: https://github.com/mbergmann-sh/mbmediathek

Files: *
Copyright: 2026 Michael Bergmann
License: GPL-3+
 On Debian systems, the full text of the GNU General Public License
 version 3 can be found in /usr/share/common-licenses/GPL-3.
EOF
printf '%s (%s) unstable; urgency=medium\n\n  * Package built from source.\n\n -- Michael Bergmann <23148422+mbergmann-sh@users.noreply.github.com>  %s\n' \
    "$PKG" "$VERSION" "$(date -R)" | gzip -9n > "$DOC/changelog.Debian.gz"
chmod 644 "$DOC/changelog.Debian.gz"

install -d "$STAGE/usr/share/man/man1"
cat <<EOF | gzip -9n > "$STAGE/usr/share/man/man1/mbMediathek.1.gz"
.TH MBMEDIATHEK 1 "$(date +%Y-%m-%d)" "$VERSION" "mbMediathek"
.SH NAME
mbMediathek \- search, play and download from public broadcaster media libraries
.SH SYNOPSIS
.B mbMediathek
[\fB\-\-lang\fR de|en] [\fB\-\-minimized\fR]
.SH DESCRIPTION
Qt desktop client for the MediathekView film list.
EOF

# --- 5. control file with automatically determined library dependencies -------------
step "Abhängigkeiten ermitteln / computing dependencies"
SHL="$BUILD/shlibdeps"
rm -rf "$SHL" && mkdir -p "$SHL/debian"
printf 'Source: %s\n\nPackage: %s\nArchitecture: any\n' "$PKG" "$PKG" > "$SHL/debian/control"
SHLIBS="$(cd "$SHL" && dpkg-shlibdeps -O -e"$STAGE/usr/bin/mbMediathek" 2>/dev/null | sed -n 's/^shlibs:Depends=//p')"
[ -n "$SHLIBS" ] || die "dpkg-shlibdeps lieferte nichts / returned nothing"
# Qt loads the window system (xcb/wayland), SQLite and TLS plugins at runtime; they are not linked directly.
EXTRA_DEPS="qt6-qpa-plugins, libqt6sql6-sqlite, libssl3t64 | libssl3"
SIZE="$(du -sk --exclude=DEBIAN "$STAGE" | cut -f1)"

install -d "$STAGE/DEBIAN"
cat > "$STAGE/DEBIAN/control" <<EOF
Package: $PKG
Version: $VERSION
Section: video
Priority: optional
Architecture: $ARCH
Installed-Size: $SIZE
Depends: $SHLIBS, $EXTRA_DEPS
Recommends: vlc, ffmpeg, qt6-translations-l10n
Maintainer: Michael Bergmann <23148422+mbergmann-sh@users.noreply.github.com>
Homepage: https://github.com/mbergmann-sh/mbmediathek
Description: Search, play and download from public broadcaster media libraries
 mbMediathek is a Qt 6 desktop client for the film list of the MediathekView
 project. It searches the media libraries of German-language public
 broadcasters (ARD, ZDF, ARTE, 3sat, ORF, SRF, ...), plays films with an
 external player and downloads them, including subscriptions, bookmarks
 and a blacklist. The user interface is available in German and English.
EOF
cat > "$STAGE/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
if [ "$1" = "configure" ]; then
    command -v update-desktop-database >/dev/null && update-desktop-database -q /usr/share/applications || true
    command -v gtk-update-icon-cache >/dev/null && gtk-update-icon-cache -q -t /usr/share/icons/hicolor || true
fi
exit 0
EOF
cp "$STAGE/DEBIAN/postinst" "$STAGE/DEBIAN/postrm"
sed -i 's/"configure"/"remove"/' "$STAGE/DEBIAN/postrm"
chmod 755 "$STAGE/DEBIAN/postinst" "$STAGE/DEBIAN/postrm"
find "$STAGE" -type d -exec chmod 755 {} +
find "$STAGE/usr/share" -type f -exec chmod 644 {} +

# --- 6. build the package ----------------------------------------------------------
step ".deb bauen / building .deb"
mkdir -p "$OUTPUT"
DEB="$OUTPUT/${PKG}_${VERSION}_${ARCH}.deb"
dpkg-deb --root-owner-group -Zxz --build "$STAGE" "$DEB"
dpkg-deb --info "$DEB" | sed -n '/Package:/,/Description:/p'
if command -v lintian >/dev/null; then
    lintian --no-tag-display-limit "$DEB" || true
fi

if [ "$INSTALL_AFTER" -eq 1 ]; then
    step "Installieren / installing"
    $SUDO apt-get install -y "$DEB"
fi

printf '\n\033[1;32mFertig / done: %s\033[0m\n' "$DEB"
