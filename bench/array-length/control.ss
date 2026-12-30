;; AI-authored Chez Scheme peer for the array-length benchmark.
(import (chezscheme))
(optimize-level 3)

(define (plain-count items)
  (fixnum->flonum (vector-length items)))

(define (scaled-count offset items multiplier divisor)
  (fl/ (fl- (fl+ offset (fl* (fixnum->flonum (vector-length items)) multiplier)) 257.0)
       divisor))

(define (paired-count left right)
  (fl+ (fl* (fixnum->flonum (vector-length left)) 3.0)
       (fixnum->flonum (vector-length right))))

;; Passing the procedures into this separately compiled top-level definition
;; keeps the three calls out of line.
(define (run-batch n a3 a5 b count scaled paired)
  (let loop ([i 0] [checksum 0.0])
    (if (< i n)
        (let* ([a (if (even? i) a3 a5)]
               [plain (count a)]
               [scaled-value (scaled (fixnum->flonum i) a 4.0 2.0)]
               [paired-value (paired a b)])
          (loop (+ i 1) (fl+ checksum (fl+ (fl+ plain scaled-value) paired-value))))
        checksum)))

(define (parse-count text)
  (and (positive? (string-length text))
       (for-all (lambda (c) (char<=? #\0 c #\9)) (string->list text))
       (let ([value (string->number text 10)])
         (and (<= 1 value 1000000) value))))

;; Chez vectors have fixed lengths.
(define (check-lengths a3 a5 b)
  (assert (= 3.0 (plain-count a3)))
  (assert (= -122.5 (scaled-count 0.0 a3 4.0 2.0)))
  (assert (= 16.0 (paired-count a3 b)))
  (assert (= 5.0 (plain-count a5)))
  (assert (= -118.0 (scaled-count 1.0 a5 4.0 2.0)))
  (assert (= 22.0 (paired-count a5 b)))
  (display "ok\n"))

(define (main args a3 a5 b)
  (let ([n (and (= (length args) 1) (parse-count (car args)))])
    (unless n
      (display "usage: control.ss N (decimal integer, 1 <= N <= 1000000) or --check\n"
               (current-error-port))
      (exit 1))
    ;; Each iteration contributes i/2 - 103.5, plus 12 on odd i.
    (let* ([expected (+ (/ (* n (- n 1)) 4.0) (* -103.5 n) (* 12 (quotient n 2)))]
           [warm (run-batch n a3 a5 b plain-count scaled-count paired-count)])
      (collect (collect-maximum-generation))
      (let* ([start (current-time 'time-monotonic)]
             [checksum (run-batch n a3 a5 b plain-count scaled-count paired-count)]
             [end (current-time 'time-monotonic)]
             [elapsed (time-difference end start)]
             [elapsed-ms (+ (* 1000.0 (time-second elapsed))
                             (* 0.000001 (time-nanosecond elapsed)))])
        (unless (= warm checksum expected)
          (display "array-length checksum mismatch\n" (current-error-port))
          (exit 1))
        (if (integer? checksum)
            (printf "~d,~,6f\n" (exact checksum) elapsed-ms)
            (printf "~,1f,~,6f\n" checksum elapsed-ms))))))

(define args (cdr (command-line)))
(define a3 (make-vector 3 0))
(define a5 (make-vector 5 0))
(define b (make-vector 7 0))
(if (equal? args '("--check"))
    (check-lengths a3 a5 b)
    (main args a3 a5 b))
