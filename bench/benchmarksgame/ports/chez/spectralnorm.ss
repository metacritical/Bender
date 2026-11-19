; AI-authored (agent-generated) single-threaded port of the Benchmarks Game program; same algorithm and FP operation order as bench/benchmarksgame/''spectralnorm.ben.
; Run: chez --script spectralnorm.ss N
(import (chezscheme))
(define (fmt9 x)
  ;; correct fixed-precision (%.9f): exact rational, round half-even like glibc
  (let* ([neg (or (fl< x 0.0) (and (fl= x 0.0) (eqv? x -0.0)))]
         [r (abs (inexact->exact x))]
         [k (round (* r 1000000000))]
         [ip (quotient k 1000000000)]
         [fp (remainder k 1000000000)]
         [fs (number->string fp)]
         [fs (string-append (make-string (- 9 (string-length fs)) #\0) fs)])
    (string-append (if neg "-" "") (number->string ip) "." fs)))
(define (A i j)
  (let ([t (fl+ i j)])
    (fl/ 1.0 (fl+ (fl+ (fl/ (fl* t (fl+ t 1.0)) 2.0) i) 1.0))))
(define (au n v w)
  (do ([i 0 (fx+ i 1)]) ((fx= i n))
    (let ([fi (fixnum->flonum i)])
      (let loop ([j 0] [s 0.0])
        (if (fx< j n)
            (loop (fx+ j 1) (fl+ s (fl* (A fi (fixnum->flonum j)) (vector-ref v j))))
            (vector-set! w i s))))))
(define (atu n v w)
  (do ([i 0 (fx+ i 1)]) ((fx= i n))
    (let ([fi (fixnum->flonum i)])
      (let loop ([j 0] [s 0.0])
        (if (fx< j n)
            (loop (fx+ j 1) (fl+ s (fl* (A (fixnum->flonum j) fi) (vector-ref v j))))
            (vector-set! w i s))))))
(define (atau n v w tmp) (au n v tmp) (atu n tmp w))
(define n (let ([a (command-line-arguments)]) (if (null? a) 100 (string->number (car a)))))
(define u (make-vector n 1.0)) (define v (make-vector n 0.0)) (define tmp (make-vector n 0.0))
(do ([i 0 (fx+ i 1)]) ((fx= i 10)) (atau n u v tmp) (atau n v u tmp))
(let loop ([i 0] [vbv 0.0] [vv 0.0])
  (if (fx< i n)
      (loop (fx+ i 1) (fl+ vbv (fl* (vector-ref u i) (vector-ref v i))) (fl+ vv (fl* (vector-ref v i) (vector-ref v i))))
      (begin (display (fmt9 (flsqrt (fl/ vbv vv)))) (newline))))
