"""Build the local NbtAndroidAuto plugin package (XML, manifest, text/image zips). Never installs anything.
Usage: python make_aa_entry_resources.py <output-dir>   (libNbtAndroidAuto.so is built separately in the QNX VM)
Text ids 2..9 are the status lines the plugin switches between (aa_entry_plugin.cpp kTxt*)."""
from pathlib import Path
import shutil
import sys
import zipfile
import xml.etree.ElementTree as ET

source = Path(__file__).resolve().parent
output = Path(sys.argv[1]).resolve()
output.mkdir(parents=True, exist_ok=True)
for name in ('NbtAndroidAuto.xml', 'NbtAndroidAuto.manifest'):
    ET.parse(source / name)
    # the HMI wants LF line ends and no BOM (car 2026-11-12); a Windows checkout may add CR
    data = (source / name).read_bytes().replace(b'\r\n', b'\n')
    if data.startswith(b'\xef\xbb\xbf'):
        data = data[3:]
    (output / name).write_bytes(data)
# keep every line short: the page shows about 25 characters per line (car 2026-11-08)
GERMAN = {
    1: 'Android Auto / CarPlay',
    2: 'Telefon per USB verbinden',
    3: 'Kein Telefon verbunden',
    4: 'Verbindung startet ...',
    5: 'Telefon verbunden',
    6: 'Telefon neu anstecken',
    7: 'Geraet ohne Android Auto',
    8: 'Dienst laeuft nicht',
    9: 'Nur das Telefon anstecken',
    10: 'Decoder',
    11: 'Decoder: Software',
    12: 'Decoder: Hardware',
    13: 'Gilt nach NBT-Neustart',
    14: 'Erst NBT neu starten',
    19: 'Android Auto neu starten',
    20: 'Android Auto startet neu',
    21: 'NBT neu starten',
    22: 'NBT jetzt neu starten?',
    23: 'Jetzt neu starten',
    24: 'Startet neu ...',
    25: 'Erst 30 s nach dem Start',
    26: 'Neustart laeuft bereits',
    27: 'Seite erneut oeffnen',
    28: 'Gateway nicht erreichbar',
    29: 'Neustart abgelehnt',
    30: 'Keine Antwort vom Gateway',
}
ENGLISH = {
    1: 'Android Auto / CarPlay',
    2: 'Connect phone via USB',
    3: 'No phone connected',
    4: 'Connecting ...',
    5: 'Phone connected',
    6: 'Reconnect the phone',
    7: 'No Android Auto device',
    8: 'Service not running',
    9: 'Connect only the phone',
    10: 'Decoder',
    11: 'Decoder: software',
    12: 'Decoder: hardware',
    13: 'Applies after NBT restart',
    14: 'Restart the NBT first',
    19: 'Restart Android Auto',
    20: 'Android Auto restarting',
    21: 'Restart NBT',
    22: 'Restart the head unit now?',
    23: 'Restart now',
    24: 'Restarting ...',
    25: 'Not yet: 30 s after boot',
    26: 'Restart already running',
    27: 'Open the page again',
    28: 'Gateway not reachable',
    29: 'Reset refused by the unit',
    30: 'No answer from gateway',
}
# REQ-091 B10: the dpi button's lines (text ids 31..38). They live outside the dictionaries above so that this change
# merges into the Korean file of REQ-091 B8 without touching it; every language gets them, Korean if it exists, the
# English line otherwise.
DPI_ENGLISH = {
    31: 'DPI 120',
    32: 'DPI 140',
    33: 'DPI 150',
    34: 'DPI 160',
    35: 'DPI: default',
    36: 'Restart the service',
    37: 'No effect with decoder',
    38: 'DPI button off',
}
DPI_GERMAN = {
    31: 'DPI 120',
    32: 'DPI 140',
    33: 'DPI 150',
    34: 'DPI 160',
    35: 'DPI: Standard',
    36: 'Dienst neu starten',
    37: 'Mit Decoder wirkungslos',
    38: 'DPI-Taste aus',
}
DPI_KOREAN = {
    31: 'DPI 120',
    32: 'DPI 140',
    33: 'DPI 150',
    34: 'DPI 160',
    35: 'DPI: 기본값',
    36: '서비스 재시작 필요',
    37: '디코더 모드에선 무효',
    38: 'DPI 버튼 꺼짐',
}


def dpi_lines(language):
    return dict(DPI_GERMAN if language == 'de' else DPI_KOREAN if language == 'ko' else DPI_ENGLISH)


languages = ['de', 'en-UK', 'en-US', 'es-US', 'es-ES', 'fr-FR', 'fr-CA', 'it', 'pt', 'ru']
with zipfile.ZipFile(output / 'NbtAndroidAuto_ALL_Texts.zip', 'w', zipfile.ZIP_DEFLATED) as archive:
    for language in languages:
        texts = GERMAN if language == 'de' else ENGLISH
        texts = dict(texts)
        texts.update(dpi_lines(language))   # REQ-091 B10
        body = '100000=' + language + '\n' + ''.join('%d=%s\n' % (k, v) for k, v in sorted(texts.items()))
        archive.writestr(language + '.txt', body)
with zipfile.ZipFile(output / 'NbtAndroidAuto_ALL_Images.zip', 'w'):
    pass
print('Local package resources created:', output)
