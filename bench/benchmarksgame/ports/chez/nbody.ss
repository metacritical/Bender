; AI-authored (agent-generated) single-threaded port of the Benchmarks Game program; same algorithm and FP operation order as bench/benchmarksgame/''nbody.ben.
; Run: chez --script nbody.ss N   (plain vectors of flonums, like the .ben arrays)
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
(define pi 3.141592653589793)
(define solar-mass (fl* (fl* 4.0 pi) pi))
(define days 365.24)
(define dt 0.01)
(define init
  (vector
   (vector 0.0 0.0 0.0 0.0 0.0 0.0 solar-mass)
   (vector 4.8414314424647209 -1.16032004402742839 -0.103622044471123109
           (fl* 1.66007664274403694e-3 days) (fl* 7.69901118419740425e-3 days) (fl* -6.90460016972063023e-5 days)
           (fl* 9.54791938424326609e-4 solar-mass))
   (vector 8.34336671824457987 4.12479856412430479 -0.403523417114321381
           (fl* -2.76742510726862411e-3 days) (fl* 4.99852801234917238e-3 days) (fl* 2.30417297573763929e-5 days)
           (fl* 2.85885980666130812e-4 solar-mass))
   (vector 12.894369562139131 -15.1111514016986312 -0.223307578892655734
           (fl* 2.96460137564761618e-3 days) (fl* 2.37847173959480950e-3 days) (fl* -2.96589568540237556e-5 days)
           (fl* 4.36624404335156298e-5 solar-mass))
   (vector 15.3796971148509165 -25.9193146099879641 0.179258772950371181
           (fl* 2.68067772490389322e-3 days) (fl* 1.62824170038242295e-3 days) (fl* -9.51592254519715870e-5 days)
           (fl* 5.15138902046611451e-5 solar-mass))))
(define (mk k) (let ([a (make-vector 5 0.0)])
  (do ([i 0 (fx+ i 1)]) ((fx= i 5) a) (vector-set! a i (vector-ref (vector-ref init i) k)))))
(define xs (mk 0)) (define ys (mk 1)) (define zs (mk 2))
(define vxs (mk 3)) (define vys (mk 4)) (define vzs (mk 5)) (define ms (mk 6))
(define-syntax vr (syntax-rules () [(_ v i) (vector-ref v i)]))
(define-syntax vs (syntax-rules () [(_ v i x) (vector-set! v i x)]))
(define (offset-momentum)
  (let loop ([i 0] [px 0.0] [py 0.0] [pz 0.0])
    (if (fx< i 5)
        (loop (fx+ i 1) (fl+ px (fl* (vr vxs i) (vr ms i))) (fl+ py (fl* (vr vys i) (vr ms i)))
              (fl+ pz (fl* (vr vzs i) (vr ms i))))
        (begin (vs vxs 0 (fl- 0.0 (fl/ px solar-mass)))
               (vs vys 0 (fl- 0.0 (fl/ py solar-mass)))
               (vs vzs 0 (fl- 0.0 (fl/ pz solar-mass)))))))
(define (advance dt)
  (do ([i 0 (fx+ i 1)]) ((fx= i 5))
    (do ([j (fx+ i 1) (fx+ j 1)]) ((fx= j 5))
      (let* ([dx (fl- (vr xs i) (vr xs j))] [dy (fl- (vr ys i) (vr ys j))] [dz (fl- (vr zs i) (vr zs j))]
             [dsq (fl+ (fl+ (fl* dx dx) (fl* dy dy)) (fl* dz dz))]
             [mag (fl/ dt (fl* dsq (flsqrt dsq)))])
        (vs vxs i (fl- (vr vxs i) (fl* (fl* dx (vr ms j)) mag)))
        (vs vys i (fl- (vr vys i) (fl* (fl* dy (vr ms j)) mag)))
        (vs vzs i (fl- (vr vzs i) (fl* (fl* dz (vr ms j)) mag)))
        (vs vxs j (fl+ (vr vxs j) (fl* (fl* dx (vr ms i)) mag)))
        (vs vys j (fl+ (vr vys j) (fl* (fl* dy (vr ms i)) mag)))
        (vs vzs j (fl+ (vr vzs j) (fl* (fl* dz (vr ms i)) mag))))))
  (do ([i 0 (fx+ i 1)]) ((fx= i 5))
    (vs xs i (fl+ (vr xs i) (fl* dt (vr vxs i))))
    (vs ys i (fl+ (vr ys i) (fl* dt (vr vys i))))
    (vs zs i (fl+ (vr zs i) (fl* dt (vr vzs i))))))
(define (energy)
  (let loop ([i 0] [e 0.0])
    (if (fx= i 5) e
        (let ([e (fl+ e (fl* (fl* 0.5 (vr ms i))
                             (fl+ (fl+ (fl* (vr vxs i) (vr vxs i)) (fl* (vr vys i) (vr vys i)))
                                  (fl* (vr vzs i) (vr vzs i)))))])
          (let jl ([j (fx+ i 1)] [e e])
            (if (fx= j 5) (loop (fx+ i 1) e)
                (let ([dx (fl- (vr xs i) (vr xs j))] [dy (fl- (vr ys i) (vr ys j))] [dz (fl- (vr zs i) (vr zs j))])
                  (jl (fx+ j 1)
                      (fl- e (fl/ (fl* (vr ms i) (vr ms j))
                                  (flsqrt (fl+ (fl+ (fl* dx dx) (fl* dy dy)) (fl* dz dz)))))))))))))
(define n (let ([a (command-line-arguments)]) (if (null? a) 1000 (string->number (car a)))))
(offset-momentum)
(display (fmt9 (energy))) (newline)
(do ([s 0 (fx+ s 1)]) ((fx= s n)) (advance dt))
(display (fmt9 (energy))) (newline)
