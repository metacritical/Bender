"""AI-authored inventory of workloads and execution modes for `make bench`."""
import importlib.util
import json
from pathlib import Path
import sys


ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'bench/micro/panel'))
import analyze
import langs
import ruby_native
from stalin import suite as stalin


def load_module(name, relative):
    spec = importlib.util.spec_from_file_location(name, ROOT / relative)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


EXT = load_module('full_extended', 'bench/micro/extended/suite.py')
GAME = load_module('full_game', 'bench/benchmarksgame/compare-languages.py')
MANIFEST = json.loads((Path(EXT.EXT) / 'manifest.json').read_text())
SUITES = {
    'eight-row': tuple(analyze.ROWS),
    'extended': tuple(MANIFEST['benchmarks']),
    'game': tuple(GAME.t.CASES),
    'ruby-native': tuple(ruby_native.CASES),
    'stalin': stalin.CASES,
}

# One column per execution mode. Aliases reconcile historical runner names.
ARM_LABELS = {
    'bender-aot-native': 'Bender native AOT', 'bender-loop-jit': 'Bender loop JIT',
    'c': 'C (Clang)', 'rust': 'Rust', 'julia': 'Julia', 'sbcl': 'Common Lisp (SBCL)',
    'go': 'Go', 'zig': 'Zig', 'swift': 'Swift', 'java': 'Java', 'fortran': 'Fortran',
    'node': 'JavaScript (Node.js)', 'bun': 'JavaScript (Bun)', 'deno': 'JavaScript (Deno)',
    'python': 'Python', 'lua': 'Lua', 'luajit': 'LuaJIT',
    'haxe': 'Haxe (HashLink/C)', 'haxe-jit': 'Haxe (HashLink JIT)',
    'cruby': 'CRuby', 'cruby-yjit': 'CRuby + YJIT', 'natalie': 'Natalie AOT',
    'clojurenative': 'ClojureNative', 'chez': 'Chez Scheme', 'stalin': 'Stalin Scheme',
}
PANEL_NAMES = {'node': 'javascript', 'haxe-jit': 'haxe'}
GAME_NAMES = {'bender-aot-native': 'bender-native', 'sbcl': 'sbcl-best',
              'cruby': 'ruby', 'cruby-yjit': 'ruby-yjit'}
EXT_ENTRIES = MANIFEST['entries'] + list(EXT.peer_entries(MANIFEST, ROOT)) + list(EXT.js_peer_entries(MANIFEST))
EXT_PORTS = {(entry['benchmark'], EXT.label(entry['lang'])): entry['id'] for entry in EXT_ENTRIES
             if not entry.get('disabled') and entry.get('single_thread', True)}


def panel_name(arm):
    return PANEL_NAMES.get(arm, arm)


def game_name(arm):
    return GAME_NAMES.get(arm, arm)


def extended_id(case, arm):
    if arm.startswith('bender-'):
        return f'{case}/{arm}' if (case, 'bender') in EXT_PORTS else None
    return EXT_PORTS.get((case, arm if arm == 'haxe-jit' else panel_name(arm)))


def game_port(case, arm):
    name = game_name(arm)
    ports = GAME.HERE / 'ports'
    if name in GAME.INTERP:
        folder, ext = GAME.INTERP[name]
        return (ports / folder / f'{case}.{ext}').is_file()
    if name.startswith('bender-'):
        return (GAME.HERE / f'{case}.ben').is_file()
    if name in ('c', 'rust', 'julia', 'natalie'):
        folder, ext = {'c': ('c', 'c'), 'rust': ('rust', 'rs'), 'julia': ('julia', 'jl'),
                       'natalie': ('ruby', 'rb')}[name]
        return (ports / folder / f'{case}.{ext}').is_file()
    if name == 'sbcl-best':
        return (GAME.HERE / name / f'{case}.lisp').is_file()
    return False


def available(suite, case, arm):
    name = panel_name(arm)
    if suite == 'eight-row':
        return arm != 'haxe-jit' and (name in ruby_native.PEERS
                                      or (name in langs.BUILDERS and name not in langs.EXTENDED_ONLY))
    if suite == 'extended':
        return extended_id(case, arm) is not None
    if suite == 'game':
        return game_port(case, arm)
    if suite == 'ruby-native':
        return name in (*ruby_native.BENDER_MODES, *ruby_native.PEERS, *ruby_native.OTHER_PEERS)
    return stalin.has_port(case, arm)


def inventory(arms, suites):
    return [{'suite': suite, 'workload': case, 'arm': arm,
             'port': available(suite, case, arm)}
            for suite in suites for case in SUITES[suite] for arm in arms]
