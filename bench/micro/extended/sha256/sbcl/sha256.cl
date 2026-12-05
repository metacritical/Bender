;;; AI-authored (agent-generated) Common Lisp (SBCL) translation of the sha256 benchmark workload (see
;;; sha256/c/sha256_main.c) with an explicit SHA-256 (FIPS 180-4) implementation (no sb-md5/ironclad).  Written
;;; for this suite; no third-party source copied.  Workload: for ROUNDS rounds, for each line of data.txt, append
;;; hex(sha256(line)) to allHash; print hex(sha256(all lines concatenated)) and hex(sha256(allHash)).
;;; Usage: app ROUNDS   (reads data.txt from the cwd)
(declaim (optimize (speed 3) (safety 0) (space 0) (debug 0)))

(deftype u32 () '(unsigned-byte 32))
(deftype octets () '(simple-array (unsigned-byte 8) (*)))

(declaim (type (simple-array u32 (64)) +k+))
(sb-ext:defglobal +k+
  (make-array 64 :element-type 'u32 :initial-contents
    '(#x428a2f98 #x71374491 #xb5c0fbcf #xe9b5dba5 #x3956c25b #x59f111f1 #x923f82a4 #xab1c5ed5
      #xd807aa98 #x12835b01 #x243185be #x550c7dc3 #x72be5d74 #x80deb1fe #x9bdc06a7 #xc19bf174
      #xe49b69c1 #xefbe4786 #x0fc19dc6 #x240ca1cc #x2de92c6f #x4a7484aa #x5cb0a9dc #x76f988da
      #x983e5152 #xa831c66d #xb00327c8 #xbf597fc7 #xc6e00bf3 #xd5a79147 #x06ca6351 #x14292967
      #x27b70a85 #x2e1b2138 #x4d2c6dfc #x53380d13 #x650a7354 #x766a0abb #x81c2c92e #x92722c85
      #xa2bfe8a1 #xa81a664b #xc24b8b70 #xc76c51a3 #xd192e819 #xd6990624 #xf40e3585 #x106aa070
      #x19a4c116 #x1e376c08 #x2748774c #x34b0bcb5 #x391c0cb3 #x4ed8aa4a #x5b9cca4f #x682e6ff3
      #x748f82ee #x78a5636f #x84c87814 #x8cc70208 #x90befffa #xa4506ceb #xbef9a3f7 #xc67178f2)))

(declaim (inline rotr))
(defun rotr (x n)
  (declare (type u32 x) (type (integer 1 31) n))
  (logior (ash x (- n)) (ldb (byte 32 0) (ash x (- 32 n)))))
(defmacro add32 (&rest xs) `(ldb (byte 32 0) (+ ,@xs)))

(defun compress (h m off w)
  (declare (type (simple-array u32 (8)) h) (type octets m) (type fixnum off) (type (simple-array u32 (64)) w))
  (dotimes (i 16)
    (let ((j (+ off (* 4 i))))
      (declare (type fixnum j))
      (setf (aref w i) (logior (ash (aref m j) 24) (ash (aref m (+ j 1)) 16) (ash (aref m (+ j 2)) 8) (aref m (+ j 3))))))
  (loop for i of-type fixnum from 16 below 64
        do (let* ((x (aref w (- i 15))) (y (aref w (- i 2)))
                  (s0 (logxor (rotr x 7) (rotr x 18) (ash x -3)))
                  (s1 (logxor (rotr y 17) (rotr y 19) (ash y -10))))
             (declare (type u32 x y s0 s1))
             (setf (aref w i) (add32 (aref w (- i 16)) s0 (aref w (- i 7)) s1))))
  (let ((a (aref h 0)) (b (aref h 1)) (c (aref h 2)) (d (aref h 3))
        (e (aref h 4)) (f (aref h 5)) (g (aref h 6)) (hh (aref h 7)))
    (declare (type u32 a b c d e f g hh))
    (dotimes (i 64)
      (let* ((s1 (logxor (rotr e 6) (rotr e 11) (rotr e 25)))
             (ch (logxor (logand e f) (logand (logxor e #xffffffff) g)))
             (t1 (add32 hh s1 ch (aref +k+ i) (aref w i)))
             (s0 (logxor (rotr a 2) (rotr a 13) (rotr a 22)))
             (maj (logxor (logand a b) (logand a c) (logand b c)))
             (t2 (add32 s0 maj)))
        (declare (type u32 s1 ch t1 s0 maj t2))
        (setf hh g g f f e e (add32 d t1) d c c b b a a (add32 t1 t2))))
    (setf (aref h 0) (add32 (aref h 0) a) (aref h 1) (add32 (aref h 1) b)
          (aref h 2) (add32 (aref h 2) c) (aref h 3) (add32 (aref h 3) d)
          (aref h 4) (add32 (aref h 4) e) (aref h 5) (add32 (aref h 5) f)
          (aref h 6) (add32 (aref h 6) g) (aref h 7) (add32 (aref h 7) hh))))

(sb-ext:defglobal +hex+ "0123456789abcdef")
(declaim (type simple-string +hex+))

(defun sha256-hex (msg len out pos w)
  "Hash MSG[0,LEN) and write 64 hex digits into the octet vector OUT at POS."
  (declare (type octets msg out) (type fixnum len pos) (type (simple-array u32 (64)) w))
  (let ((h (make-array 8 :element-type 'u32 :initial-contents '(#x6a09e667 #xbb67ae85 #x3c6ef372 #xa54ff53a #x510e527f #x9b05688c #x1f83d9ab #x5be0cd19)))
        (n (* 64 (floor len 64)))
        (tail (make-array 128 :element-type '(unsigned-byte 8) :initial-element 0)))
    (declare (type fixnum n))
    (loop for i of-type fixnum from 0 below n by 64 do (compress h msg i w))
    (let* ((rem (- len n)) (total (if (>= rem 56) 128 64)) (bits (* 8 len)))
      (declare (type fixnum rem total))
      (replace tail msg :start2 n :end2 len)
      (setf (aref tail rem) #x80)
      (dotimes (i 8) (setf (aref tail (- total 1 i)) (ldb (byte 8 (* 8 i)) bits)))
      (loop for i of-type fixnum from 0 below total by 64 do (compress h tail i w)))
    (dotimes (k 8)
      (let ((x (aref h k)))
        (dotimes (j 8)
          (setf (aref out (+ pos (* 8 k) j)) (char-code (schar +hex+ (ldb (byte 4 (- 28 (* 4 j))) x)))))))
    (+ pos 64)))

(defun read-octets (path)
  (with-open-file (s path :element-type '(unsigned-byte 8))
    (let ((v (make-array (file-length s) :element-type '(unsigned-byte 8))))
      (read-sequence v s)
      v)))

(defun main ()
  (let* ((args (rest sb-ext:*posix-argv*))
         (rounds (if args (parse-integer (car (last args))) 2))
         (text (read-octets "data.txt"))
         (lines '())
         (start 0)
         (w (make-array 64 :element-type 'u32 :initial-element 0)))
    (declare (type fixnum rounds start) (type octets text))
    (dotimes (i (1+ (length text)))
      (when (or (= i (length text)) (= (aref text i) 10))
        (when (> i start) (push (subseq text start i) lines))
        (setf start (1+ i))))
    (setf lines (nreverse lines))
    (let* ((joined (apply #'concatenate 'octets lines))
           (all (make-array (* rounds (length lines) 64) :element-type '(unsigned-byte 8)))
           (pos 0)
           (out (make-array 130 :element-type '(unsigned-byte 8) :initial-element 10)))
      (declare (type fixnum pos))
      (dotimes (r rounds)
        (dolist (l lines)
          (setf pos (sha256-hex l (length (the octets l)) all pos w))))
      (sha256-hex joined (length joined) out 0 w)
      (sha256-hex all (length all) out 65 w)
      (write-sequence (map 'string #'code-char out) *standard-output*)
      (finish-output))))
