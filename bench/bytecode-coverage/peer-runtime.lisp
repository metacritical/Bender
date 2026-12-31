;;; Scalar and read-only indexed operations for generated benchmark functions.
;;; AI-authored by OpenAI GPT-6.2 Astra.
(in-package :cl-user)

;; Distinguish Bender false from nil and text kinds from numeric input arrays.
(defstruct peer-text kind octets)
(defstruct peer-tuple kind items)
;; Only preselected numeric fields are supplied by the input generator.
;; AI-authored by OpenAI GPT-6.3 Astra.
(defstruct peer-record fields)

(defun peer-boolean (x) (if x :b-true :b-false))
(defun peer-truthy (x) (not (member x '(:b-nil :b-false))))

(defun peer-equal (x y)
  (cond ((and (numberp x) (numberp y)) (= x y))
        ((and (peer-text-p x) (peer-text-p y))
         (and (eq (peer-text-kind x) (peer-text-kind y))
              (equalp (peer-text-octets x) (peer-text-octets y))))
        ((and (peer-tuple-p x) (peer-tuple-p y))
         (and (eq (peer-tuple-kind x) (peer-tuple-kind y))
              (= (length (peer-tuple-items x)) (length (peer-tuple-items y)))
              (every #'peer-equal (peer-tuple-items x) (peer-tuple-items y))))
        (t (eq x y))))

(defun peer-sequence (x)
  (etypecase x
    (vector x)
    (peer-text (peer-text-octets x))
    (peer-tuple (peer-tuple-items x))))

(defun peer-get (x key strict)
  (when (peer-record-p x)
    (let ((entry (assoc key (peer-record-fields x) :test #'peer-equal)))
      (return-from peer-get (cond (entry (cdr entry))
                                  (strict (error "missing input field"))
                                  (t :b-nil)))))
  (let ((seq (peer-sequence x)))
    (cond ((and (realp key) (= key (truncate key)) (<= 0 key) (< key (length seq)))
           (let ((v (aref seq (truncate key))))
             (if (peer-text-p x) (float v 1d0) v)))
          (strict (error "invalid index"))
          (t :b-nil))))

(defun peer-i32 (x)
  (unless (and (realp x) (<= -2147483648 x 2147483647) (= x (truncate x)))
    (error "outside integral i32 domain"))
  (truncate x))

(defun peer-u32 (x)
  (unless (and (realp x) (<= 0 x 4294967295) (= x (truncate x)))
    (error "outside integral u32 domain"))
  (truncate x))

(defun peer-shl (x n)
  (let ((u (ldb (byte 32 0) (ash (peer-i32 x) (logand (peer-i32 n) 31)))))
    (float (if (logbitp 31 u) (- u (ash 1 32)) u) 1d0)))

(defun peer-shr (x n)
  (float (ash (peer-i32 x) (- (logand (peer-i32 n) 31))) 1d0))

(defun peer-ushr (x n)
  (float (ash (peer-u32 x) (- (logand (peer-i32 n) 31))) 1d0))

(defun peer-div-floor (x y)
  ;; Round the double quotient before floor; keep the sign of zero.
  (let ((q (/ x y)))
    (if (or (zerop q) (sb-ext:float-infinity-p q) (sb-ext:float-nan-p q)) q (ffloor q))))

(defun peer-mod (x y)
  (if (zerop y) x (- x (* y (peer-div-floor x y)))))

(defun peer-rem (x y)
  ;; Compute the truncating remainder exactly for finite binary64 operands.
  (let ((r (rem (rational x) (rational y))))
    (if (zerop r) (float-sign x 0d0) (float r 1d0))))

(defun peer-scalar (x)
  ;; Single-line, type-prefixed transport with exact binary64 bits.
  (typecase x
    (double-float (format nil "n:~16,'0x" (ldb (byte 64 0) (sb-kernel:double-float-bits x))))
    (peer-text (format nil "~(~a~):~{~2,'0x~}" (peer-text-kind x)
                       (coerce (peer-text-octets x) 'list)))
    (t (ecase x (:b-nil "nil") (:b-true "true") (:b-false "false")))))

(defun peer-value (x)
  (let ((budget 256))
    (labels ((walk (x depth stream)
               (when (or (minusp (decf budget)) (> depth 20)) (error "result too large"))
               (if (or (vectorp x) (peer-tuple-p x))
                   (let ((seq (peer-sequence x)))
                     (format stream "~(~a~)/~d" (if (vectorp x) :array (peer-tuple-kind x))
                             (length seq))
                     (loop for item across seq do (write-char #\, stream)
                           (walk item (1+ depth) stream)))
                   (write-string (peer-scalar x) stream))))
      (with-output-to-string (s) (walk x 0 s)))))

(defun peer-exercise (index name args)
  (multiple-value-bind (fn warnings failure) (compile name)
    (declare (ignore warnings))
    (when failure (error "compilation failed for ~a" name))
    (let ((*standard-output* (open (format nil "listing-~d.asm" index)
                                   :direction :output :if-exists :supersede)))
      (unwind-protect (disassemble fn) (close *standard-output*)))
    (loop for argv in args for i from 0 do
      (let ((value (handler-case
                       (sb-ext:with-timeout 0.25
                         (sb-int:with-float-traps-masked (:invalid :divide-by-zero :overflow :underflow)
                           (peer-value (apply fn argv))))
                     (sb-ext:timeout () "!timeout")
                     (error (e) (format nil "!~a" (type-of e))))))
        (format t "P ~d ~d ~a~%" index i value)))))
