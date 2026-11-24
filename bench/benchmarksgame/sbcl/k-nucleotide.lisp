;;; AI-authored SBCL translation of bench/benchmarksgame/k-nucleotide.ben.
;;; Entry point: zero-argument CL-USER::GAME-MAIN reads standard input.

(in-package #:cl-user)

(declaim (optimize (speed 3) (safety 3)))

(defun kn-read-all ()
  (with-output-to-string (out)
    (loop for ch = (read-char *standard-input* nil nil)
          while ch do (write-char ch out))))

(defun kn-extract-three (data)
  (with-input-from-string (in data)
    (let ((collecting nil)
          (bases (make-string-output-stream)))
      (loop for line = (read-line in nil nil)
            while line do
        (if (and (> (length line) 0) (char= (char line 0) #\>))
            (setf collecting
                  (and (>= (length line) 6)
                       (string= line ">THREE" :end1 6 :end2 6)))
            (when collecting
              (write-string line bases))))
      (string-upcase (get-output-stream-string bases)))))

(defun kn-count-kmers (bases width)
  (let ((counts (make-hash-table :test #'equal))
        (limit (- (length bases) width)))
    (loop for i fixnum from 0 to limit do
      (let ((key (subseq bases i (+ i width))))
        (setf (gethash key counts 0) (1+ (gethash key counts 0)))))
    counts))

(defun kn-print-frequencies (counts)
  (let ((entries nil)
        (total 0))
    (maphash (lambda (key value)
               (push (cons key value) entries)
               (incf total value))
             counts)
    (setf entries
          (sort entries
                (lambda (left right)
                  (if (= (cdr left) (cdr right))
                      (string< (car left) (car right))
                      (> (cdr left) (cdr right))))))
    (dolist (entry entries)
      (format t "~A ~,3F~%" (car entry)
              (* 100.0d0 (/ (cdr entry) total))))))

(defun kn-specific-count (bases pattern)
  (gethash pattern (kn-count-kmers bases (length pattern)) 0))

(defun game-main ()
  "Read FASTA input from standard input and print k-nucleotide results."
  (let ((bases (kn-extract-three (kn-read-all))))
    (kn-print-frequencies (kn-count-kmers bases 1))
    (terpri)
    (kn-print-frequencies (kn-count-kmers bases 2))
    (terpri)
    (dolist (pattern '("GGT" "GGTA" "GGTATT" "GGTATTTTAATT" "GGTATTTTAATTTATAGT"))
      (format t "~D~C~A~%" (kn-specific-count bases pattern) #\Tab pattern)))
  nil)
