# Generates a small film list in the MediathekView format for the tests.
import json, lzma, os
here = os.path.dirname(os.path.abspath(__file__))
meta = ('"Filmliste":["27.11.2026, 22:00","27.11.2026, 21:00","3","MSearch [Vers.: 3.1.250]","abc123"],'
        '"Filmliste":["Sender","Thema","Titel","Datum","Zeit","Dauer","Größe [MB]","Beschreibung","Url","Website",'
        '"Url Untertitel","Url RTMP","Url Klein","Url RTMP Klein","Url HD","Url RTMP HD","DatumL","Url History","Geo","neu"]')
def X(*v, ascii=False): return '"X":' + json.dumps(list(v), ensure_ascii=ascii)
films = [
    X("ARD","Tagesschau","Tagesschau 20:00 Uhr","27.11.2026","20:00:00","00:15:00","250","Nachrichten „aktuell“ mit \"Zitat\"\n",
      "https://media.example/ts/2000.mp4","https://www.ardmediathek.de/ts","https://media.example/ts/2000.xml","","25|2000_low.mp4","","25|2000_hd.mp4","","1795809600","","","true"),
    X("","","Tagesschau (mit Gebärdensprache)","27.11.2026","20:00:00","00:15:00","250","","https://media.example/ts/2000dgs.mp4",
      "https://www.ardmediathek.de/ts2","","","","","","","1795809600","","DE","false"),
    X("","Tatort","Tatort: Trailer zum Sonntag","26.11.2026","10:00:00","00:01:30","20","Vorschau","https://media.example/tatort/trailer.mp4",
      "","","","","","","","1795723200","","","false"),
    X("ZDF","heute journal","heute journal vom 27.11.2026 (Audiodeskription)","27.11.2026","21:45:00","00:30:00","500","Beschreibung äöü 😀",
      "https://zdf.example/hj/master.m3u8","https://www.zdf.de/hj","","","","","https://zdf.example/hj/hd.mp4","","1795815900","","DE-AT-CH","false", ascii=True),
    X("","Livestream","ZDF Livestream","","","","","","https://zdf.example/live.m3u8","","","","","","","","","","",""),
    X("rbtv","buten un binnen","Alte Sendung","01.01.2020","19:30:00","00:28:00","300","alt","https://rb.example/old.mp4",
      "","","","","","","","1577903400","","","false"),
]
s = '{' + meta + ',' + ',\n'.join(films) + '}'
open(os.path.join(here, 'sample.json'), 'w', encoding='utf-8').write(s)
open(os.path.join(here, 'sample.json.xz'), 'wb').write(lzma.compress(s.encode('utf-8'), format=lzma.FORMAT_XZ))
