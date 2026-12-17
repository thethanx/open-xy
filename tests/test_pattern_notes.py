"""The pattern_notes build capability (docs/extensions.md#patterns-from-pad-notes,
docs/abi-1.2.1.md#patterns-from-pad-notes): a Launchpad Mini MK3 pad note launches the pattern its grid
cell names and is silenced. Its registry entry and profile service, its hook site against the stock
instruction it replaces and the stub that redoes it, off unless an extension names it, and its pure part
on the host."""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

from tooling import extensions, native
from tooling.extensions import extension_at
from tooling.firmware import active_services, patch_active
from tooling.pipeline import ROOT, config, document
from test_sample_services import HOST_CXX

PLATFORM = ROOT / 'sdk/platform/opxy-1.2.1'
SITE = ('0x8d58e4b6', 'sdk_pattern_notes_note_on_hook', '81e411000ac63902',
        ['HOOK_SAVE;', 'R0 = P0;', 'CALL sdk_pattern_notes_note_on;', 'HOOK_RESULT R0;',
         'HOOK_RESTORE;', 'R1 = B [P0 + 0x11] (Z);', 'R1 = EXTRACT (R1, R7.L) (Z);', 'RTS;'])
OFF_SITE = ('0x8d58e452', 'sdk_pattern_notes_note_off_hook', 'ffe354ff',
            ['HOOK_SAVE;', 'R0 = P0;', 'CALL sdk_pattern_notes_note_off;', 'HOOK_RESULT R0;',
             'HOOK_RESTORE;', 'RTS;'])
CC_SITE = ('0x8d58ec90', 'sdk_pattern_notes_control_change_hook', 'ffe33cfd')
COM_SITE = ('0x8d52ac86', 'sdk_pattern_notes_com_frame_hook', '0e300730ffe325fe',
            ['HOOK_SAVE;', 'R0 = R7;', 'R1 = R6;', 'CALL sdk_pattern_notes_com_frame;',
             'HOOK_RESTORE;', 'RTS;'])
TURN_SITE = ('0x8c0b5c0c', 'sdk_pattern_notes_encoder_turn_hook', '00e800006805a66f',
             ['HOOK_SAVE;', 'CALL sdk_pattern_notes_encoder_turn;', 'HOOK_RESTORE;',
              'LINK 0;', '[--SP] = (R7:5);', 'SP += -0xc;', 'RTS;'])
UNITS = ('pattern_cc', 'pattern_cc_hooks', 'pattern_notes', 'pattern_notes_hooks')
CC_SITES = ('0x8d58e712', '0x8d5986c0')


class Machines(list):
    def __init__(self, *extensions_):
        super().__init__()
        self.extensions = extensions_


def settings_extension(test, capabilities):
    root = Path(tempfile.mkdtemp())
    test.addCleanup(shutil.rmtree, root)
    (root / 'extension.json').write_text(json.dumps(
        {'id': 'pattern_test', 'name': 'Pattern test',
         'description': 'Plays a pattern from a Launchpad pad note.',
         'claims': [], 'actions': [], 'capabilities': list(capabilities)}), encoding='utf-8')
    return extension_at(root)


def edits(profile, service):
    return [p for p in profile['patches'] if p.get('service') == service]


def body(hooks, symbol):
    plain = re.sub(r'/\*.*?\*/', '', hooks, flags=re.S)
    found = re.search(r'^%s:\n(.*?)^\.size' % symbol, plain, re.M | re.S)
    return None if found is None else [l.strip() for l in found[1].splitlines() if l.strip()]


class Profile(unittest.TestCase):
    def test_a_build_capability_with_its_own_service(self):
        self.assertEqual(document(ROOT / 'profiles/extensions.json')['capabilities']['pattern_notes'], {'build': True})
        self.assertIn('pattern_notes', extensions.capabilities())
        self.assertIn('pattern_notes', extensions.build_capabilities())
        self.assertNotIn('pattern_notes', extensions.adapter_capabilities())
        self.assertEqual(config()['services']['pattern_notes'], ['pattern_notes'])
        self.assertEqual({u: s for u, s in native.UNIT_SERVICES.items() if s == 'pattern_notes'},
                         dict.fromkeys(('pattern_notes', 'pattern_notes_hooks'), 'pattern_notes'))
        self.assertTrue({'pattern_notes', 'pattern_notes_hooks'} <= set(native.SDK_UNITS))
        self.assertNotIn('pattern_notes', extension_at(ROOT / 'extensions/cpu').capabilities)

    def test_the_sites_are_stock_instructions_the_hooks_redo(self):
        profile = config()
        found = {p['address']: p for p in edits(profile, 'pattern_notes')}
        self.assertEqual(len(found), 5)
        hooks = (PLATFORM / 'pattern_notes_hooks.s').read_text(encoding='utf-8')
        for (address, symbol, before, lines_expected), size in ((SITE, 8), (OFF_SITE, 4),
                                                                 (COM_SITE, 8), (TURN_SITE, 8)):
            patch = found[address]
            self.assertEqual((patch['address'], patch['kind'], patch['length'], patch['call'],
                              patch['symbol']), (address, 'hook', size, True, symbol))
            self.assertEqual(patch['before'], before)
            self.assertNotIn('symbols', patch)
            lines = body(hooks, symbol)
            self.assertIsNotNone(lines, symbol)
            self.assertEqual(lines, lines_expected)
        cc_address, cc_symbol, cc_before = CC_SITE
        cc_patch = found[cc_address]
        self.assertEqual((cc_patch['address'], cc_patch['kind'], cc_patch['length'], cc_patch['call'],
                          cc_patch['symbol'], cc_patch['before']),
                         (cc_address, 'hook', 4, True, cc_symbol, cc_before))
        self.assertNotIn('symbols', cc_patch)
        self.assertIn(cc_symbol + '(', (PLATFORM / 'pattern_notes.cpp').read_text(encoding='utf-8'))
        # App-segment sites share the pattern_cc address-to-file delta; the COM
        # screen and GUI encoder hooks have their own segment deltas.
        cc = edits(profile, 'pattern_cc')
        self.assertEqual(sorted(p['address'] for p in cc), sorted(CC_SITES))
        app = [found[address] for address in (SITE[0], OFF_SITE[0], CC_SITE[0])]
        deltas = {int(p['address'], 16) - int(p['file_offset'], 16) for p in cc + app}
        self.assertEqual(len(deltas), 1)
        self.assertEqual(int(found[COM_SITE[0]]['address'], 16) - int(found[COM_SITE[0]]['file_offset'], 16),
                         0x8d3c8da4)
        self.assertEqual(int(found[TURN_SITE[0]]['address'], 16) - int(found[TURN_SITE[0]]['file_offset'], 16),
                         0x8bfc8dc4)


class OffUnlessAsked(unittest.TestCase):
    def test_no_extension_leaves_its_sites_stock_and_links_nothing(self):
        profile = config()
        for selection in (Machines(), Machines(extension_at(ROOT / 'extensions/cpu'))):
            services = active_services(profile, native.service_users(selection))
            self.assertNotIn('pattern_notes', services)
            for profiling in (False, True):
                self.assertFalse([p for p in edits(profile, 'pattern_notes') if patch_active(p, services, profiling)])
            self.assertFalse({'pattern_notes', 'pattern_notes_hooks'} & {step for _n, _m, step in native.plan(selection)})

    def test_an_extension_naming_both_turns_on_both_services_and_units(self):
        profile = config()
        selection = Machines(settings_extension(self, ['pattern_cc', 'pattern_notes']))
        services = active_services(profile, native.service_users(selection))
        self.assertEqual(services, {'pattern_cc', 'pattern_notes'})
        for profiling in (False, True):
            active = sorted(p['address'] for p in profile['patches']
                            if p.get('service') in ('pattern_cc', 'pattern_notes') and patch_active(p, services, profiling))
            self.assertEqual(active, sorted(CC_SITES + (SITE[0], OFF_SITE[0], CC_SITE[0],
                                                          COM_SITE[0], TURN_SITE[0])))
        steps = [step for _n, _m, step in native.plan(selection)]
        self.assertEqual([s for s in steps if s in UNITS], list(UNITS))
        bare = [step for _n, _m, step in native.plan(Machines())]
        self.assertEqual([s for s in steps if s not in UNITS], bare)


class Grid(unittest.TestCase):
    @unittest.skipUnless(HOST_CXX, 'No working host C++ compiler (set OPXY_TEST_HOST_CXX)')
    def test_the_grid_mapping_and_the_refused_notes(self):
        with tempfile.TemporaryDirectory(prefix='pattern-notes-') as folder:
            binary = Path(folder) / ('pattern_notes.exe' if os.name == 'nt' else 'pattern_notes')
            hidden = dict(creationflags=subprocess.CREATE_NO_WINDOW) if os.name == 'nt' else {}
            command = [HOST_CXX, '-std=c++11', '-O2', '-Wall', '-Werror', '-I' + str(ROOT / 'sdk/include'),
                       '-I' + str(PLATFORM), str(ROOT / 'tests/fixtures/pattern_notes.cpp'), '-o', str(binary)]
            result = subprocess.run(command, capture_output=True, text=True, timeout=120, **hidden)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=60, **hidden)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertEqual(result.stdout.strip(), 'ok')


if __name__ == '__main__':
    unittest.main()
