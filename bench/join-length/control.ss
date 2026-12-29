;; AI-authored Chez Scheme peer for the join-length benchmark.
(import (chezscheme))
(optimize-level 3)

(define (pair-count flag x y)
  (let ([p (if flag (vector x y) (vector y x))])
    (vector-length p)))

(define (pair-observe flag x y)
  (let ([p (if flag (vector x y) (vector y x))])
    (vector-length p)
    (vector-ref p 1)))

(define (pair-sum flag x y)
  (let ([p (if flag (vector x y) (vector y x))])
    (+ (vector-ref p 0) (vector-length p))))

;; Passing the procedures into this separately compiled top-level definition
;; keeps the three calls out of line.
(define (run-batch n count observe sum)
  (let loop ([i 0] [checksum 0])
    (if (< i n)
        (let ([flag (even? i)] [x (- i 1000)] [y (+ (* 2 i) 3)])
          (loop (+ i 1) (+ checksum (count flag x y) (observe flag x y) (sum flag x y))))
        checksum)))

(define (parse-count text)
  (and (positive? (string-length text))
       (for-all (lambda (c) (char<=? #\0 c #\9)) (string->list text))
       (let ([value (string->number text 10)])
         (and (<= value 2147483647) value))))

;; The aggregate checksum cannot distinguish swapped arms.
(define (check-arms)
  (assert (= 2 (pair-count #t -7 11)))
  (assert (= 11 (pair-observe #t -7 11)))
  (assert (= -5 (pair-sum #t -7 11)))
  (assert (= 2 (pair-count #f -7 11)))
  (assert (= -7 (pair-observe #f -7 11)))
  (assert (= 13 (pair-sum #f -7 11)))
  (display "ok\n"))

(define (main args)
  (let ([n (and (= (length args) 1) (parse-count (car args)))])
    (unless n
      (display "usage: control.ss N (decimal integer, 0 <= N <= 2147483647) or --check\n"
               (current-error-port))
      (exit 1))
    ;; Each iteration contributes 3*i - 993.
    (let* ([expected (- (* 3 (quotient (* n (- n 1)) 2)) (* 993 n))]
           [warm (run-batch n pair-count pair-observe pair-sum)])
      (collect (collect-maximum-generation))
      (let* ([start (current-time 'time-monotonic)]
             [checksum (run-batch n pair-count pair-observe pair-sum)]
             [end (current-time 'time-monotonic)]
             [elapsed (time-difference end start)]
             [elapsed-ms (+ (* 1000.0 (time-second elapsed))
                             (* 0.000001 (time-nanosecond elapsed)))])
        (unless (= warm checksum expected)
          (display "join-length checksum mismatch\n" (current-error-port))
          (exit 1))
        (printf "~d,~,6f\n" checksum elapsed-ms)))))

(define args (cdr (command-line)))
(if (equal? args '("--check"))
    (check-arms)
    (main args))
