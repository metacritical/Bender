;;; AI-authored SBCL translation of bench/benchmarksgame/revcomp.ben.
;;; Entry point: zero-argument CL-USER::GAME-MAIN reads standard input.

(in-package #:cl-user)

(declaim (optimize (speed 3) (safety 3)))

(defparameter +revcomp-line-length+ 60)

(defun rc-complement (ch)
  (case (char-upcase ch)
    (#\A #\T) (#\C #\G) (#\G #\C) (#\T #\A) (#\U #\A)
    (#\M #\K) (#\R #\Y) (#\W #\W) (#\S #\S) (#\Y #\R)
    (#\K #\M) (#\V #\B) (#\H #\D) (#\D #\H) (#\B #\V)
    (#\N #\N) (otherwise ch)))

(defun rc-emit-reverse-complement (bases output)
  (let ((column 0))
    (loop for i from (1- (length bases)) downto 0 do
      (write-char (rc-complement (char bases i)) output)
      (incf column)
      (when (= column +revcomp-line-length+)
        (terpri output)
        (setf column 0)))
    (when (> column 0) (terpri output))))

(defun game-main ()
  "Read FASTA input and write reverse-complemented records to standard output."
  (let ((bases (make-string-output-stream))
        (in-sequence nil))
    (labels ((flush-bases ()
               (when in-sequence
                 (rc-emit-reverse-complement (get-output-stream-string bases)
                                              *standard-output*)
                 (setf bases (make-string-output-stream)))))
      (loop for line = (read-line *standard-input* nil nil)
            while line do
        (if (and (> (length line) 0) (char= (char line 0) #\>))
            (progn
              (flush-bases)
              (setf in-sequence t)
              (write-string line)
              (terpri))
            (when in-sequence (write-string line bases))))
      (flush-bases)))
  nil)
