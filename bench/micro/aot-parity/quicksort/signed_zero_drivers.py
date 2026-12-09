"""AI-authored I/O wrappers around the tracked warm quicksort kernels."""
from pathlib import Path
import shutil

from qualification_runtime import ROOT, run

UPSTREAM = ROOT / 'bench/micro/upstream'
KERNELS = {
    'ben': ('bender/perf.ben','(defn qsort!','\n\n(defn sortperf'),
    'c': ('c/perf.c','void quicksort(','\n\ndouble pisum'),
    'rs': ('rust/src/main.rs','fn quicksort(','\n\nfn printfd'),
    'jl': ('julia/perf.jl','function qsort!','\n\nsortperf'),
    'lisp': ('sbcl/perf.lisp','(defun qsort!','\n\n(defun sortperf'),
}
DRIVERS = {
    'ben': ('', r'''
(def p ((dyn :args) 1))
(def a @[])
(each x (string/split "\n" (slurp p))
  (unless (= x "") (array/push a (if (= x "-0") -0.0 (scan-number x)))))
(qsort! a 0 (- (length a) 1))
(each v a (print (string/format "%.0f" v)))
(os/exit 0)
'''),
    'c': ('#include <stdio.h>\n#include <stdlib.h>\n', r'''
int main(int argc, char **argv) {
    if (argc != 2) return 1;
    FILE *f = fopen(argv[1], "r");
    if (!f) return 2;
    double a[5000];
    int n = 0;
    while (n < 5000 && fscanf(f, "%lf", &a[n]) == 1) ++n;
    if (n == 0 || ferror(f) || fclose(f)) return 3;
    quicksort(a, 0, n - 1);
    for (int i = 0; i < n; ++i) printf("%.0f\n", a[i]);
    return ferror(stdout) ? 4 : 0;
}
'''),
    'rs': ('', r'''
fn main() {
    let path = std::env::args().nth(1).unwrap();
    let mut a: Vec<f64> = std::fs::read_to_string(path).unwrap()
        .lines().map(|x| x.parse().unwrap()).collect();
    quicksort(&mut a, 0);
    for x in a { println!("{:.0}", x); }
}
'''),
    'jl': ('', r'''
a = parse.(Float64, readlines(only(ARGS)))
qsort!(a, 1, length(a))
foreach(x -> println(iszero(x) ? (signbit(x) ? "-0" : "0") : string(Int(x))), a)
'''),
    'lisp': ('(declaim (optimize (speed 3) (safety 0) (debug 0) (space 0)))\n', r'''
(with-open-file (f (second sb-ext:*posix-argv*))
  (let* ((xs (loop for s = (read-line f nil) while s
                   collect (if (string= s "-0") -0.0d0 (coerce (parse-integer s) 'double-float))))
         (a (make-array (length xs) :element-type 'double-float :initial-contents xs)))
    (qsort! a 0 (1- (length a)))
    (loop for x across a do
      (if (and (zerop x) (minusp (float-sign x)))
        (format t "-0~%") (format t "~D~%" (truncate x))))))
'''),
}


def driver(kind):
    file, before, after = KERNELS[kind]
    text = (UPSTREAM/file).read_text(encoding='utf-8')
    if text.count(before) != 1 or text.count(after) != 1:
        raise ValueError(f'{file}: stock extraction anchors changed')
    start = text.index(before)
    end = text.index(after, start+len(before))
    header, tail = DRIVERS[kind]
    return header + text[start:end] + '\n' + tail


def comparators(work, env):
    candidates = {'C':env.get('CC','cc'), 'Rust':env.get('RUSTC','rustc'),
                  'Julia':env.get('JULIA','julia'), 'SBCL':env.get('SBCL','sbcl')}
    found = {key:shutil.which(val,path=env.get('PATH')) for key,val in candidates.items()}
    missing = [f'{name} ({candidates[name]})' for name,val in found.items() if not val]
    if missing:
        raise ValueError('requested cross-language sort checks need: '+', '.join(missing))
    tools = {k:Path(v).absolute() for k,v in found.items()}
    files = {}
    for kind in ('c','rs','jl','lisp'):
        f = work/f'quicksort.{kind}'
        f.write_text(driver(kind),encoding='utf-8')
        files[kind] = f
    c, rust = work/'sort-c', work/'sort-rust'
    for name, command, binary in (
        ('C',[tools['C'],'-std=c99','-O2','-fno-fast-math',files['c'],'-o',c],c),
        ('Rust',[tools['Rust'],'-C','opt-level=3',files['rs'],'-o',rust],rust),
    ):
        result = run(command,work,env,timeout=120)
        if result.returncode or not binary.is_file():
            raise ValueError(f'{name} stock kernel build failed: {result.stderr[-1200:]!r}')
    (work/'julia-depot').mkdir()
    env['JULIA_DEPOT_PATH'] = str(work/'julia-depot')
    env['JULIA_LOAD_PATH'] = '@stdlib'
    return {
        'C':[c], 'Rust':[rust],
        'Julia':[tools['Julia'],'--startup-file=no','-t','1',files['jl']],
        'SBCL':[tools['SBCL'],'--noinform','--no-sysinit','--no-userinit','--script',files['lisp']],
    }
