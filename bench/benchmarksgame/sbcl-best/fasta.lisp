;;; AI-authored best arm: bounded fixnum random generator.
;;;; AI-authored SBCL translation of bench/benchmarksgame/fasta.ben.
;;;; Definitions only: callers invoke CL-USER::GAME-MAIN with an integer N.

(in-package #:cl-user)

(declaim (optimize (speed 3) (safety 1) (debug 0)))

(defconstant +fasta-line-length+ 60)
(defconstant +fasta-im+ 139968)
(defconstant +fasta-ia+ 3877)
(defconstant +fasta-ic+ 29573)
(defconstant +fasta-alu+
  "GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCTGAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAAATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCGCTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGACAGAGCGAGACTCCGTCTCAAAAA")
;; The ALU literal above must match the source exactly; it has 287 bases.

(defun fasta-cumulative (probabilities)
  (declare (type (simple-array double-float (*)) probabilities))
  (let* ((n (length probabilities))
         (result (make-array n :element-type 'double-float))
         (sum 0.0d0))
    (declare (type fixnum n) (type double-float sum))
    (dotimes (i n result)
      (incf sum (aref probabilities i))
      (setf (aref result i) sum))))

(defparameter +fasta-iub-cumulative+
  (fasta-cumulative (make-array 15 :element-type 'double-float
                                   :initial-contents
                                   '(0.27d0 0.12d0 0.12d0 0.27d0
                                     0.02d0 0.02d0 0.02d0 0.02d0 0.02d0
                                     0.02d0 0.02d0 0.02d0 0.02d0 0.02d0
                                     0.02d0))))
(defconstant +fasta-iub-chars+ "acgtBDHKMNRSVWY")
(defparameter +fasta-homo-cumulative+
  (fasta-cumulative (make-array 4 :element-type 'double-float
                                  :initial-contents
                                  '(0.3029549426680d0 0.1979883004921d0
                                    0.1975473066391d0 0.3015094502008d0))))
(defconstant +fasta-homo-chars+ "acgt")

(declaim (inline fasta-random fasta-select))
(defun fasta-random (seed)
  (declare (type (integer 0 139967) seed))
  (let ((next (mod (+ (* seed +fasta-ia+) +fasta-ic+) +fasta-im+)))
    (declare (type (integer 0 139967) next))
    (values next (/ (* 1.0d0 next) +fasta-im+))))

(defun fasta-select (cumulative characters seed)
  (declare (type (simple-array double-float (*)) cumulative)
           (type simple-string characters)
           (type (integer 0 139967) seed))
  (multiple-value-bind (next random) (fasta-random seed)
    (declare (type (integer 0 139967) next) (type double-float random))
    (let ((i 0) (n (length cumulative)))
      (declare (type fixnum i n))
      (loop while (and (< i n) (not (< random (aref cumulative i)))) do
        (incf i))
      (values (char-code (char characters (if (= i n) (1- n) i))) next))))

(defun fasta-write-repeat (buffer position sequence count)
  (declare (type (simple-array (unsigned-byte 8) (*)) buffer)
           (type fixnum position count)
           (type simple-string sequence))
  (let ((length (length sequence)) (offset 0) (remaining count))
    (declare (type fixnum length offset remaining))
    (loop while (>= remaining +fasta-line-length+) do
      (dotimes (column +fasta-line-length+)
        (setf (aref buffer position)
              (char-code (char sequence (mod (+ offset column) length))))
        (incf position))
      (setf (aref buffer position) 10)
      (incf position)
      (setf offset (mod (+ offset +fasta-line-length+) length))
      (decf remaining +fasta-line-length+))
    (when (> remaining 0)
      (dotimes (column remaining)
        (setf (aref buffer position)
              (char-code (char sequence (mod (+ offset column) length))))
        (incf position))
      (setf (aref buffer position) 10)
      (incf position))
    position))

(defun fasta-write-random (buffer position cumulative characters count seed)
  (declare (type (simple-array (unsigned-byte 8) (*)) buffer)
           (type (simple-array double-float (*)) cumulative)
           (type simple-string characters)
           (type fixnum position count)
           (type (integer 0 139967) seed))
  (let ((column 0))
    (declare (type fixnum column))
    (dotimes (i count)
      (multiple-value-bind (byte next) (fasta-select cumulative characters seed)
        (setf seed next
              (aref buffer position) byte)
        (incf position))
      (incf column)
      (when (= column +fasta-line-length+)
        (setf (aref buffer position) 10)
        (incf position)
        (setf column 0)))
    (when (> column 0)
      (setf (aref buffer position) 10)
      (incf position))
    (values position seed)))

(defun game-main (n)
  "Emit fasta output for integer N as bytes to file descriptor 1."
  (declare (type integer n))
  (let* ((one-count (* 2 n))
         (two-count (* 3 n))
         (three-count (* 5 n))
         ;; Every emitted base has one byte; headers and line endings add less
         ;; than one byte per 60 bases, so this exact upper bound is compact.
         (size (+ 80 one-count two-count three-count
                  (ceiling one-count +fasta-line-length+)
                  (ceiling two-count +fasta-line-length+)
                  (ceiling three-count +fasta-line-length+)))
         (buffer (make-array size :element-type '(unsigned-byte 8)))
         (position 0)
         (seed 42))
    (declare (type fixnum one-count two-count three-count size position)
             (type (integer 0 139967) seed))
    (labels ((header (text)
               (declare (type simple-string text))
               (setf (aref buffer position) 62)
               (incf position)
               (loop for character across text do
                 (setf (aref buffer position) (char-code character))
                 (incf position))
               (setf (aref buffer position) 10)
               (incf position)))
      (header "ONE Homo sapiens alu")
      (setf position (fasta-write-repeat buffer position +fasta-alu+ one-count))
      (header "TWO IUB ambiguity codes")
      (multiple-value-setq (position seed)
        (fasta-write-random buffer position +fasta-iub-cumulative+
                            +fasta-iub-chars+ two-count 42))
      (header "THREE Homo sapiens frequency")
      (multiple-value-setq (position seed)
        (fasta-write-random buffer position +fasta-homo-cumulative+
                            +fasta-homo-chars+ three-count seed))
      (let ((stream (sb-sys:make-fd-stream 1 :output t
                                            :element-type '(unsigned-byte 8)
                                            :buffering :full)))
        (write-sequence buffer stream :end position)
        (finish-output stream))))
  (values))
