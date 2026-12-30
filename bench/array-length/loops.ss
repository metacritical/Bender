;; AI-authored Chez Scheme peer for cyclic SSA array calls.
(import (chezscheme))
(optimize-level 3)

(define (array-sum items)
  (let ([n (vector-length items)])
    (let loop ([i 0] [sum 0.0])
      (if (fx< i n)
          (loop (fx+ i 1) (fl+ sum (vector-ref items i)))
          sum))))

(define (array-dot left right)
  (let ([n (vector-length left)])
    (let loop ([i 0] [sum 0.0])
      (if (fx< i n)
          (loop (fx+ i 1) (fl+ sum (fl* (vector-ref left i) (vector-ref right i))))
          sum))))

(define (array-scaled-sum items scale)
  (let ([n (vector-length items)])
    (let loop ([i 0] [sum 0.0])
      (if (fx< i n)
          (loop (fx+ i 1) (fl+ sum (fl* (vector-ref items i) scale)))
          sum))))

;; Pass procedures so the separately compiled batch keeps all three calls.
(define (batch n a3 a5 b sum dot scaled-sum)
  (let loop ([i 0] [total 0.0])
    (if (fx< i n)
        (let* ([a (if (even? i) a3 a5)]
               [scale (fixnum->flonum (fx+ 1 (fxand i 3)))]
               [plain (sum a)]
               [paired (dot a b)]
               [scaled (scaled-sum a scale)])
          (loop (fx+ i 1) (fl+ total (fl+ (fl+ plain paired) scaled))))
        total)))

(define (parse-count text)
  (and (positive? (string-length text))
       (for-all (lambda (c) (char<=? #\0 c #\9)) (string->list text))
       (let ([value (string->number text 10)])
         (and (<= 1 value 1000000) value))))

(define (expected n)
  (+ (* 200 (quotient n 4)) (vector-ref '#(0 34 82 126) (fxand n 3))))

(define (check-loops a3 a5 b)
  (let ([empty (vector)])
    (assert (= 0.0 (array-sum empty) (array-dot empty b) (array-scaled-sum empty 2.0))))
  (assert (= 5.0 (array-sum a3)))
  (assert (= 24.0 (array-dot a3 b)))
  (assert (= 10.0 (array-scaled-sum a3 2.0)))
  (assert (= 13.0 (array-sum a5)))
  (assert (= 9.0 (array-dot a5 b)))
  (assert (= 26.0 (array-scaled-sum a5 2.0)))
  (do ([n 0 (+ n 1)]) ((= n 5))
    (assert (= (expected n) (batch n a3 a5 b array-sum array-dot array-scaled-sum))))
  (vector-set! a3 1 6.0)
  (assert (= 12.0 (array-sum a3)))
  (assert (= 38.0 (array-dot a3 b)))
  (assert (= 24.0 (array-scaled-sum a3 2.0)))
  (display "ok\n"))

(define (main args a3 a5 b)
  (let ([n (and (= (length args) 1) (parse-count (car args)))])
    (unless n
      (display "usage: loops.ss N (decimal integer, 1 <= N <= 1000000) or --check\n"
               (current-error-port))
      (exit 1))
    (let ([warm (batch n a3 a5 b array-sum array-dot array-scaled-sum)])
      (collect (collect-maximum-generation))
      (let* ([start (current-time 'time-monotonic)]
             [checksum (batch n a3 a5 b array-sum array-dot array-scaled-sum)]
             [end (current-time 'time-monotonic)]
             [elapsed (time-difference end start)]
             [elapsed-ms (+ (* 1000.0 (time-second elapsed))
                            (* 0.000001 (time-nanosecond elapsed)))])
        (assert (= warm checksum (expected n)))
        (printf "~d,~,6f\n" (exact checksum) elapsed-ms)))))

(define args (cdr (command-line)))
(define a3 (vector 2.0 -1.0 4.0))
(define a5 (vector 1.0 3.0 -2.0 4.0 7.0))
(define b (vector 3.0 2.0 5.0 -1.0 2.0))
(if (equal? args '("--check"))
    (check-loops a3 a5 b)
    (main args a3 a5 b))
