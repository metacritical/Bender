"""AI-authored untimed SBCL LRU trace adapter for the bounded stock stream.

Load the exact pinned stock source and invoke its main directly. The separate
trace source adds observation only; neither command is the saved manifest
executable or an enrolled timing arm.
"""
from hashlib import sha256
from pathlib import Path
import shutil

from qualification_runtime import replace_once


SOURCE = Path(__file__).resolve().parent / 'sbcl/lru.cl'
SOURCE_SHA256 = '5ffda627c6426920e2f8234b0d657eef34ed42d0f0e5fbd122535a3b1b625cac'

SUPPORT = '''
;;; AI-authored per-operation observer; all reads are non-mutating.
(defvar *trace-victim* nil)

(defun trace-state (l op i seed key result)
  (declare (optimize (speed 1) (safety 3)))
  (let ((table (lru-table l))
        (seen (make-hash-table :test 'eq))
        (previous nil)
        (count 0)
        (keys nil))
    (unless (<= 0 (lru-len l) (lru-size l))
      (error "SBCL LRU trace occupancy invariant failed"))
    (loop for e = (lru-head l) then (entry-next e)
          while e do
      (unless (and (entry-p e) (< count (lru-len l))
                   (eq (entry-prev e) previous) (not (gethash e seen))
                   (<= 0 (entry-key e)) (< (entry-key e) (* 10 (lru-size l)))
                   (= (entry-value e) (entry-key e))
                   (eq (gethash (entry-key e) table) e))
        (error "SBCL LRU trace recency invariant failed"))
      (setf previous e (gethash e seen) t)
      (incf count)
      (push (entry-key e) keys))
    (unless (and (eq previous (lru-tail l)) (= count (lru-len l) (hash-table-count table)))
      (error "SBCL LRU trace list/table count invariant failed"))
    (maphash (lambda (k e)
               (unless (and (gethash e seen) (= k (entry-key e)))
                 (error "SBCL LRU trace orphan table entry")))
             table)
    (format t "~c ~d ~d ~d ~a|~{~d~^,~}~%" op i seed key (if (null result) "-" result) (nreverse keys))))

'''


def diagnostic(source):
    put = '(defun lru-put (l key value)\n'
    source = replace_once(source, put, SUPPORT + put)
    source = replace_once(source, '               (let ((old (lru-head l)))\n                 (unlink-entry l old)',
                          '               (let ((old (lru-head l)))\n'
                          '                 (unless (and (entry-p old) (null *trace-victim*))\n'
                          '                   (error "SBCL LRU trace invalid victim"))\n'
                          '                 (setf *trace-victim* (entry-key old))\n'
                          '                 (unlink-entry l old)')
    return replace_once(source,
                        '      (let ((n0 (mod s0 md)))\n'
                        '        (lru-put l n0 n0))\n'
                        '      (setf s1 (lcg s1))\n'
                        '      (if (lru-get l (mod s1 md)) (incf hit) (incf missed)))\n',
                        '      (let ((n0 (mod s0 md)))\n'
                        '        (setf *trace-victim* nil)\n'
                        '        (lru-put l n0 n0)\n'
                        '        (trace-state l #\\P i s0 n0 *trace-victim*))\n'
                        '      (setf s1 (lcg s1))\n'
                        '      (let* ((n1 (mod s1 md)) (got (lru-get l n1)))\n'
                        '        (if got (incf hit) (incf missed))\n'
                        '        (let ((value (when got\n'
                        '                       (let ((e (gethash n1 (lru-table l))))\n'
                        '                         (unless (and (entry-p e) (= (entry-value e) n1))\n'
                        '                           (error "SBCL LRU trace invalid hit"))\n'
                        '                         (entry-value e)))))\n'
                        '          (trace-state l #\\G i s1 n1 value))))\n')


def commands(work, env):
    """Stage two sources and return (stock argv, trace argv); no child runs here."""
    source = SOURCE.read_bytes()
    if sha256(source).hexdigest() != SOURCE_SHA256:
        raise ValueError('SBCL LRU review source drift')
    sbcl = shutil.which(env.get('SBCL', 'sbcl'), path=env.get('PATH', ''))
    if sbcl is None:
        raise ValueError('SBCL LRU executable not found; SBCL must name one executable')
    tool = str(Path(sbcl).resolve(strict=True))
    scratch = Path(work).resolve() / 'sbcl-trace'
    scratch.mkdir()
    result = []
    for name, data in (('stock', source), ('trace', diagnostic(source.decode('utf-8')).encode('utf-8'))):
        src = scratch / f'{name}.cl'
        src.write_bytes(data)
        result.append([tool, '--noinform', '--no-sysinit', '--no-userinit', '--disable-debugger',
                       '--non-interactive', '--eval', '(declaim (optimize (speed 3) (safety 0) (debug 0)))',
                       '--load', str(src), '--eval', '(main)', '--end-toplevel-options'])
    return tuple(result)
