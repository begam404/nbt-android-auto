#!/usr/bin/env python3
"""Host check of the HMI page package (REQ-091 B8 and later): tests/host/run.sh runs it.

  python3 tests/host/check_hmi_resources.py

Builds the page's XML, manifest and text zips with src/idrive/make_aa_entry_resources.py into a temporary folder and
checks what the car would trip over:
  - the XML parses and every id in the file is unique (car 2026-11-24: a model with the same id as an action made
    the button do nothing, because iDrive keys actions and models in one table),
  - every reference resolves: state textModel, component model, button action, action target, focusEvent target,
    state parentId,
  - the text zips: one file per language, header "100000=<language>", every language carries the same ids, every
    text id the plugin uses exists, the brand names (1/15/16) are the same in every language, and the Korean file
    really is Korean.
Exit 0 = all checks passed, 1 = a check failed.
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import zipfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'src' / 'idrive'
checks = 0
failed = 0


def check(ok, what):
    global checks, failed
    checks += 1
    if not ok:
        failed += 1
        print('FAIL', what)


def ids_of(elements):
    return [int(e.get('id')) for e in elements if e.get('id') is not None]


def main():
    out = Path(tempfile.mkdtemp(prefix='req091-res-'))
    subprocess.run([sys.executable, str(SOURCE / 'make_aa_entry_resources.py'), str(out)], check=True,
                   stdout=subprocess.DEVNULL)
    tree = ET.parse(out / 'NbtAndroidAuto.xml')
    root = tree.getroot()

    actions = root.findall('./pluginApp/actions/hmiAction')
    models = root.findall('./pluginApp/models/*')
    states = root.findall('./pluginApp/hmiStates/hmiState')
    events = root.findall('./pluginApp/events/focusEvent')
    components = root.findall('./pluginApp/hmiStates/hmiState/components/*')

    # ---- every id unique across the whole file (the one table iDrive keys) ----
    seen = {}
    dup = []
    for group, elements in (('action', actions), ('model', models), ('state', states), ('event', events),
                            ('component', components)):
        for i in ids_of(elements):
            if i in seen:
                dup.append('%s %d (%s and %s)' % (group, i, seen[i], group))
            else:
                seen[i] = group
    check(not dup, 'ids are unique across actions/models/states/components/events: %s' % ', '.join(dup[:5]))

    model_ids = set(ids_of(models))
    action_ids = set(ids_of(actions))
    state_ids = set(ids_of(states))

    for st in states:
        sid = st.get('id')
        tm = st.get('textModel')
        if tm is not None:
            check(int(tm) in model_ids, 'state %s textModel %s exists as a model' % (sid, tm))
        parent = st.get('parentId')
        if parent is not None:
            check(int(parent) in state_ids, 'state %s parentId %s exists as a state' % (sid, parent))
    for c in components:
        m = c.get('model')
        if m is not None:
            check(int(m) in model_ids, '%s %s model %s exists' % (c.tag, c.get('id'), m))
        a = c.get('action')
        if a is not None:
            check(int(a) in action_ids, '%s %s action %s exists' % (c.tag, c.get('id'), a))
    for a in actions:
        t = a.get('target')
        if t is not None:
            check(int(t) in state_ids, 'action %s target %s exists as a state' % (a.get('id'), t))
    for e in events:
        check(int(e.get('target')) in state_ids, 'focusEvent %s target exists as a state' % e.get('id'))

    # entry name model the plugin renames at run time (REQ-091 B8)
    label = root.find('./pluginApp/models/textIdModel[@id="3"]')
    check(label is not None and int(label.get('textId')) == 1,
          'entry label model 3 exists and starts with text id 1 (combined name)')

    # ---- text zips ----
    with zipfile.ZipFile(out / 'NbtAndroidAuto_ALL_Texts.zip') as z:
        names = sorted(n for n in z.namelist() if n.endswith('.txt'))
        wants = ['de', 'en-UK', 'en-US', 'es-US', 'es-ES', 'fr-FR', 'fr-CA', 'it', 'pt', 'ru', 'ko']
        check([n[:-4] for n in names] == sorted(wants), 'one text file per language incl. ko: %s' % names)
        texts = {}
        for n in names:
            body = z.read(n).decode('utf-8')
            lines = body.split('\n')
            check(lines[0] == '100000=' + n[:-4], '%s header 100000=%s' % (n, n[:-4]))
            pairs = {}
            for line in lines[1:]:
                if '=' in line:
                    k, v = line.split('=', 1)
                    pairs[int(k)] = v
            texts[n[:-4]] = pairs
    idsets = {lang: set(t) for lang, t in texts.items()}
    first = idsets['de']
    check(all(s == first for s in idsets.values()), 'every language carries the same text ids')
    for i in sorted(first):
        check(all(i in t for t in texts.values()), 'text id %d exists in every language' % i)
    for lang, t in texts.items():
        check(t.get(1) == 'Android Auto / CarPlay', '%s: combined name (id 1)' % lang)
        check(t.get(15) == 'Android Auto', '%s: brand name Android Auto (id 15)' % lang)
        check(t.get(16) == 'Apple CarPlay', '%s: brand name Apple CarPlay (id 16)' % lang)
    check(any('\uac00' <= ch <= '\ud7a3' for ch in texts['ko'].get(2, '')), 'ko: id 2 is Korean')
    check(texts['ko'].get(2) != texts['en-UK'].get(2), 'ko: id 2 differs from English')

    # every text id the plugin switches to must exist, or the label is blank on the car
    plugin = (SOURCE / 'aa_entry_plugin.cpp').read_text(encoding='utf-8')
    used = set(int(v) for v in re.findall(r'kTxt[A-Za-z]*\s*=\s*(\d+)', plugin))
    for uid in sorted(used):
        check(all(uid in t for t in texts.values()), 'text id %d used by the plugin exists' % uid)

    if failed:
        print('HMI resources: %d checks, %d failed' % (checks, failed))
        return 1
    print('HMI resources: %d checks, 0 failed' % checks)
    return 0


if __name__ == '__main__':
    sys.exit(main())
