;;; AI-authored SBCL peer for the pair-count benchmark.
(declaim (optimize (speed 3) (safety 1) (debug 0)))
(declaim (notinline pair-count pair-observe pair-sum)
         (ftype (function ((signed-byte 32) (unsigned-byte 32))
                          (values (signed-byte 33) &optional))
                pair-count pair-observe pair-sum))

(defun pair-count (x y)
  (let ((tuple (vector x y)))
    (length tuple)))

(defun pair-observe (x y)
  (let ((tuple (vector x y)))
    (length tuple)
    (aref tuple 1)))

(defun pair-sum (x y)
  (let ((tuple (vector x y)))
    (+ (the (signed-byte 32) (aref tuple 0)) (length tuple))))

(defun run-batch (n)
  (declare (type (unsigned-byte 31) n))
  (let ((checksum 0))
    (declare (type (signed-byte 64) checksum))
    (dotimes (i n checksum)
      (let ((x (- i 1000))
            (y (+ (* 2 i) 3)))
        (incf checksum (+ (pair-count x y) (pair-observe x y) (pair-sum x y)))))))

(defun parse-count (text)
  (when (and (plusp (length text)) (every (lambda (c) (char<= #\0 c #\9)) text))
    (let ((value (parse-integer text :radix 10)))
      (when (typep value '(unsigned-byte 31))
        value))))

(defun main (args)
  (let ((n (and (= (length args) 1) (parse-count (first args)))))
    (unless n
      (format *error-output* "usage: control.lisp N (decimal integer, 0 <= N <= 2147483647)~%")
      (sb-ext:exit :code 1))
    ;; Each iteration contributes 3*i - 993.
    (let* ((expected (- (* 3 (truncate (* n (1- n)) 2)) (* 993 n)))
           (warm (run-batch n)))
      (sb-ext:gc :full t)
      (let* ((start (get-internal-real-time))
             (checksum (run-batch n))
             (end (get-internal-real-time))
             (elapsed-ms (* (- end start) (/ 1000d0 internal-time-units-per-second))))
        (unless (= warm checksum expected)
          (format *error-output* "pair-count checksum mismatch~%")
          (sb-ext:exit :code 1))
        (format t "~d,~,6f~%" checksum elapsed-ms)))))

(main (cdr sb-ext:*posix-argv*))
