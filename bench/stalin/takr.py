"""AI-authored generator for the native ports of Gabriel's public-domain TAKR."""
import re


TARGETS = {
    'bender-aot-native': 'ben', 'bender-loop-jit': 'ben',
    'c': 'c', 'sbcl': 'lisp',
}

DEFINITION = re.compile(
    r'\(define\s+\(tak(\d+)\s+x\s+y\s+z\)\s+'
    r'\(cond\s+\(\(not\s+\(<\s+y\s+x\)\)\s+z\)\s+'
    r'\(else\s+\(tak(\d+)\s+\(tak(\d+)\s+\(-\s+x\s+1\)\s+y\s+z\)\s+'
    r'\(tak(\d+)\s+\(-\s+y\s+1\)\s+z\s+x\)\s+'
    r'\(tak(\d+)\s+\(-\s+z\s+1\)\s+x\s+y\)\)\)\)\)\s*'
)
DRIVER = re.compile(
    r'\(do\s+\(\(i\s+0\s+\(\+\s+i\s+1\)\)\)\s+\(\(=\s+i\s+1000\)\)\s+'
    r'\(write\s+\(tak0\s+18\s+12\s+6\)\)\s+\(newline\)\)'
)


def call_graph(source):
    """Accept only the original 100 distinct function shapes and driver."""
    text = re.sub(r';[^\n]*', '', source).strip()
    edges = []
    position = 0
    for index in range(100):
        match = DEFINITION.match(text, position)
        if match is None:
            raise ValueError(f'unsupported TAKR source at function {index}')
        name, *calls = (int(number) for number in match.groups())
        if name != index or any(call >= 100 for call in calls):
            raise ValueError(f'invalid TAKR call graph at function {index}')
        edges.append(tuple(calls))
        position = match.end()
    if DRIVER.fullmatch(text[position:]) is None:
        raise ValueError('unsupported TAKR driver')
    return edges


def bender_source(edges):
    names = ' '.join(f'tak{i}' for i in range(len(edges)))
    yield f'(declare {names})'
    for i, (outer, a, b, c) in enumerate(edges):
        yield f'(defn tak{i} [x y z]'
        yield f'  (if (< y x) (tak{outer} (tak{a} (- x 1) y z) (tak{b} (- y 1) z x) (tak{c} (- z 1) x y)) z))'
    yield '(repeat 1000 (print (tak0 18 12 6)))'


def c_source(edges):
    yield '#include <stdio.h>'
    for i in range(len(edges)):
        yield f'static int tak{i}(int x, int y, int z);'
    for i, (outer, a, b, c) in enumerate(edges):
        yield f'''
static int tak{i}(int x, int y, int z)
{{
    if (y >= x)
        return z;
    int a = tak{a}(x - 1, y, z);
    int b = tak{b}(y - 1, z, x);
    int c = tak{c}(z - 1, x, y);
    return tak{outer}(a, b, c);
}}'''
    yield '''
int main(void)
{
    volatile int x = 18;
    for (int i = 0; i < 1000; ++i)
        printf("%d\\n", tak0(x, 12, 6));
    return 0;
}'''


def lisp_source(edges):
    names = ' '.join(f'tak{i}' for i in range(len(edges)))
    yield f'(declaim (ftype (function (fixnum fixnum fixnum) fixnum) {names}))'
    for i, (outer, a, b, c) in enumerate(edges):
        yield f'(defun tak{i} (x y z)'
        yield f'  (if (< y x) (tak{outer} (tak{a} (1- x) y z) (tak{b} (1- y) z x) (tak{c} (1- z) x y)) z))'
    yield '(dotimes (i 1000) (format t "~d~%" (tak0 18 12 6)))'


def stage(source, directory, arm):
    edges = call_graph(source.read_text(encoding='utf-8'))
    suffix = TARGETS[arm]
    writers = {'ben': ('#', bender_source), 'c': ('//', c_source), 'lisp': (';;', lisp_source)}
    comment, writer = writers[suffix]
    dest = directory / f'takr.{suffix}'
    authorship = f"{comment} AI-generated translation of Richard Gabriel's public-domain TAKR."
    dest.write_text('\n'.join([authorship, *writer(edges), '']), encoding='utf-8')
    return dest
