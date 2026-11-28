# mbMediathek

Desktop-Programm (Qt 6 / C++17 / qmake) zum Durchsuchen der Mediatheken öffentlich-rechtlicher
Sender – eine Neuimplementierung des Funktionsumfangs von
[MediathekView](https://github.com/mediathekview/MediathekView) auf Basis derselben Filmliste.

* Filmliste (`Filmliste-akt.xz`) laden, Diff-Liste einarbeiten, lokal zwischenspeichern
* Filme suchen und filtern (Sender, Thema, Suchbegriffe mit `,` = oder und `#:` = Regex, Dauer, Zeitraum, HD, UT, neu …)
* Abspielen mit externem Player (Standard: VLC)
* Downloads: direkt per HTTP (mit Fortsetzen) oder per ffmpeg für HLS-Streams, parallel, Bandbreitenlimit,
  Untertitel (TTML → SRT), Infodatei, Dateinamen-Muster wie MediathekView
* Abos mit Abo-Historie, Merkliste, Gesehen-Historie, Blacklist/Whitelist

Details und Stand: [doc/FEATURES.md](doc/FEATURES.md).

![Filme-Tab mit 700 000 Filmen](doc/screenshot-filme.png)

Leistung (synthetische Liste, 700 000 Filme, 4 Kerne): Einlesen ca. 5 s, ca. 750 MB RAM, Suche 20–150 ms.

## Sprache / Language

Die Oberfläche gibt es auf Deutsch und Englisch. Standard ist die Systemsprache; umstellen unter
*Einstellungen → Allgemein* oder beim Start mit `--lang de` bzw. `--lang en`.
Übersetzungen liegen in `translations/mbmediathek_de.ts` (Quellsprache Englisch, bearbeitbar mit Qt Linguist).

## Windows-Installer

`install\windows\build-installer.bat` (Doppelklick) bzw. `build-installer.ps1` baut das Programm,
bereitet es mit **windeployqt** auf und erzeugt mit dem **Qt Installer Framework** ein Setup-Programm in
`install\Output\mbMediathek-<Version>-win64-setup.exe`.

Benötigt: Qt 6 (MSVC 2022 64-bit) mit Qt Installer Framework (beides über den Qt Maintenance Tool),
Visual Studio 2022 Build Tools und liblzma, z. B. `vcpkg install liblzma:x64-windows`.
Pfade lassen sich übergeben: `build-installer.bat -QtDir C:\Qt\6.8.3\msvc2022_64 -LzmaDir C:\vcpkg\installed\x64-windows`.

Automatisch: GitHub Actions (`.github/workflows/build.yml`) baut bei jedem Push den Installer und das
Debian-Paket; die Dateien stehen unter *Actions → Build → Artifacts*. Bei einem Tag `v*` werden sie an das
Release gehängt.

## Debian-/Ubuntu-Paket

```sh
install/debian/build-deb.sh            # installiert fehlende Pakete, baut, testet, packt
install/debian/build-deb.sh --install  # zusätzlich gleich installieren
```

Ergebnis: `install/Output/mbmediathek_<Version>_<Arch>.deb`. Abhängigkeiten werden mit `dpkg-shlibdeps`
ermittelt; VLC und ffmpeg werden empfohlen.

## Selbst bauen

Voraussetzungen: Qt ≥ 6.2 (Core, Network, Concurrent, Widgets, Test, Linguist-Tools), liblzma, C++17-Compiler.

```sh
sudo apt install qt6-base-dev qmake6 qt6-l10n-tools liblzma-dev
mkdir build && cd build
qmake6 ../mbMediathek.pro
make -j$(nproc)
./bin/mbMediathek
```

Zur Laufzeit werden `vlc` (Abspielen) und `ffmpeg` (HLS-Downloads) im `PATH` erwartet; beides ist in den
Einstellungen änderbar.

## Tests

```sh
cd build/tests/tst_core && ./tst_core          # Unit-Tests (Parser, Filter, Abos, Downloads …)
./tests/bench_filmlist/bench_filmlist Filmliste-akt.xz tatort   # Lade-/Filter-Benchmark
```

`tests/data/make_sample.py` erzeugt die kleine Test-Filmliste neu.

## Daten

Einstellungen liegen in `QSettings` (Linux: `~/.config/mbMediathek/mbMediathek.conf`), alles andere im
App-Datenordner (Linux: `~/.local/share/mbMediathek/mbMediathek/`): Filmlisten-Cache, `abos.json`,
`blacklist.json`, `bookmarks.json`, `downloads.json`, `history-seen.txt`, `history-abo.txt`.

## Lizenz

GPL-3.0-or-later. Datenformat und Verhalten orientieren sich an MediathekView (GPLv3); der Code ist
eigenständig geschrieben.
