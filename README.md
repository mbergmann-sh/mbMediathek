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

## Bauen

Voraussetzungen: Qt ≥ 6.2 (Core, Network, Concurrent, Widgets, Test), liblzma (xz-utils), C++17-Compiler.

```sh
# Debian/Ubuntu
sudo apt install qt6-base-dev qmake6 liblzma-dev
mkdir build && cd build
qmake6 ../mbMediathek.pro
make -j$(nproc)
./bin/mbMediathek
```

macOS (Homebrew): `brew install qt xz`, dann `qmake ../mbMediathek.pro && make`; ggf.
`INCLUDEPATH+=$(brew --prefix xz)/include LIBS+=-L$(brew --prefix xz)/lib` an qmake übergeben.
Windows (MSYS2/MinGW): Pakete `mingw-w64-x86_64-qt6-base` und `mingw-w64-x86_64-xz`.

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
