#!/usr/bin/env python3
"""AI-authored bounded compile-only JIT feasibility probes. No VM benchmark runs.
Run from repository root: python3 docs/internals/jit-probes/probe.py
All compiler outputs live in /tmp/jit-probe; logs live beside this script.
"""
import hashlib, json, os, pathlib, re, statistics, subprocess, time
ROOT = pathlib.Path.cwd()
OUT = ROOT / 'docs/internals/jit-probes'
TMP = pathlib.Path('/tmp/jit-probe'); TMP.mkdir(exist_ok=True)
records = []
def run(argv, cwd=None, clock=False):
    start = time.perf_counter_ns()
    p = subprocess.run([str(x) for x in argv], cwd=cwd, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    row = dict(argv=[str(x) for x in argv], cwd=str(cwd or ROOT), status=p.returncode, stdout=p.stdout, stderr=p.stderr)
    if clock: row['ms'] = (time.perf_counter_ns()-start)/1e6
    records.append(row)
    (OUT/'commands.json').write_text(json.dumps(records, indent=2)+'\n')
    return row
run(['sw_vers']); run(['sysctl','-n','machdep.cpu.brand_string']); run(['clang','--version'])
run(['/opt/homebrew/bin/brew','list','--versions','tinycc','llvm'])
llvm='/opt/homebrew/opt/llvm/bin/llvm-config'
run([llvm,'--version','--libdir','--libs','orcjit','native','--system-libs'])
run(['ls','-lhL','/opt/homebrew/opt/llvm/lib/libLLVM.dylib'])
source=pathlib.Path('/tmp/aot-final-vozyfvom/mandelbrot/best/image-native/native.c')
if not source.exists(): source=OUT/'input-native.c'
c=source.read_text(); end=c.index('static Bender cfun_executor_register')
unit=c[:end]+'\nconst BenderNativeCode *jit_probe_descriptor(void) { return &nx_1_code; }\n'
(TMP/'executor.c').write_text(unit)
(OUT/'input.json').write_text(json.dumps({'source':str(source),'source_sha256':hashlib.sha256(c.encode()).hexdigest(),'executor_sha256':hashlib.sha256(unit.encode()).hexdigest(),'source_bytes':len(c),'unit_bytes':len(unit),'note':'Exact emitted prefix through sole descriptor, plus exported descriptor getter; telemetry unchanged.'},indent=2)+'\n')
summary={}
for opt in (1,2,3):
    rows=[]
    for trial in range(3):
        rows.append(run(['clang',f'-O{opt}','-std=c11','-fPIC','-dynamiclib','-undefined','dynamic_lookup','-ffp-contract=off','-Ibuild','-Isrc/include',TMP/'executor.c','-o',TMP/f'executor-O{opt}-{trial}.dylib'],clock=True))
    summary[f'clang_O{opt}']={'trials_ms':[r['ms'] for r in rows], 'median_ms':statistics.median(r['ms'] for r in rows),'statuses':[r['status'] for r in rows]}
    dylib=TMP/f'executor-O{opt}-2.dylib'
    dis=run(['otool','-tvV',dylib])
    (OUT/f'clang-O{opt}-disassembly.txt').write_text(dis['stdout'])
    counts={}; current=None
    for line in dis['stdout'].splitlines():
        if line.endswith(':'):
            current=line[:-1]; counts[current]=0
        elif re.match(r'^[0-9a-f]{16}\s+',line) and current: counts[current]+=1
    summary[f'clang_O{opt}']['static_instructions']={k:v for k,v in counts.items() if 'nx_1' in k}
run(['nm','-u',TMP/'executor-O3-2.dylib'])
# Build the existing Goose-vendored TinyCC locally; do not alter its sources.
tccsrc=ROOT/'tmp/goose/third_party/tinycc'; tcctmp=TMP/'tcc'; tcctmp.mkdir(exist_ok=True)
(tcctmp/'config.h').write_text('''#define TCC_VERSION "0.9.28rc"
#define CONFIG_TCC_PREDEFS 0
#define CONFIG_TCC_BACKTRACE 0
#define CONFIG_TCC_BCHECK 0
#define CONFIG_TCC_SYSINCLUDEPATHS "{B}/include"
#define CONFIG_TCC_CRTPREFIX "{B}"
#define CONFIG_TCC_LIBPATHS "{B}"
''')
run(['clang','-O2','-w','-DTCC_TARGET_ARM64','-DTCC_TARGET_MACHO','-DONE_SOURCE=1',f'-I{tcctmp}',f'-I{tccsrc}','-c',tccsrc/'libtcc.c','-o',tcctmp/'libtcc.o'],clock=True)
run(['clang','-O2','-w','-DTCC_TARGET_ARM64','-DTCC_TARGET_MACHO','-DONE_SOURCE=0',f'-I{tcctmp}',f'-I{tccsrc}',tccsrc/'tcc.c',tcctmp/'libtcc.o','-o',tcctmp/'tcc'],clock=True)
run([tcctmp/'tcc','-v'])
sdk=run(['xcrun','--show-sdk-path'])['stdout'].strip()
# Syntax/code generation with SDK and own headers, no linking support required.
run([tcctmp/'tcc','-B'+str(tccsrc),'-Ibuild','-Isrc/include','-isysroot',sdk,'-c',TMP/'executor.c','-o',TMP/'executor-tcc.o'],clock=True)
(OUT/'summary.json').write_text(json.dumps(summary,indent=2)+'\n')
print(json.dumps(summary,indent=2))
