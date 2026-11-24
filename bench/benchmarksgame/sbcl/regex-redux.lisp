;;; AI-authored SBCL translation of bench/benchmarksgame/regex-redux.ben.
;;; Entry point: zero-argument CL-USER::GAME-MAIN reads standard input.
;;; This implementation spells out the benchmark's fixed regex set so it
;;; requires only ANSI Common Lisp and no external regular-expression library.

(in-package #:cl-user)

(declaim (optimize (speed 3) (safety 3)))

(defun rr-read-all ()
  (with-output-to-string (out)
    (loop for ch = (read-char *standard-input* nil nil)
          while ch do (write-char ch out))))

(defun rr-strip-headers-and-newlines (raw)
  (with-output-to-string (out)
    (let ((n (length raw)) (i 0))
      (loop while (< i n) do
        (if (char= (char raw i) #\>)
            (loop do (incf i)
                  while (and (< i n) (not (char= (char raw i) #\Newline))))
            (progn
              (unless (char= (char raw i) #\Newline)
                (write-char (char raw i) out))
              (incf i)))))))

(defun rr-member-char-p (ch characters)
  (and (characterp ch)
       (not (null (find ch characters :test #'char=)))))

(defun rr-eight-mer-match-p (pattern text i)
  (let ((n (length text)))
    (and (<= (+ i 8) n)
         (flet ((at (offset) (char text (+ i offset))))
           (case pattern
             (0 (or (string= text "agggtaaa" :start1 i :end1 (+ i 8))
                    (string= text "tttaccct" :start1 i :end1 (+ i 8))))
             (1 (or (and (rr-member-char-p (at 0) "cgt")
                         (string= text "gggtaaa" :start1 (+ i 1) :end1 (+ i 8)))
                    (and (string= text "tttaccc" :start1 i :end1 (+ i 7))
                         (rr-member-char-p (at 7) "acg"))))
             (2 (or (and (char= (at 0) #\a) (rr-member-char-p (at 1) "act")
                         (string= text "ggtaaa" :start1 (+ i 2) :end1 (+ i 8)))
                    (and (string= text "tttacc" :start1 i :end1 (+ i 6))
                         (rr-member-char-p (at 6) "agt") (char= (at 7) #\t))))
             (3 (or (and (string= text "ag" :start1 i :end1 (+ i 2))
                         (rr-member-char-p (at 2) "act")
                         (string= text "gtaaa" :start1 (+ i 3) :end1 (+ i 8)))
                    (and (string= text "tttac" :start1 i :end1 (+ i 5))
                         (rr-member-char-p (at 5) "agt")
                         (string= text "ct" :start1 (+ i 6) :end1 (+ i 8)))))
             (4 (or (and (string= text "agg" :start1 i :end1 (+ i 3))
                         (rr-member-char-p (at 3) "act")
                         (string= text "taaa" :start1 (+ i 4) :end1 (+ i 8)))
                    (and (string= text "ttta" :start1 i :end1 (+ i 4))
                         (rr-member-char-p (at 4) "agt")
                         (string= text "cct" :start1 (+ i 5) :end1 (+ i 8)))))
             (5 (or (and (string= text "aggg" :start1 i :end1 (+ i 4))
                         (rr-member-char-p (at 4) "acg")
                         (string= text "aaa" :start1 (+ i 5) :end1 (+ i 8)))
                    (and (string= text "ttt" :start1 i :end1 (+ i 3))
                         (rr-member-char-p (at 3) "cgt")
                         (string= text "ccct" :start1 (+ i 4) :end1 (+ i 8)))))
             (6 (or (and (string= text "agggt" :start1 i :end1 (+ i 5))
                         (rr-member-char-p (at 5) "cgt")
                         (string= text "aa" :start1 (+ i 6) :end1 (+ i 8)))
                    (and (string= text "tt" :start1 i :end1 (+ i 2))
                         (rr-member-char-p (at 2) "acg")
                         (string= text "accct" :start1 (+ i 3) :end1 (+ i 8)))))
             (7 (or (and (string= text "agggta" :start1 i :end1 (+ i 6))
                         (rr-member-char-p (at 6) "cgt") (char= (at 7) #\a))
                    (and (char= (at 0) #\t) (rr-member-char-p (at 1) "acg")
                         (string= text "taccct" :start1 (+ i 2) :end1 (+ i 8)))))
             (8 (or (and (string= text "agggtaa" :start1 i :end1 (+ i 7))
                         (rr-member-char-p (at 7) "cgt"))
                    (and (rr-member-char-p (at 0) "acg")
                         (string= text "ttaccct" :start1 (+ i 1) :end1 (+ i 8))))))))))

(defun rr-count-eight-mer (pattern text)
  (let ((i 0) (count 0) (n (length text)))
    (loop while (<= (+ i 8) n) do
      (if (rr-eight-mer-match-p pattern text i)
          (progn (incf count) (incf i 8))
          (incf i)))
    count))

(defun rr-magic-match (rule text i)
  (let ((n (length text)))
    (flet ((at (offset) (and (< (+ i offset) n) (char text (+ i offset))))
           (literal (word)
             (let ((end (+ i (length word))))
               (and (<= end n) (string= text word :start1 i :end1 end)))))
      (case rule
        (0 (and (<= (+ i 4) n) (literal "tHa")
                (rr-member-char-p (at 3) "Nt")))
        (1 (or (literal "aND") (literal "caN")
               (and (literal "Ha") (rr-member-char-p (at 2) "DS"))
               (literal "WaS")))
        (2 (or (and (char= (at 0) #\a) (rr-member-char-p (at 1) "NSt"))
               (literal "BY")))
        (3 (and (char= (at 0) #\<) (position #\> text :start (1+ i))))
        (4 (and (char= (at 0) #\|)
                (< (+ i 2) n)
                (not (char= (at 1) #\|))
                (position #\| text :start (+ i 2))))))))

(defun rr-replace-magic (rule replacement text)
  (with-output-to-string (out)
    (let ((i 0) (n (length text)))
      (loop while (< i n) do
        (let ((match (rr-magic-match rule text i)))
          (if match
              (let ((end (if (integerp match) (1+ match)
                             (+ i (if (= rule 2) 2 4)))))
                (when (= rule 1) (setf end (+ i 3)))
                (write-string replacement out)
                (setf i end))
              (progn (write-char (char text i) out) (incf i))))))))

(defun game-main ()
  "Read FASTA input from standard input and run the regex-redux benchmark."
  (let* ((raw (rr-read-all))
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
      (format t "~D~%~D~%~D~%" (length raw) (length bases) (length text))))
  nil)
