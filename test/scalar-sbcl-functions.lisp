;;;; AI-authored matched full-source scalar functions and SBCL runner.
;;;; User-directed protocol: definitions only; COMPILE-FILE outside all trials.
;;;; Load the FASL, then call (scalar-sbcl:main). Runtime environment:
;;;; CASE=branch-weighted|branch-extra|branch-copy|branch-root N=100000
;;;; SCALE=0.25 REPS=20; PREFLIGHT_ONLY=1 reports one full call without a clock.
;;;; Kernel induction variables and arithmetic are DOUBLE-FLOAT, not integers.
;;;; No global unsafe policy, return FTYPE, fast-math, or forced machine shape.

(defpackage #:scalar-sbcl
  (:use #:cl)
  (:export #:branch-weighted #:branch-extra #:branch-copy #:branch-root #:main))
(in-package #:scalar-sbcl)

(declaim (notinline branch-weighted branch-extra branch-copy branch-root))

(defun branch-weighted (n scale)
  (declare (optimize (speed 3) (safety 3))
           (type double-float n scale))
  (let ((total 0.0d0) (i 0.0d0))
    (declare (type double-float total i))
    (loop while (< i n)
          do (if (< i 3.0d0)
                 (setf total (+ total (* i scale)))
                 (setf total (- total (* i scale))))
             (setf i (+ i 1.0d0)))
    total))

(defun branch-extra (n scale)
  (declare (optimize (speed 3) (safety 3))
           (type double-float n scale))
  (let ((extra 0.0d0) (i 0.0d0) (total 0.0d0))
    (declare (type double-float extra i total))
    (loop while (< i n)
          do (if (< i 3.0d0)
                 (progn (setf total (+ total (* i scale)))
                        (setf extra (+ extra i)))
                 (progn (setf total (- total (* i scale)))
                        (setf extra (- extra i))))
             (setf i (+ i 1.0d0)))
    (+ total extra)))

(defun branch-copy (n scale cutoff)
  (declare (optimize (speed 3) (safety 3))
           (type double-float n scale cutoff))
  (let ((copied scale) (total 0.0d0) (i 0.0d0))
    (declare (type double-float copied total i))
    (loop while (< i n)
          do (let* ((product (* i copied)) (forwarded product))
               (declare (type double-float product forwarded))
               (if (< i cutoff)
                   (setf total (+ total forwarded))
                   (setf total (- total forwarded))))
             (setf copied scale)
             (setf i (+ i 1.0d0)))
    total))

(defun branch-root (n scale root)
  (declare (optimize (speed 3) (safety 3))
           (type double-float n scale))
  ;; ROOT and CARRY are intentionally untyped: negative N returns the original
  ;; opaque object. A numeric return declaration would change the contract.
  (let ((carry root) (i 0.0d0) (total 0.0d0))
    (declare (type double-float i total))
    (loop while (< i n)
          do (if (< i 3.0d0)
                 (progn (setf carry (* i scale))
                        (setf total (+ total i)))
                 (setf total (- total i)))
             (setf i (+ i 1.0d0)))
    (if (< n 0.0d0) carry total)))

(defun required-environment (name)
  (or (sb-ext:posix-getenv name)
      (error "Required runtime environment variable ~a is unset" name)))

(defun runtime-double (name)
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
          (error "~a must be finite" name))
        number))))

(defun select-function (name)
  ;; The selected function object is runtime data, never an inline kernel body.
  (cond ((string= name "branch-weighted") (values #'branch-weighted nil))
        ((string= name "branch-extra") (values #'branch-extra nil))
        ((string= name "branch-copy") (values #'branch-copy t))
        ((string= name "branch-root") (values #'branch-root t))
        (t (error "Unknown CASE ~s" name))))

(defun call-selected (fn three-arguments-p n scale third)
  (declare (optimize (speed 3) (safety 3)))
  (if three-arguments-p
      (funcall fn n scale third)
      (funcall fn n scale)))

(defun checked-result-bits (result)
  (declare (optimize (speed 3) (safety 3)))
  (unless (and (typep result 'double-float)
               (not (sb-ext:float-nan-p result))
               (not (sb-ext:float-infinity-p result)))
    (error "Kernel returned a nonfinite or non-double result: ~s" result))
  (ldb (byte 64 0) (sb-kernel:double-float-bits result)))

(defun analytic-result (case-name n)
  ;; Only MAIN's bounded integer-N, SCALE=1/4 domain uses this exact oracle.
  ;; Every source intermediate is exactly representable in that domain.
  (let* ((count (truncate n))
         (prefix (min count (if (string= case-name "branch-copy") 2 3)))
         (signed-sum (- (* prefix (1- prefix)) (/ (* count (1- count)) 2))))
    (coerce (cond ((string= case-name "branch-root") signed-sum)
                  ((string= case-name "branch-extra") (* signed-sum 5/4))
                  (t (* signed-sum 1/4)))
            'double-float)))

(defun repeated-checksum (result repetitions)
  ;; Arithmetic only: no kernel calls, clocks, or algebraic multiplication.
  ;; This loop is outside the timed region, including PREFLIGHT_ONLY mode.
  (declare (optimize (speed 3) (safety 3))
           (type double-float result))
  (let ((checksum 0.0d0))
    (declare (type double-float checksum))
    (dotimes (r repetitions checksum)
      (declare (ignorable r))
      (setf checksum (+ checksum result)))))

(defun report-result (case-name n scale repetitions result-bits checksum-bits
                      elapsed-ns preflight-only)
  (format t "{\"mode\":\"sbcl\",\"case\":\"~a\",\"n\":~,1f,\"scale\":~,17f,\"repetitions\":~d,\"result_bits\":\"~(~16,'0x~)\",\"checksum_bits\":\"~(~16,'0x~)\",\"elapsed_ns\":~a,\"preflight_only\":~a,\"clock\":\"get-internal-real-time\",\"internal_time_units_per_second\":~d,\"fp_rounding_mode\":\"nearest\",\"fp_traps_masked\":[\"invalid\",\"overflow\",\"divide-by-zero\"],\"fp_effective_traps\":[],\"fp_fast_mode\":false,\"fp_policy\":\"finite-binary64\",\"actual_calls\":~d,\"preflight_calls\":1,\"timed_calls\":~d,\"third_arg\":\"~a\",\"cutoff_bits\":~a,\"root_mode\":~a}~%"
          case-name n scale repetitions result-bits checksum-bits
          (if elapsed-ns elapsed-ns "null")
          (if preflight-only "true" "false") internal-time-units-per-second
          (if preflight-only 1 (1+ repetitions))
          (if preflight-only 0 repetitions)
          (cond ((string= case-name "branch-copy") "cutoff")
                ((string= case-name "branch-root") "opaque")
                (t "none"))
          (if (string= case-name "branch-copy") "\"4000000000000000\"" "null")
          (if (string= case-name "branch-root") "\"opaque\"" "null")))

(defun main ()
  (declare (optimize (speed 3) (safety 3)))
  (let* ((case-name (required-environment "CASE"))
         (n (runtime-double "N"))
         (scale (runtime-double "SCALE"))
         (repetitions (parse-integer (required-environment "REPS")))
         (preflight-only (equal (sb-ext:posix-getenv "PREFLIGHT_ONLY") "1"))
         ;; A fresh opaque, nonnumeric input is allocated before any clock.
         (third (if (string= case-name "branch-copy") 2.0d0
                    (list :opaque-root :keep)))
         (checksum 0.0d0))
    (declare (type double-float n scale checksum))
    (unless (and (<= 1.0d0 n 1000000.0d0) (= n (truncate n))
                 (= scale 0.25d0) (plusp repetitions))
      (error "Require integer 1 <= N <= 1000000, SCALE=0.25, positive REPS"))
    (multiple-value-bind (fn three-arguments-p) (select-function case-name)
      ;; Default SBCL 2.6.10 traps are invalid/overflow/divide-by-zero. Mask
      ;; these dynamically, retaining nearest rounding and non-fast defaults.
      ;; The scope covers both preflight and actual repeated full calls.
      (sb-int:with-float-traps-masked (:invalid :overflow :divide-by-zero)
        (let ((modes (sb-int:get-floating-point-modes)))
          (unless (and (eq (getf modes :rounding-mode) :nearest)
                       (null (getf modes :traps))
                       (null (getf modes :fast-mode)))
            (error "Unexpected effective FP modes: ~s" modes)))
        (let* ((expected (analytic-result case-name n))
               (expected-bits (checked-result-bits expected))
               (expected-checksum (repeated-checksum expected repetitions))
               (expected-checksum-bits (checked-result-bits expected-checksum))
               ;; Exactly one excluded full-call preflight per child.
               (preflight (call-selected fn three-arguments-p n scale third))
               (preflight-bits (checked-result-bits preflight)))
          (unless (= preflight-bits expected-bits)
            (error "Preflight result bits differ from the exact source oracle"))
          ;; This branch cannot read a clock or enter the function-call loop.
          (when preflight-only
            (report-result case-name n scale repetitions preflight-bits
                           expected-checksum-bits nil t)
            (return-from main nil))
          (let ((start (get-internal-real-time)))
            (dotimes (r repetitions)
              (declare (ignorable r))
              (let* ((result (call-selected fn three-arguments-p n scale third))
                     (bits (checked-result-bits result)))
                (unless (= bits preflight-bits)
                  (error "Repeated full-call result bits changed"))
                (setf checksum (+ checksum (the double-float result)))))
            (let* ((ticks (- (get-internal-real-time) start))
                   (elapsed-ns (floor (* ticks 1000000000)
                                      internal-time-units-per-second))
                   (checksum-bits (checked-result-bits checksum)))
              (unless (= checksum-bits expected-checksum-bits)
                (error "Repeated checksum bits differ from the source oracle"))
              ;; Unit conversion only: clock resolution is explicitly reported.
              (report-result case-name n scale repetitions preflight-bits
                             checksum-bits elapsed-ns nil))))))))
