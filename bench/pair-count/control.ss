;; AI-authored Chez Scheme peer for the pair-count benchmark.
(import (chezscheme))
(optimize-level 3)

(define (pair-count x y)
  (let ([tuple (vector x y)])
    (vector-length tuple)))

(define (pair-observe x y)
  (let ([tuple (vector x y)])
    (vector-length tuple)
    (vector-ref tuple 1)))

(define (pair-sum x y)
  (let ([tuple (vector x y)])
    (+ (vector-ref tuple 0) (vector-length tuple))))

;; Passing the procedures into this separately compiled top-level definition
;; keeps the three calls out of line.
(define (run-batch n count observe sum)
  (let loop ([i 0] [checksum 0])
    (if (< i n)
        (let ([x (- i 1000)] [y (+ (* 2 i) 3)])
          (loop (+ i 1) (+ checksum (count x y) (observe x y) (sum x y))))
        checksum)))

(define (parse-count text)
  (and (positive? (string-length text))
       (for-all (lambda (c) (char<=? #\0 c #\9)) (string->list text))
       (let ([value (string->number text 10)])
         (and (<= value 2147483647) value))))

(define (main args)
  (let ([n (and (= (length args) 1) (parse-count (car args)))])
    (unless n
      (display "usage: control.ss N (decimal integer, 0 <= N <= 2147483647)\n"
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
          (display "pair-count checksum mismatch\n" (current-error-port))
          (exit 1))
        (printf "~d,~,6f\n" checksum elapsed-ms)))))

(main (cdr (command-line)))
