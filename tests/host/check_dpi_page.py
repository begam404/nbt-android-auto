#!/usr/bin/env python3
"""Host check of the dpi button's page part (REQ-091 B10): tests/host/run.sh runs it.

  python3 tests/host/check_dpi_page.py

Builds the page package into a temporary folder and checks the parts the button needs on the car:
  - the XML has page 31, a button on page 10 whose action leads there, and the two models the plugin updates,
  - every id is unique across actions, models, states, components and events, and every state/model/action/target
    reference resolves (car 2026-11-24: iDrive keys actions and models in one table),
  - the text zips carry the button's ids 31..38 in every language, with 31..34 the four values.
Exit 0 = all checks passed, 1 = a check failed.
"""
from pathlib import Path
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


def main():
    out = Path(tempfile.mkdtemp(prefix='req091-dpi-'))
    subprocess.run([sys.executable, str(SOURCE / 'make_aa_entry_resources.py'), str(out)], check=True,
                   stdout=subprocess.DEVNULL)
    root = ET.parse(out / 'NbtAndroidAuto.xml').getroot()

    actions = root.findall('./pluginApp/actions/hmiAction')
    models = root.findall('./pluginApp/models/*')
    states = root.findall('./pluginApp/hmiStates/hmiState')
    events = root.findall('./pluginApp/events/focusEvent')
    components = root.findall('./pluginApp/hmiStates/hmiState/components/*')

    seen = {}
    dup = []
    for group, elements in (('action', actions), ('model', models), ('state', states), ('event', events),
                            ('component', components)):
        for e in elements:
            i = e.get('id')
            if i is None:
                continue
            i = int(i)
            if i in seen:
                dup.append('%s %d (%s and %s)' % (group, i, seen[i], group))
            else:
                seen[i] = group
    check(not dup, 'ids unique across the file: %s' % ', '.join(dup[:5]))

    model_ids = set(int(e.get('id')) for e in models)
    action_ids = set(int(e.get('id')) for e in actions)
    state_ids = set(int(e.get('id')) for e in states)

    for st in states:
        tm = st.get('textModel')
        if tm is not None:
            check(int(tm) in model_ids, 'state %s textModel %s exists' % (st.get('id'), tm))
        p = st.get('parentId')
        if p is not None:
            check(int(p) in state_ids, 'state %s parentId %s exists' % (st.get('id'), p))
    for c in components:
        if c.get('model') is not None:
            check(int(c.get('model')) in model_ids, '%s %s model exists' % (c.tag, c.get('id')))
        if c.get('action') is not None:
            check(int(c.get('action')) in action_ids, '%s %s action exists' % (c.tag, c.get('id')))
    for a in actions:
        check(int(a.get('target')) in state_ids, 'action %s target %s exists' % (a.get('id'), a.get('target')))
    for e in events:
        check(int(e.get('target')) in state_ids, 'focusEvent %s target exists' % e.get('id'))

    # the button: page 10 -> action 27 -> page 31, model 71 as its text, model 72 on page 31
    check(31 in state_ids, 'page 31 exists')
    page10 = root.find('./pluginApp/hmiStates/hmiState[@id="10"]')
    button = page10.find('./components/button[@action="27"]') if page10 is not None else None
    check(button is not None and int(button.get('model')) == 71, 'page 10 has the dpi button (action 27, model 71)')
    act = root.find('./pluginApp/actions/hmiAction[@id="27"]')
    check(act is not None and int(act.get('target')) == 31, 'action 27 leads to page 31')
    check(71 in model_ids and 72 in model_ids, 'the two dpi models exist')

    with zipfile.ZipFile(out / 'NbtAndroidAuto_ALL_Texts.zip') as z:
        for name in z.namelist():
            if not name.endswith('.txt'):
                continue
            body = z.read(name).decode('utf-8')
            pairs = {}
            for line in body.split('\n')[1:]:
                if '=' in line:
                    k, v = line.split('=', 1)
                    pairs[int(k)] = v
            for i in range(31, 39):
                check(i in pairs and pairs[i] != '', '%s: text id %d exists' % (name, i))
            check(pairs.get(31) == 'DPI 120' and pairs.get(34) == 'DPI 160',
                  '%s: the four values are 120..160' % name)

    plugin = (SOURCE / 'aa_entry_plugin.cpp').read_text(encoding='utf-8')
    for needle in ('kDpiState=31', 'kModelDpi=71', 'kModelDpiNote=72', 'vid.dpi', 'mode.dpi', 'dpi-button.off'):
        check(needle in plugin, 'the plugin uses %s' % needle)

    if failed:
        print('DPI page: %d checks, %d failed' % (checks, failed))
        return 1
    print('DPI page: %d checks, 0 failed' % checks)
    return 0


if __name__ == '__main__':
    sys.exit(main())
