;;;; AI-authored matched scalar weighted-reduction driver for SBCL 2.6.10.
;;;; Definitions only: COMPILE-FILE once to a private FASL before any trial.
;;;; Example runner (no compilation in the measured child):
;;;; SBCL_WEIGHTED_N=1000000 SBCL_WEIGHTED_SCALE=0.25 \
;;;; SBCL_WEIGHTED_REPETITIONS=100 /opt/homebrew/bin/sbcl --noinform \
;;;;   --no-sysinit --no-userinit --non-interactive --load /tmp/.../weighted.fasl \
;;;;   --eval '(bench-weighted-sbcl:main)'
;;;; Optional SBCL_WEIGHTED_DISASSEMBLE names a NEW output file. It is written
;;;; before the inner timer, but is still process work: leave unset in trials.
;;;; No global unsafe/fast-math policy or integer induction variable is used.

(defpackage #:bench-weighted-sbcl
  (:use #:cl)
  (:export #:weighted-kernel #:main))
(in-package #:bench-weighted-sbcl)

;; The named non-inline boundary prevents the caller from specializing away
;; runtime inputs. Safety 3 retains argument checks; local DOUBLE-FLOAT types
;; allow unboxed arithmetic without relaxing IEEE arithmetic semantics.
(declaim (notinline weighted-kernel))
(defun weighted-kernel (n scale)
  (declare (optimize (speed 3) (safety 3))
           (type double-float n scale))
  (let ((total 0.0d0)
        (i 0.0d0))
    (declare (type double-float total i))
    (loop while (< i n)
          do (let ((product (* i scale)))
               (declare (type double-float product))
               (setf total (+ total product)))
             (setf i (+ i 1.0d0)))
    total))

(defun required-environment (name)
  (or (sb-ext:posix-getenv name)
      (error "Required runtime environment variable ~a is unset" name)))

(defun runtime-double (name)
  ;; Numeric reader only; decimal input defaults to DOUBLE-FLOAT, not SINGLE.
  (let* ((*read-eval* nil)
         (*read-default-float-format* 'double-float)
         (text (required-environment name)))
    (multiple-value-bind (value end) (read-from-string text nil nil)
      (unless (and (realp value)
                   (every (lambda (ch) (find ch '(#\Space #\Tab #\Newline #\Return)))
                          (subseq text end)))
        (error "~a must contain exactly one real number" name))
      (let ((number (coerce value 'double-float)))
        (when (or (sb-ext:float-nan-p number) (sb-ext:float-infinity-p number))
          (error "~a must be finite for the measurement driver" name))
        number))))

(defun main ()
  (declare (optimize (speed 3) (safety 3)))
  (let* ((n (runtime-double "SBCL_WEIGHTED_N"))
         (scale (runtime-double "SBCL_WEIGHTED_SCALE"))
         (repetitions (parse-integer
                       (required-environment "SBCL_WEIGHTED_REPETITIONS")))
         (disassembly (sb-ext:posix-getenv "SBCL_WEIGHTED_DISASSEMBLE"))
         (checksum 0.0d0))
    (declare (type double-float n scale checksum))
    (unless (and (>= n 0.0d0) (plusp repetitions))
      (error "Require nonnegative n and positive repetitions"))
    (when disassembly
      (with-open-file (stream disassembly :direction :output
                              :if-exists :error :if-does-not-exist :create)
        (disassemble #'weighted-kernel :stream stream)))
    ;; Bender does not signal on these FP conditions. Mask only these traps,
    ;; dynamically, rather than selecting a global unsafe arithmetic policy.
    ;; Nonfinite kernel tests can use this same dynamic wrapper; MAIN deliberately
    ;; accepts finite inputs only. Underflow/inexact defaults are unchanged.
    (sb-int:with-float-traps-masked (:invalid :overflow :divide-by-zero)
      (let ((start (get-internal-real-time)))
        (dotimes (r repetitions)
          (declare (ignorable r))
          (let ((result (weighted-kernel n scale)))
            (declare (type double-float result))
            (setf checksum (+ checksum result))))
        (let* ((elapsed-ticks (- (get-internal-real-time) start))
               (elapsed-ns (floor (* elapsed-ticks 1000000000)
                                  internal-time-units-per-second))
               (bits (ldb (byte 64 0) (sb-kernel:double-float-bits checksum))))
          ;; This is a post-timing exact-output gate, NOT a replacement of the
          ;; recurrence by a closed form. Other finite inputs remain available.
          (when (and (= n 1000000.0d0) (= scale 0.25d0) (= repetitions 100))
            (unless (= bits #x42a6bcc2a117c000)
              (error "Weighted checksum mismatch: ~16,'0x" bits)))
          ;; SBCL 2.6.10 here exposes 1,000,000 ticks/s: elapsed_ns is a unit
          ;; conversion with microsecond resolution, NOT a nanosecond clock.
          (format t "{\"mode\":\"sbcl\",\"n\":~,1f,\"repetitions\":~d,\"elapsed_ns\":~d,\"checksum_bits\":\"~(~16,'0x~)\",\"clock\":\"get-internal-real-time\",\"internal_time_units_per_second\":~d}~%"
                  n repetitions elapsed-ns bits internal-time-units-per-second))))))
