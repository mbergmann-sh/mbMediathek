# Feature-Map: MediathekView → mbMediathek (Qt6/C++/qmake)

Grundlage: Analyse von `github.com/mediathekview/MediathekView` (Kotlin/Java-Swing, GPLv3).
mbMediathek ist eine eigenständige Neuimplementierung; es wurde kein Code übernommen,
nur Datenformate und Verhalten nachgebildet.

Legende: ✅ umgesetzt · 🟡 vereinfacht umgesetzt · ⏳ offen

## 1. Filmliste

| MediathekView | Verhalten | mbMediathek |
|---|---|---|
| `FilmListReader` | Komplettliste `https://liste.mediathekview.de/Filmliste-akt.xz` (XZ-komprimiertes JSON) | ✅ Download per `QNetworkAccessManager`, Entpacken per liblzma (mitgeliefert in 3rdparty/xz), Streaming-Parser |
| Diff-Liste | `Filmliste-diff.xz`, nur wenn vorhandene Liste nach 07:00 UTC des Tages erstellt wurde; Merge über Identität (Sender, Thema, URL, Website) | ✅ |
| JSON-Format | Objekt mit Schlüssel `Filmliste` (Metadaten + Feldnamen) und vielen gleichnamigen Schlüsseln `X` mit 20 Feldern; leerer Sender/Thema = wie Vorgänger | ✅ eigener Pull-Parser (QJsonDocument kann doppelte Schlüssel nicht) |
| URL-Kompression | `url_klein`/`url_hd` als `N|rest` = erste N Zeichen der Normal-URL + rest | ✅ |
| Lade-Optionen | Trailer/Teaser, Hörfassung, Gebärdensprache, Livestreams ausblenden; nur letzte N Tage; Sender-Auswahl | ✅ |
| Erkennung | Hörfassung/AD, Gebärdensprache, Trailer/Teaser, „(mit Untertitel)“, Livestream (Thema „Livestream“), m3u8-Playlist, neu-Flag | ✅ |
| Auto-Update beim Start | wenn Liste leer oder älter als 3 h | ✅ |
| Lokaler Cache | Liste im Konfig-Ordner | ✅ (`Filmliste-akt.xz` + `Filmliste-diff.xz` im AppData-Ordner, dazu `Filmliste-index.dat` für den schnellen Start; darf gelöscht werden) |
| Datei/URL manuell laden | Dialog „Filmliste laden“ | ✅ |
| Staffel/Episode-Erkennung | regelbasiert je Sender | ✅ aus dem Titel (`S01E05`, `(S01/E05)`, „Staffel 1, Folge 5“), Spalte „Folge“, `%E` im Dateinamen |
| Regelmäßige Aktualisierung | im laufenden Betrieb, einstellbar | ✅ nur wenn der Server eine neuere Liste hat (ETag) |

## 2. Tab „Filme“ (Suche/Filter)

| Funktion | mbMediathek |
|---|---|
| Tabelle: Nr, Sender, Thema, Titel, Datum, Zeit, Dauer, Größe, HD, UT, Geo | ✅ eigenes Model mit Index-Vektor (schnell bei ~700 000 Filmen), Sortierung je Spalte |
| Sender-/Thema-Auswahl (Thema abhängig vom Sender) | ✅ |
| Suchfeld, Komma = ODER, `#:` = regulärer Ausdruck | ✅ Suchbereich Thema/Titel oder zusätzlich Beschreibung |
| Mindest-/Höchstdauer, Zeitraum (Tage) | ✅ |
| Nur neue / nur HD / nur mit UT / ohne Abos / ohne Gesehene / ohne Livestreams / nur Livestreams / keine Trailer, AD, DGS | ✅ |
| Filmbeschreibung unten, Link zur Website | ✅ |
| Gesehen-Markierung (Historie) | ✅ |
| Kontextmenü: Abspielen, Speichern, Merken, Abo anlegen, Blacklist-Eintrag, URL kopieren | ✅ |
| Lucene-Abfragesprache | ⏳ (statt dessen MV-kompatibles Suchfeld) |
| Gespeicherte Filter | ✅ |
| Doppelte Filme und Geo-gesperrte ausblenden | ✅ |
| Bandbreiten-Diagramm | ⏳ |

## 3. Abspielen / Programmsets

| MediathekView | mbMediathek |
|---|---|
| Programmsets (`pset_linux.xml` etc.) mit Programmen, Schaltern `%f %F %a %b %w **` | 🟡 je ein konfigurierbares Abspiel-Programm (Standard `vlc %f --play-and-exit`) und Aufnahme-Programm (Standard `ffmpeg -i %f -c copy -bsf:a aac_adtstoasc **`) |
| Auflösung wählen (niedrig/normal/HD) | ✅ |

## 4. Downloads

| Funktion | mbMediathek |
|---|---|
| Direkter HTTP-Download (mp4) mit `.part`-Datei, Fortschritt, Bandbreite, Restzeit | ✅ |
| Externer Download (ffmpeg) für m3u8 mit Fortschritts-Parsing aus stderr (`Duration`, `time=`) | ✅ |
| Parallele Downloads (max. N), Warteschlange, Starten/Stoppen/Entfernen/Wiederholen | ✅ |
| Zieldateiname-Muster `%t %T %s %D %d %H %h %1..%6 %q %S %Z %z %N %i`, Feldlänge begrenzen, unzulässige Zeichen ersetzen | ✅ |
| Untertitel mitladen, TTML → SRT konvertieren | ✅ |
| Infodatei (.txt) mitspeichern | ✅ |
| Download-Liste persistent | ✅ |
| Automatische Wiederholung mit Fortsetzen bei Abbruch oder Stillstand | ✅ |
| Bandbreitenbegrenzung | ✅ (gesamt, kB/s, nur direkte Downloads) |
| Dialog „Film speichern“: Qualität mit Dateigrößen (HEAD-Abfrage), Zielordner mit Verlauf und Auswahl, Dateiname, freier Speicher mit Warnung, Untertitel, Infodatei, sofort starten; auch für mehrere Filme | ✅ |
| „Download ändern …“ (Ordner, Name, Optionen; .part-Datei wird mitverschoben) | ✅ |
| JDownloader-Export | ⏳ |

## 5. Abos

| Funktion | mbMediathek |
|---|---|
| Felder: aktiv, Name, Sender, Thema (exakt), Titel, Thema-Titel, Irgendwo, Mindest-/Höchstdauer, Unterordner | ✅ |
| Treffer: Titel-Filter auf Titel, Thema-Titel auf Thema ODER Titel, Irgendwo auf Beschreibung/Thema/Titel, Komma = ODER, `#:` = Regex | ✅ |
| „Abos suchen“: Downloads für passende Filme anlegen, bereits geladene über Abo-Historie überspringen | ✅ |
| Abo-Spalte in der Filmtabelle | ✅ |
| Automatisch nach Laden der Filmliste | ✅ (Option) |
| Trefferzahl je Abo und je Blacklist-Regel, 0 in Rot | ✅ |

## 6. Merkliste (Bookmarks)

✅ Filme merken, eigene Notiz, Liste mit Abspielen/Speichern/Entfernen, Hinweis wenn Film nicht mehr in der Liste. ⏳ „verfügbar bis“-Abfrage.

## 7. Blacklist

✅ Regeln Sender/Thema/Titel/Thema-Titel, aktiv/inaktiv, Modus Blacklist oder Whitelist, optional auch für Abos, Mindestdauer-Filter, Zukunfts-Filme ausblenden.

## 8. Einstellungen

✅ Downloadordner, Dateinamenmuster, max. Feldlänge, parallele Downloads, Bandbreite, ffmpeg-/Player-Befehl, bevorzugte Auflösung, Untertitel/Infodatei, Filmliste: Tage/Ausschlüsse/Auto-Update/Quelle, Abos automatisch suchen. Speicherung: `QSettings` + JSON-Dateien im AppData-Ordner.

## 9. Audiothek, Livestreams, Online-Suche, Hintergrund

| Funktion | mbMediathek |
|---|---|
| Audiothek (SQLite-Datei von `hlssi.mediathekview.de`): suchen, abspielen, speichern | ✅ |
| Livestreams mit laufendem Programm (Zapp-Schnittstelle) | ✅ |
| Online-Suche bei ARD, ZDF und ARTE | ✅ ARTE als HLS-Stream (Download über ffmpeg) |
| Symbol im Infobereich, Benachrichtigungen, Weiterlaufen beim Schließen, `--minimized` | ✅ |
| Übernahme aus MediathekView (`mediathek.xml`, `abo-rules.json`, `blacklist-rules.json`, `history.db`, `history.txt` …) | ✅ |

## 10. Nicht übernommen (bewusst/später)

⏳ Update-Prüfung, macOS-/Windows-Spezifika.
