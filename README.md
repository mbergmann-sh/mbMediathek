# mbMediathek

© 2026 Michael Bergmann · GPL-3.0-or-later

Desktop-Programm (Qt 6 / C++17 / qmake) zum Durchsuchen der Mediatheken öffentlich-rechtlicher
Sender – eine Neuimplementierung des Funktionsumfangs von
[MediathekView](https://github.com/mediathekview/MediathekView) auf Basis derselben Filmliste.

* Filmliste (`Filmliste-akt.xz`) laden, Diff-Liste einarbeiten, lokal zwischenspeichern
* Filme suchen und filtern (Sender, Thema, Suchbegriffe mit `,` = oder und `#:` = Regex, Dauer, Zeitraum, HD, UT, neu …)
* Abspielen mit externem Player (Standard: VLC)
* Downloads: direkt per HTTP (mit Fortsetzen) oder per ffmpeg für HLS-Streams, parallel, Bandbreitenlimit,
  Untertitel (TTML → SRT), Infodatei, Dateinamen-Muster wie MediathekView
* Abgebrochene oder hängende Downloads werden automatisch fortgesetzt
* Abos mit Abo-Historie, Merkliste, Gesehen-Historie, Blacklist/Whitelist, jeweils mit Trefferzahl (0 = rot)
* Gespeicherte Filter, Doppelte und Geo-gesperrte Filme ausblenden, Staffel/Folge erkennen (`%E` im Dateinamen)
* Audiothek, Livestreams mit laufendem Programm, Online-Suche direkt bei ARD, ZDF und ARTE
* Läuft auf Wunsch im Infobereich weiter: Filmliste regelmäßig aktualisieren, Abos suchen, benachrichtigen
* Übernahme von Abos, Blacklist und Verläufen aus MediathekView (*Datei → Aus MediathekView übernehmen …*)

Details und Stand: [doc/FEATURES.md](doc/FEATURES.md).

![Reiter Filme mit einer künstlichen Filmliste](doc/screenshot-filme.png)

Leistung (synthetische Liste, 700 000 Filme, 4 Kerne): erstes Einlesen ca. 7 s, jeder weitere Start ca. 1 s, ca. 600 MB RAM, Suche 20–100 ms.

## Online-Dienste

Die Audiothek und das laufende Programm der Livestreams stammen vom MediathekView-Projekt. Die Online-Suche
nutzt die Schnittstellen der Webseiten von ARD, ZDF und ARTE. Diese sind nicht dokumentiert und können sich
jederzeit ändern; dann meldet der Reiter einen Fehler, alles andere funktioniert weiter. Filme von ARTE gibt
es dort nur als Stream, zum Herunterladen wird ffmpeg gebraucht.

## Sprache / Language

Die Oberfläche gibt es auf Deutsch und Englisch. Standard ist die Systemsprache; umstellen unter
*Einstellungen → Allgemein* oder beim Start mit `--lang de` bzw. `--lang en`.
Übersetzungen liegen in `translations/mbmediathek_de.ts` (Quellsprache Englisch, bearbeitbar mit Qt Linguist).

## Erscheinungsbild und gemerkte Einstellungen

Standard ist das Theme **Visual Studio Code Dark** aus AmigaED 4.0 bzw. den Vivia-Programmen; umschaltbar unter
*Ansicht → Erscheinungsbild* oder in den Einstellungen (auch „Dark“, der Systemstandard und alle Qt-Styles).

Das Programm merkt sich Position und Größe aller Fenster und Dialoge, die Werkzeugleiste, Spaltenbreiten,
Spaltenreihenfolge und Sortierung aller Tabellen, die Teilung zwischen Filmliste und Beschreibung, den
geöffneten Reiter, die Filter samt Sender und Thema sowie den zuletzt geöffneten Filmlisten-Ordner. Fenster
werden an kleine Bildschirme angepasst (z. B. 1366 × 768) und immer vollständig sichtbar geöffnet.

## Windows-Installer

**Der Installer entsteht automatisch beim Bauen:** In Qt Creator das Kit „MinGW 64-bit“ und oben links
**Release** wählen, dann *Erstellen*. Nach dem Linken wird `mbMediathek.exe` mit **windeployqt** aufbereitet
und mit dem **Qt Installer Framework** zu `install\Output\mbMediathek-<Version>-win64-setup.exe` gepackt
(im Quellordner). Debug-Builds erzeugen keinen Installer. Abschalten lässt sich das mit
`CONFIG+=no_installer` in den qmake-Argumenten.

Ohne Qt Creator geht dasselbe mit `install\windows\build-installer.bat` (Doppelklick): baut, testet und packt.

Gebaut wird mit **Qt 6 und MinGW 13** (64 Bit). Benötigt:

- Qt 6 für „MinGW 64-bit“, dazu unter „Developer and Designer Tools“ **MinGW 13.1.0 64-bit** und das
  **Qt Installer Framework** (alles über das Qt Maintenance Tool, Standardordner `C:\Qt`).

Das Skript findet diese Ordner selbst. Wenn nicht, lassen sie sich angeben:
`build-installer.bat -QtDir C:\Qt\6.8.3\mingw_64 -MingwDir C:\Qt\Tools\mingw1310_64\bin`.
windeployqt legt die Qt-DLLs und die MinGW-Laufzeit (`libgcc_s_seh-1.dll`, `libstdc++-6.dll`,
`libwinpthread-1.dll`) mit ins Paket.

## Debian-/Ubuntu-Paket

```sh
install/debian/build-deb.sh            # installiert fehlende Pakete, baut, testet, packt
install/debian/build-deb.sh --install  # zusätzlich gleich installieren
```

Ergebnis: `install/Output/mbmediathek_<Version>_<Arch>.deb`. Abhängigkeiten werden mit `dpkg-shlibdeps`
ermittelt; VLC und ffmpeg werden empfohlen.

## Selbst bauen

Voraussetzungen: Qt ≥ 6.2 (Core, Network, Concurrent, Sql mit SQLite, Widgets, Test, Linguist-Tools) und ein C++17-Compiler.
Sonst wird nichts gebraucht: liblzma (xz 5.6.4, nur der Decoder, Lizenz 0BSD) liegt in `3rdparty/xz` und wird
mitkompiliert. In Qt Creator einfach `mbMediathek.pro` öffnen und bauen. Wer lieber die System-Bibliothek nimmt:
`qmake CONFIG+=system_lzma`.

```sh
sudo apt install qt6-base-dev qmake6 qt6-l10n-tools libqt6sql6-sqlite
mkdir build && cd build
qmake6 ../mbMediathek.pro
make -j$(nproc)
./bin/mbMediathek
```

Zur Laufzeit werden `vlc` (Abspielen) und `ffmpeg` (HLS-Downloads) im `PATH` erwartet; beides ist in den
Einstellungen änderbar.

## Tests

```sh
cd build
./tests/tst_core/tst_core                      # Parser, Filter, Abos, Downloads …
./tests/tst_v1/tst_v1                          # Funktionen von 1.0: Wiederholungen, Übernahme, Online-Dienste …
QT_QPA_PLATFORM=offscreen ./tests/tst_app/tst_app   # Oberfläche
./tests/bench_filmlist/bench_filmlist Filmliste-akt.xz tatort   # Lade-/Filter-Benchmark
```

`tests/data/make_sample.py` erzeugt die kleine Test-Filmliste neu.

## Daten

Einstellungen liegen in `QSettings` (Linux: `~/.config/mbMediathek/mbMediathek.conf`), alles andere im
App-Datenordner (Linux: `~/.local/share/mbMediathek/mbMediathek/`): Filmlisten-Cache, `abos.json`,
`blacklist.json`, `bookmarks.json`, `downloads.json`, `filters.json`, `audiothek.db`, `history-seen.txt`, `history-abo.txt`.

## Lizenz

© 2026 Michael Bergmann. GPL-3.0-or-later. Datenformat und Verhalten orientieren sich an MediathekView (GPLv3); der Code ist
eigenständig geschrieben.
