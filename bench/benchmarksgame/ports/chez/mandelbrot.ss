; AI-authored (agent-generated) single-threaded port of the Benchmarks Game program; same algorithm and FP operation order as bench/benchmarksgame/''mandelbrot.ben.
; Run: chez --script mandelbrot.ss N
(import (chezscheme))
(define max-iter 50)
(define (mandel-iter cr ci)
  (let loop ([zi 0.0] [zr 0.0] [i 0])
    (if (fx< i max-iter)
        (let* ([zr2 (fl* zr zr)] [zi2 (fl* zi zi)]
               [zi (fl+ (fl* 2.0 (fl* zr zi)) ci)]
               [zr (fl+ (fl- zr2 zi2) cr)])
          (if (fl> (fl+ (fl* zr zr) (fl* zi zi)) 4.0) i (loop zi zr (fx+ i 1))))
        i)))
(define n (let ([a (command-line-arguments)]) (if (null? a) 200 (string->number (car a)))))
(define out (current-output-port))
(define bout (standard-output-port (buffer-mode block)))
(define (put-str s) (for-each (lambda (c) (put-u8 bout (char->integer c))) (string->list s)))
(put-str "P4\n")
(put-str (string-append (number->string n) " " (number->string n) "\n"))
(define fn (fixnum->flonum n))
(do ([y 0 (fx+ y 1)]) ((fx= y n))
  (let ([ci (fl- (fl/ (fl* 2.0 (fixnum->flonum y)) fn) 1.0)])
    (let loop ([x 0] [byte 0] [bits 0])
      (if (fx< x n)
          (let* ([cr (fl- (fl/ (fl* 2.0 (fixnum->flonum x)) fn) 1.5)]
                 [byte (fxsll byte 1)]
                 [byte (if (fx= (mandel-iter cr ci) max-iter) (fxlogor byte 1) byte)]
                 [bits (fx+ bits 1)])
            (if (fx= bits 8)
                (begin (put-u8 bout byte) (loop (fx+ x 1) 0 0))
                (loop (fx+ x 1) byte bits)))
          (when (fx> bits 0)
            (put-u8 bout (fxlogand 255 (fxsll byte (fx- 8 bits)))))))))
(flush-output-port bout)
