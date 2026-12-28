;; AI-authored Chez Scheme port of the JuliaLang/Microbenchmarks eight-row suite.
(import (chezscheme))

(define (require-result name ok?)
  (unless ok? (assertion-violation 'chez-warm "incorrect benchmark result" name)))

(define (elapsed-ms start end)
  (let ([elapsed (time-difference end start)])
    (+ (* 1000.0 (time-second elapsed)) (* 0.000001 (time-nanosecond elapsed)))))

(define (run-row name work valid? check-only?)
  (require-result name (valid? (work)))  ; one untimed warm-up / full-size check
  (if check-only?
      (printf "chez-check,~a,ok\n" name)
      (let measure ([remaining 5] [best +inf.0])
        (if (fxzero? remaining)
            (printf "chez,~a,~a\n" name best)
            (let* ([start (current-time 'time-monotonic)]
                   [result (work)]
                   [end (current-time 'time-monotonic)])
              (require-result name (valid? result))
              (measure (fx- remaining 1) (min best (elapsed-ms start end))))))))

(define (fib n)
  (if (fx< n 2) n (fx+ (fib (fx- n 1)) (fib (fx- n 2)))))

(define (parse-integers)
  (do ([i 0 (fx+ i 1)])
      ((fx= i 1000) i)
    (let* ([n (random 4294967296)]
           [s (number->string n 16)])
      (require-result 'parse_integers (eqv? n (string->number s 16))))))

(define (escape-count cr ci)
  (let loop ([zr cr] [zi ci] [n 0])
    (let ([rr (fl* zr zr)] [ii (fl* zi zi)])
      (if (or (fx= n 80) (fl> (fl+ rr ii) 4.0))
          n
          (loop (fl+ (fl- rr ii) cr)
                (fl+ (fl* (fl* 2.0 zr) zi) ci)
                (fx+ n 1))))))

(define (mandelbrot)
  (do ([y -10 (fx+ y 1)] [total 0])
      ((fx> y 10) total)
    (let ([ci (fl/ (fixnum->flonum y) 10.0)])
      (do ([x -20 (fx+ x 1)])
          ((fx> x 5))
        (let ([cr (fl/ (fixnum->flonum x) 10.0)])
          (set! total (fx+ total (escape-count cr ci))))))))

(define (quicksort! keys first last)
  (let sort ([lo first] [hi last])
    (when (fx< lo hi)
      (let ([pivot (flvector-ref keys (fxsra (fx+ lo hi) 1))])
        (let partition ([left lo] [right hi])
          (if (fx> left right)
              (begin (sort lo right) (sort left hi))
              (let ([i (let scan ([i left])
                         (if (fl< (flvector-ref keys i) pivot) (scan (fx+ i 1)) i))]
                    [j (let scan ([j right])
                         (if (fl> (flvector-ref keys j) pivot) (scan (fx- j 1)) j))])
                (if (fx<= i j)
                    (let ([value (flvector-ref keys i)])
                      (flvector-set! keys i (flvector-ref keys j))
                      (flvector-set! keys j value)
                      (partition (fx+ i 1) (fx- j 1)))
                    (begin (sort lo j) (sort i hi))))))))))

(define (uniform-vector length)
  (let ([result (make-flvector length)])
    (do ([i 0 (fx+ i 1)])
        ((fx= i length) result)
      (flvector-set! result i (random 1.0)))))

(define (sort-random)
  (let* ([seed (random-seed)] [keys (uniform-vector 5000)])
    (quicksort! keys 0 4999)
    (cons seed keys)))

(define (sorted-random? result)
  ;; Replay the input outside timing and preserve the benchmark stream.
  (let ([keys (cdr result)] [expected (make-vector 5000)])
    (parameterize ([random-seed (car result)])
      (do ([i 0 (fx+ i 1)])
          ((fx= i 5000))
        (vector-set! expected i (random 1.0))))
    (vector-sort! fl< expected)
    (let loop ([i 0])
      (or (fx= i 5000)
          (and (fl= (flvector-ref keys i) (vector-ref expected i))
               (loop (fx+ i 1)))))))

(define (pi-sum)
  (let ([sums (make-flvector 500 0.0)])
    (do ([pass 0 (fx+ pass 1)])
        ((fx= pass 500) sums)
      (let loop ([k 1] [sum 0.0])
        (if (fx> k 10000)
            (flvector-set! sums pass sum)
            (loop (fx+ k 1) (fl+ sum (fl/ 1.0 (fixnum->flonum (fx* k k))))))))))

(define (near? value expected tolerance)
  (fl< (flabs (fl- value expected)) tolerance))

(define (pi-sums-valid? values)
  (let loop ([i 0])
    (or (fx= i 500)
        (and (near? (flvector-ref values i) 1.644834071848065 1e-12)
             (loop (fx+ i 1))))))

;; Contiguous row dot products; a and bt are A and transposed B.
(define (row-products a bt rows cols inner)
  (let ([result (make-flvector (fx* rows cols))])
    (do ([i 0 (fx+ i 1)])
        ((fx= i rows) result)
      (do ([j 0 (fx+ j 1)])
          ((fx= j cols))
        (let ([a-base (fx* i inner)] [b-base (fx* j inner)])
          (let dot ([k 0] [sum 0.0])
            (if (fx= k inner)
                (flvector-set! result (fx+ (fx* i cols) j) sum)
                (dot (fx+ k 1)
                     (fl+ sum (fl* (flvector-ref a (fx+ a-base k))
                                   (flvector-ref bt (fx+ b-base k))))))))))))

(define (transpose matrix rows cols)
  (let ([result (make-flvector (fx* rows cols))])
    (do ([i 0 (fx+ i 1)])
        ((fx= i rows) result)
      (do ([j 0 (fx+ j 1)])
          ((fx= j cols))
        (flvector-set! result (fx+ (fx* j rows) i)
                       (flvector-ref matrix (fx+ (fx* i cols) j)))))))

(define (matmul a b rows cols inner)
  (row-products a (transpose b inner cols) rows cols inner))

(define (trace-gram-fourth matrix rows cols)
  (let* ([mt (transpose matrix rows cols)]
         [gram (row-products mt mt cols cols rows)]
         [square (matmul gram gram cols cols cols)]
         [fourth (matmul square square cols cols cols)])
    (do ([i 0 (fx+ i 1)]
         [trace 0.0 (fl+ trace (flvector-ref fourth (fx+ (fx* i cols) i)))])
        ((fx= i cols) trace))))

(define (normal-generator)
  ;; Polar Box–Muller with a cached second variate.
  (let ([spare #f])
    (lambda ()
      (if spare
          (let ([value spare]) (set! spare #f) value)
          (let draw ()
            (let* ([u (fl- (fl* 2.0 (random 1.0)) 1.0)]
                   [v (fl- (fl* 2.0 (random 1.0)) 1.0)]
                   [s (fl+ (fl* u u) (fl* v v))])
              (if (and (fl> s 0.0) (fl< s 1.0))
                  (let ([scale (flsqrt (fl/ (fl* -2.0 (fllog s)) s))])
                    (set! spare (fl* v scale))
                    (fl* u scale))
                  (draw))))))))

(define (normal-matrix normal)
  (let ([block (make-flvector 25)])
    (do ([i 0 (fx+ i 1)])
        ((fx= i 25) block)
      (flvector-set! block i (normal)))))

(define (copy-block! block matrix columns row col)
  (do ([i 0 (fx+ i 1)])
      ((fx= i 5))
    (do ([j 0 (fx+ j 1)])
        ((fx= j 5))
      (flvector-set! matrix (fx+ (fx* (fx+ row i) columns) (fx+ col j))
                     (flvector-ref block (fx+ (fx* i 5) j))))))

(define (matrix-observations a b c d)
  (let ([p (make-flvector 100)] [q (make-flvector 100)])
    (copy-block! a p 20 0 0)
    (copy-block! b p 20 0 5)
    (copy-block! c p 20 0 10)
    (copy-block! d p 20 0 15)
    (copy-block! a q 10 0 0)
    (copy-block! b q 10 0 5)
    (copy-block! c q 10 5 0)
    (copy-block! d q 10 5 5)
    (values (trace-gram-fourth p 5 20) (trace-gram-fourth q 10 10))))

(define (coefficient-of-variation values)
  (let* ([n (flvector-length values)]
         [total (do ([i 0 (fx+ i 1)] [sum 0.0 (fl+ sum (flvector-ref values i))])
                    ((fx= i n) sum))]
         [mean (fl/ total (fixnum->flonum n))]
         [squared (do ([i 0 (fx+ i 1)] [sum 0.0])
                      ((fx= i n) sum)
                    (let ([delta (fl- (flvector-ref values i) mean)])
                      (set! sum (fl+ sum (fl* delta delta)))))])
    (fl/ (flsqrt (fl/ squared (fixnum->flonum (fx- n 1)))) mean)))

(define (matrix-statistics)
  (let ([v (make-flvector 1000)] [w (make-flvector 1000)] [normal (normal-generator)])
    (do ([i 0 (fx+ i 1)])
        ((fx= i 1000) (cons (coefficient-of-variation v) (coefficient-of-variation w)))
      (let-values ([(p q) (matrix-observations (normal-matrix normal) (normal-matrix normal)
                                               (normal-matrix normal) (normal-matrix normal))])
        (flvector-set! v i p)
        (flvector-set! w i q)))))

(define (statistics-valid? result)
  (and (fl> (car result) 0.5) (fl< (car result) 1.0)
       (fl> (cdr result) 0.5) (fl< (cdr result) 1.0)))

(define matrix-size 1000)

(define (matrix-multiply)
  (let* ([length (fx* matrix-size matrix-size)]
         [a (uniform-vector length)]
         [b (uniform-vector length)])
    (vector a b (matmul a b matrix-size matrix-size matrix-size))))

(define (matrix-vector matrix x n)
  (let ([result (make-flvector n)])
    (do ([i 0 (fx+ i 1)])
        ((fx= i n) result)
      (let loop ([j 0] [sum 0.0])
        (if (fx= j n)
            (flvector-set! result i sum)
            (loop (fx+ j 1)
                  (fl+ sum (fl* (flvector-ref matrix (fx+ (fx* i n) j))
                                (flvector-ref x j)))))))))

(define (product-valid? matrices)
  ;; Check every row via (AB)x = A(Bx), outside the measured interval.
  (let* ([n matrix-size]
         [weights (make-flvector n)]
         [a (vector-ref matrices 0)]
         [b (vector-ref matrices 1)]
         [product (vector-ref matrices 2)])
    (do ([i 0 (fx+ i 1)])
        ((fx= i n))
      (flvector-set! weights i (fl+ 1.0 (fl/ (fixnum->flonum i) (fixnum->flonum n)))))
    (let ([actual (matrix-vector product weights n)]
          [expected (matrix-vector a (matrix-vector b weights n) n)])
      (let loop ([i 0])
        (or (fx= i n)
            (and (near? (flvector-ref actual i) (flvector-ref expected i) 1e-6)
                 (loop (fx+ i 1))))))))

(define print-count 100000)

(define (write-lines port)
  (do ([i 1 (fx+ i 1)])
      ((fx> i print-count) (fx- i 1))
    (fprintf port "~d ~d\n" i (fx+ i 1))))

(define (print-to-file)
  (call-with-port (open-file-output-port "/dev/null" (file-options no-create no-fail no-truncate)
                                        (buffer-mode block) (native-transcoder))
                  write-lines))

(define (print-format-valid?)
  ;; Observe the same formatter without changing the timed /dev/null writes.
  (let* ([output (call-with-string-output-port write-lines)]
         [port (open-string-input-port output)])
    (let loop ([i 1])
      (if (fx> i print-count)
          (and (eof-object? (get-line port))
               (char=? (string-ref output (fx- (string-length output) 1)) #\newline))
          (and (equal? (get-line port) (string-append (number->string i) " " (number->string (fx+ i 1))))
               (loop (fx+ i 1)))))))

(define (check-kernel-fixtures)
  (let ([keys (flvector 3.0 1.0 3.0 0.0 -1.0 1.0)])
    (quicksort! keys 0 5)
    (require-result 'quicksort-fixture (equal? keys (flvector -1.0 0.0 1.0 1.0 3.0 3.0))))
  (require-result 'matrix-product-fixture
    (equal? (matmul (flvector 1.0 2.0 3.0 4.0 5.0 6.0)
                    (flvector 7.0 8.0 9.0 10.0 11.0 12.0) 2 2 3)
            (flvector 58.0 64.0 139.0 154.0)))
  (let ([a (make-flvector 25)] [b (make-flvector 25)]
        [c (make-flvector 25)] [d (make-flvector 25)])
    (flvector-set! a 0 1.0)
    (flvector-set! b 0 2.0)
    (flvector-set! c 0 3.0)
    (flvector-set! d 0 4.0)
    (let-values ([(p q) (matrix-observations a b c d)])
      ;; P has one nonzero row of norm squared 30. Q's nonzero block
      ;; [[1,2],[3,4]] has Gram trace 30 and determinant 4.
      (require-result 'matrix-statistics-fixture (and (fl= p 810000.0) (fl= q 795632.0))))))

(define (main args)
  (unless (or (null? args) (equal? args '("--check")))
    (assertion-violation 'chez-warm "expected no arguments or --check" args))
  (let ([check-only? (not (null? args))])
    (random-seed 1776)
    (check-kernel-fixtures)
    (run-row 'recursion_fibonacci (lambda () (fib 20)) (lambda (n) (fx= n 6765)) check-only?)
    (run-row 'parse_integers parse-integers (lambda (n) (fx= n 1000)) check-only?)
    (run-row 'userfunc_mandelbrot mandelbrot (lambda (n) (fx= n 14791)) check-only?)
    (run-row 'recursion_quicksort sort-random sorted-random? check-only?)
    (run-row 'iteration_pi_sum pi-sum pi-sums-valid? check-only?)
    (run-row 'matrix_statistics matrix-statistics statistics-valid? check-only?)
    (run-row 'matrix_multiply matrix-multiply product-valid? check-only?)
    (require-result 'print-format (print-format-valid?))
    (run-row 'print_to_file print-to-file (lambda (n) (fx= n print-count)) check-only?)))

(main (cdr (command-line)))
