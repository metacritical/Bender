;;; Common-input smoke driver. The runner inserts the reviewed stock Lisp
;;; definitions before their callers. AI-authored by OpenAI GPT-6.2 Astra.
(declaim (optimize (speed 3) (safety 0) (debug 0) (space 0)))
;; @STOCK-MATRIX

(defun round-trip (n)
  (let* (
;; @STOCK-HEX
    (unless (= m n) (error "hex round trip failed"))
    (format t "hex ~A ~D~%" s m)))

(defun numbers (path)
  (with-open-file (in path :direction :input)
    (loop for line = (read-line in nil nil) while line collect (parse-integer line))))

(defun matrices (path n)
  (let* ((xs (numbers path)) (k (* n n)) (count (floor (length xs) k))
         (blocks (make-array count)))
    (assert (zerop (mod (length xs) k)))
    (dotimes (j count blocks)
      (let ((block (make-dvec k)))
        (dotimes (i k) (setf (aref block i) (/ (pop xs) 8d0)))
        (setf (aref blocks j) block)))))

(defun main ()
  (dolist (n (numbers "hex.txt")) (round-trip n))
  (let* ((n (first (numbers "dimension.txt")))
         (blocks (matrices "blocks.txt" 5))
         (a (aref (matrices "left.txt" n) 0)) (b (aref (matrices "right.txt" n) 0)))
    (multiple-value-bind (r1 r2 v w) (randmatstat (/ (length blocks) 4) blocks)
      (dotimes (i (length v)) (format t "trace ~S ~S~%" (aref v i) (aref w i)))
      (format t "ratios ~S ~S~%" r1 r2))
    (loop for x across (matmul! (make-dvec (* n n)) a b n) do (format t "product ~S~%" x))))
