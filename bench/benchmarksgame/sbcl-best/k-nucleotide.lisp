;;; AI-authored SBCL translation of bench/benchmarksgame/k-nucleotide.ben.
;;; Entry point: zero-argument CL-USER::GAME-MAIN reads standard input.

(in-package #:cl-user)

(declaim (optimize (speed 3) (safety 0) (debug 0)))

(defun kn-read-bytes ()
  (let ((stream (sb-sys:make-fd-stream 0 :input t :element-type '(unsigned-byte 8) :auto-close nil))
        (result (make-array 0 :element-type '(unsigned-byte 8) :adjustable t :fill-pointer 0))
        (chunk (make-array 65536 :element-type '(unsigned-byte 8))))
    (loop for n fixnum = (read-sequence chunk stream)
          while (plusp n) do
            (loop for i fixnum below n do (vector-push-extend (aref chunk i) result)))
    (coerce result '(simple-array (unsigned-byte 8) (*)))))

(defun kn-extract-three (data)
  (declare (type (simple-array (unsigned-byte 8) (*)) data))
  (let ((bases (make-array 0 :element-type '(unsigned-byte 8) :adjustable t :fill-pointer 0))
        (active nil) (n (length data)))
    (declare (type fixnum n))
    (loop with start fixnum = 0 while (< start n) do
      (let ((end (or (position 10 data :start start) n)))
        (declare (type fixnum end))
        (if (and (< start end) (= (aref data start) 62))
            (setf active (and (>= (- end start) 6)
                              (loop for c across ">THREE" for i fixnum from start
                                    always (= (char-code c) (aref data i)))))
            (when active
              (loop for i fixnum from start below end for b = (aref data i) do
                (vector-push-extend (if (<= 97 b 122) (- b 32) b) bases))))
        (setf start (1+ end))))
    (coerce bases '(simple-array (unsigned-byte 8) (*)))))

(defun kn-count-kmers (bases width)
  (declare (type (simple-array (unsigned-byte 8) (*)) bases) (type fixnum width))
  (let ((counts (make-hash-table :test #'equalp))
        (limit (- (length bases) width)))
    (loop for i fixnum from 0 to limit do
      (let ((key (subseq bases i (the fixnum (+ i width)))))
        (declare (type (simple-array (unsigned-byte 8) (*)) key))
        (setf (gethash key counts) (the fixnum (1+ (the fixnum (gethash key counts 0)))))))
    counts))

(defun byte-vector< (a b)
  (declare (type (simple-array (unsigned-byte 8) (*)) a b))
  (loop for x across a for y across b
        when (/= x y) do (return (< x y))
        finally (return (< (length a) (length b)))))

(defun kn-as-string (v)
  (map 'string #'code-char v))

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
                      (byte-vector< (car left) (car right))
                      (> (cdr left) (cdr right))))))
    (dolist (entry entries)
      (format t "~A ~,3F~%" (kn-as-string (car entry))
              (* 100.0d0 (/ (cdr entry) total))))))

(defun kn-specific-count (bases pattern)
  (gethash (map '(vector (unsigned-byte 8)) #'char-code pattern)
           (kn-count-kmers bases (length pattern)) 0))

(defun game-main ()
  "Read FASTA input from standard input and print k-nucleotide results."
  (let* ((bases (kn-extract-three (kn-read-bytes)))
         (output (make-string-output-stream)))
    (let ((*standard-output* output))
    (kn-print-frequencies (kn-count-kmers bases 1))
    (terpri)
    (kn-print-frequencies (kn-count-kmers bases 2))
    (terpri)
    (dolist (pattern '("GGT" "GGTA" "GGTATT" "GGTATTTTAATT" "GGTATTTTAATTTATAGT"))
      (format t "~D~C~A~%" (kn-specific-count bases pattern) #\Tab pattern)))
    (let* ((text (get-output-stream-string output))
           (bytes (map '(vector (unsigned-byte 8)) #'char-code text))
           (out (sb-sys:make-fd-stream 1 :output t :element-type '(unsigned-byte 8) :buffering :full :auto-close nil)))
      (write-sequence bytes out)
      (finish-output out)))
  nil)
