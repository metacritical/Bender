;;; AI-authored SBCL translation of bench/benchmarksgame/regex-redux.ben.
;;; Entry point: zero-argument CL-USER::GAME-MAIN reads standard input.
;;; This implementation spells out the benchmark's fixed regex set so it
;;; requires only ANSI Common Lisp and no external regular-expression library.

(in-package #:cl-user)

(declaim (optimize (speed 3) (safety 0) (debug 0)))

(defun rr-read-all ()
  (let ((stream (sb-sys:make-fd-stream 0 :input t :element-type '(unsigned-byte 8) :auto-close nil))
        (result (make-array 0 :element-type '(unsigned-byte 8) :adjustable t :fill-pointer 0))
        (chunk (make-array 65536 :element-type '(unsigned-byte 8))))
    (loop for n fixnum = (read-sequence chunk stream)
          while (plusp n) do
            (loop for i fixnum below n do (vector-push-extend (aref chunk i) result)))
    (coerce result '(simple-array (unsigned-byte 8) (*)))))

(declaim (inline rr-char= rr-member-char-p))
(defun rr-char= (a b) (declare (type (or null (unsigned-byte 8)) a b)) (and a b (= a b)))
(defun rr-string= (text word &key (start1 0) end1)
  (declare (type (simple-array (unsigned-byte 8) (*)) text)
           (type string word) (type fixnum start1))
  (let ((end (or end1 (length text))))
    (and (= (- end start1) (length word))
         (loop for j fixnum from start1 below end for c across word
               always (= (aref text j) (char-code c))))))
(defun rr-output-buffer ()
  (make-array 0 :element-type '(unsigned-byte 8) :adjustable t :fill-pointer 0))

(defun rr-strip-headers-and-newlines (raw)
  (declare (type (simple-array (unsigned-byte 8) (*)) raw))
  (let ((out (rr-output-buffer)))
    (let ((n (length raw)) (i 0))
      (loop while (< i n) do
        (if (rr-char= (aref raw i) 62)
            (loop do (incf i)
                  while (and (< i n) (not (rr-char= (aref raw i) 10))))
            (progn
              (unless (rr-char= (aref raw i) 10)
                (vector-push-extend (aref raw i) out))
              (incf i)))))
    (coerce out '(simple-array (unsigned-byte 8) (*)))))

(defun rr-member-char-p (ch characters)
  (declare (type (or null (unsigned-byte 8)) ch) (type simple-string characters))
  (and ch (find ch characters :key #'char-code :test #'=)))

(defun rr-eight-mer-match-p (pattern text i)
  (declare (type fixnum pattern i) (type (simple-array (unsigned-byte 8) (*)) text))
  (let ((n (length text)))
    (and (<= (+ i 8) n)
         (flet ((at (offset) (aref text (+ i offset))))
           (case pattern
             (0 (or (rr-string= text "agggtaaa" :start1 i :end1 (+ i 8))
                    (rr-string= text "tttaccct" :start1 i :end1 (+ i 8))))
             (1 (or (and (rr-member-char-p (at 0) "cgt")
                         (rr-string= text "gggtaaa" :start1 (+ i 1) :end1 (+ i 8)))
                    (and (rr-string= text "tttaccc" :start1 i :end1 (+ i 7))
                         (rr-member-char-p (at 7) "acg"))))
             (2 (or (and (rr-char= (at 0) 97) (rr-member-char-p (at 1) "act")
                         (rr-string= text "ggtaaa" :start1 (+ i 2) :end1 (+ i 8)))
                    (and (rr-string= text "tttacc" :start1 i :end1 (+ i 6))
                         (rr-member-char-p (at 6) "agt") (rr-char= (at 7) 116))))
             (3 (or (and (rr-string= text "ag" :start1 i :end1 (+ i 2))
                         (rr-member-char-p (at 2) "act")
                         (rr-string= text "gtaaa" :start1 (+ i 3) :end1 (+ i 8)))
                    (and (rr-string= text "tttac" :start1 i :end1 (+ i 5))
                         (rr-member-char-p (at 5) "agt")
                         (rr-string= text "ct" :start1 (+ i 6) :end1 (+ i 8)))))
             (4 (or (and (rr-string= text "agg" :start1 i :end1 (+ i 3))
                         (rr-member-char-p (at 3) "act")
                         (rr-string= text "taaa" :start1 (+ i 4) :end1 (+ i 8)))
                    (and (rr-string= text "ttta" :start1 i :end1 (+ i 4))
                         (rr-member-char-p (at 4) "agt")
                         (rr-string= text "cct" :start1 (+ i 5) :end1 (+ i 8)))))
             (5 (or (and (rr-string= text "aggg" :start1 i :end1 (+ i 4))
                         (rr-member-char-p (at 4) "acg")
                         (rr-string= text "aaa" :start1 (+ i 5) :end1 (+ i 8)))
                    (and (rr-string= text "ttt" :start1 i :end1 (+ i 3))
                         (rr-member-char-p (at 3) "cgt")
                         (rr-string= text "ccct" :start1 (+ i 4) :end1 (+ i 8)))))
             (6 (or (and (rr-string= text "agggt" :start1 i :end1 (+ i 5))
                         (rr-member-char-p (at 5) "cgt")
                         (rr-string= text "aa" :start1 (+ i 6) :end1 (+ i 8)))
                    (and (rr-string= text "tt" :start1 i :end1 (+ i 2))
                         (rr-member-char-p (at 2) "acg")
                         (rr-string= text "accct" :start1 (+ i 3) :end1 (+ i 8)))))
             (7 (or (and (rr-string= text "agggta" :start1 i :end1 (+ i 6))
                         (rr-member-char-p (at 6) "cgt") (rr-char= (at 7) 97))
                    (and (rr-char= (at 0) 116) (rr-member-char-p (at 1) "acg")
                         (rr-string= text "taccct" :start1 (+ i 2) :end1 (+ i 8)))))
             (8 (or (and (rr-string= text "agggtaa" :start1 i :end1 (+ i 7))
                         (rr-member-char-p (at 7) "cgt"))
                    (and (rr-member-char-p (at 0) "acg")
                         (rr-string= text "ttaccct" :start1 (+ i 1) :end1 (+ i 8))))))))))

(defun rr-count-eight-mer (pattern text)
  (declare (type fixnum pattern) (type (simple-array (unsigned-byte 8) (*)) text))
  (let ((i 0) (count 0) (n (length text)))
    (loop while (<= (+ i 8) n) do
      (if (rr-eight-mer-match-p pattern text i)
          (progn (incf count) (incf i 8))
          (incf i)))
    count))

(defun rr-magic-match (rule text i)
  (declare (type fixnum rule i) (type (simple-array (unsigned-byte 8) (*)) text))
  (let ((n (length text)))
    (flet ((at (offset) (and (< (+ i offset) n) (aref text (+ i offset))))
           (literal (word)
             (let ((end (+ i (length word))))
               (and (<= end n) (rr-string= text word :start1 i :end1 end)))))
      (case rule
        (0 (and (<= (+ i 4) n) (literal "tHa")
                (rr-member-char-p (at 3) "Nt")))
        (1 (or (literal "aND") (literal "caN")
               (and (literal "Ha") (rr-member-char-p (at 2) "DS"))
               (literal "WaS")))
        (2 (or (and (rr-char= (at 0) 97) (rr-member-char-p (at 1) "NSt"))
               (literal "BY")))
        (3 (and (rr-char= (at 0) 60) (position 62 text :start (1+ i))))
        (4 (and (rr-char= (at 0) 124)
                (< (+ i 2) n)
                (not (rr-char= (at 1) 124))
                (position 124 text :start (+ i 2))))))))

(defun rr-replace-magic (rule replacement text)
  (declare (type fixnum rule) (type simple-string replacement) (type (simple-array (unsigned-byte 8) (*)) text))
  (let ((out (rr-output-buffer)))
    (let ((i 0) (n (length text)))
      (loop while (< i n) do
        (let ((match (rr-magic-match rule text i)))
          (if match
              (let ((end (if (integerp match) (1+ match)
                             (+ i (if (= rule 2) 2 4)))))
                (when (= rule 1) (setf end (+ i 3)))
                (loop for c across replacement do (vector-push-extend (char-code c) out))
                (setf i end))
              (progn (vector-push-extend (aref text i) out) (incf i))))))
    (coerce out '(simple-array (unsigned-byte 8) (*)))))

(defun game-main ()
  "Read FASTA input from standard input and run the regex-redux benchmark."
  (let* ((output (make-string-output-stream))
         (*standard-output* output)
         (raw (rr-read-all))
         (bases (rr-strip-headers-and-newlines raw))
         (patterns '("agggtaaa|tttaccct"
                     "[cgt]gggtaaa|tttaccc[acg]"
                     "a[act]ggtaaa|tttacc[agt]t"
                     "ag[act]gtaaa|tttac[agt]ct"
                     "agg[act]taaa|ttta[agt]cct"
                     "aggg[acg]aaa|ttt[cgt]ccct"
                     "agggt[cgt]aa|tt[acg]accct"
                     "agggta[cgt]a|t[acg]taccct"
                     "agggtaa[cgt]|[acg]ttaccct")))
    (loop for pattern in patterns for index from 0 do
      (format t "~A ~D~%" pattern (rr-count-eight-mer index bases)))
    (terpri)
    (let ((text bases))
      (setf text (rr-replace-magic 0 "<4>" text))
      (setf text (rr-replace-magic 1 "<3>" text))
      (setf text (rr-replace-magic 2 "<2>" text))
      (setf text (rr-replace-magic 3 "|" text))
      (setf text (rr-replace-magic 4 "-" text))
      (format t "~D~%~D~%~D~%" (length raw) (length bases) (length text)))
    (let* ((bytes (map '(vector (unsigned-byte 8)) #'char-code (get-output-stream-string output)))
           (out (sb-sys:make-fd-stream 1 :output t :element-type '(unsigned-byte 8) :buffering :full :auto-close nil)))
      (write-sequence bytes out)
      (finish-output out)))
  nil)
