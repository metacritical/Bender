;;; AI-authored SBCL peer for the join-length benchmark.
(declaim (optimize (speed 3) (safety 1) (debug 0)))
(declaim (notinline pair-count pair-observe pair-sum)
         (ftype (function (boolean (signed-byte 32) (unsigned-byte 32))
                          (values (signed-byte 34) &optional))
                pair-count pair-observe pair-sum))

(defun pair-count (flag x y)
  (let ((p (if flag (vector x y) (vector y x))))
    (length p)))

(defun pair-observe (flag x y)
  (let ((p (if flag (vector x y) (vector y x))))
    (length p)
    (aref p 1)))

(defun pair-sum (flag x y)
  (let ((p (if flag (vector x y) (vector y x))))
    (+ (the (integer -2147483648 4294967295) (aref p 0)) (length p))))

(defun run-batch (n)
  (declare (type (unsigned-byte 31) n))
  (let ((checksum 0))
    (declare (type (signed-byte 64) checksum))
    (dotimes (i n checksum)
      (let ((flag (evenp i))
            (x (- i 1000))
            (y (+ (* 2 i) 3)))
        (incf checksum (+ (pair-count flag x y) (pair-observe flag x y) (pair-sum flag x y)))))))

(defun parse-count (text)
  (when (and (plusp (length text)) (every (lambda (c) (char<= #\0 c #\9)) text))
    (let ((value (parse-integer text :radix 10)))
      (when (typep value '(unsigned-byte 31))
        value))))

;;; The aggregate checksum cannot distinguish swapped arms.
(defun check-arms ()
  (assert (= 2 (pair-count t -7 11)))
  (assert (= 11 (pair-observe t -7 11)))
  (assert (= -5 (pair-sum t -7 11)))
  (assert (= 2 (pair-count nil -7 11)))
  (assert (= -7 (pair-observe nil -7 11)))
  (assert (= 13 (pair-sum nil -7 11)))
  (format t "ok~%"))

(defun main (args)
  (when (equal args '("--check"))
    (return-from main (check-arms)))
  (let ((n (and (= (length args) 1) (parse-count (first args)))))
    (unless n
      (format *error-output*
              "usage: control.lisp N (decimal integer, 0 <= N <= 2147483647) or --check~%")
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
          (format *error-output* "join-length checksum mismatch~%")
          (sb-ext:exit :code 1))
        (format t "~d,~,6f~%" checksum elapsed-ms)))))

(main (cdr sb-ext:*posix-argv*))
