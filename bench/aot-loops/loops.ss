;; AI-authored strict binary64 peer for bench/wpo_semantic_loops.ben.
(import (chezscheme))

(define (reduction n)
  (let loop ([sum 0.0] [i 0.0])
    (if (fl< i n)
        (loop (fl+ sum i) (fl+ i 1.0))
        sum)))

(define (midpoint n)
  (let loop ([sum 0.0] [i 0.0])
    (if (fl< i n)
        (let ([x (fl/ (fl+ (fl* 2.0 i) 1.0) (fl* 2.0 n))])
          (loop (fl+ sum (fl/ 4.0 (fl+ 1.0 (fl* x x)))) (fl+ i 1.0)))
        (fl/ sum n))))

(define (swap n)
  (let loop ([a 1.0] [b 2.0] [i 0.0])
    (if (fl< i n)
        (loop b a (fl+ i 1.0))
        a)))

(define (run-calls kernel n calls)
  (let loop ([i 0] [sum 0.0])
    (if (fx< i calls)
        (loop (fx+ i 1)
              (fl+ sum (kernel (fl- n (fixnum->flonum (fxand i 63))))))
        sum)))

(define warmup-checksum 0.0)

(define (measure name kernel n calls)
  (set! warmup-checksum (run-calls kernel n 64))
  (let* ([start (current-time 'time-monotonic)]
         [sum (run-calls kernel n calls)]
         [end (current-time 'time-monotonic)]
         [elapsed (time-difference end start)]
         [elapsed-ms (+ (* 1000.0 (time-second elapsed))
                        (* 0.000001 (time-nanosecond elapsed)))]
         [bytes (make-bytevector 8)])
    (bytevector-ieee-double-set! bytes 0 sum (endianness big))
    (let ([bits (bytevector-u64-ref bytes 0 (endianness big))])
      (printf "~a,~a,~,6f\n" name (string-downcase (format "~16,'0x" bits)) elapsed-ms))))

(define (parse-arg text min)
  (and (positive? (string-length text))
       (for-all (lambda (c) (char<=? #\0 c #\9)) (string->list text))
       (let ([value (string->number text 10)])
         (and (fixnum? value) (<= min value 9007199254740991) value))))

(define (main args)
  (let* ([valid-length (= (length args) 2)]
         [n (and valid-length (parse-arg (car args) 64))]
         [calls (and valid-length (parse-arg (cadr args) 0))])
    (unless (and n calls)
      (display "usage: loops n calls (decimal integers; 64 <= n, 0 <= calls, both <= 9007199254740991)\n"
               (current-error-port))
      (exit 1))
    (let ([n (fixnum->flonum n)])
      (measure "reduction" reduction n calls)
      (measure "midpoint" midpoint n calls)
      (measure "swap" swap n calls))))

(main (cdr (command-line)))
