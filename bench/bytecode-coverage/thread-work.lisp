;;; SBCL peers for the five existing startup, prime and Fibonacci workloads.
;;; Each compute case creates and joins the specified number of OS threads.
;;; AI-authored by OpenAI GPT-6.2 Astra.
(defpackage #:thread-work (:use #:cl))
(in-package #:thread-work)

(defun odd-prime-p (n)
  (declare (type (integer 3 2000000) n))
  (loop for divisor of-type fixnum from 3 by 2
        while (<= (* divisor divisor) n)
        never (zerop (mod n divisor))))

(defun count-shard (id workers)
  (loop for n from (+ 3 (* 2 id)) below 2000000 by (* 2 workers)
        count (odd-prime-p n)))

(defun fib (n)
  (if (< n 2) n (+ (fib (- n 1)) (fib (- n 2)))))

(defun fib-shard (id workers)
  (declare (ignore id))
  (loop repeat (floor 24 workers) sum (fib 30)))

(defun hello () (write-line "hello"))

(defun run-workers (work workers)
  (assert (and (plusp workers) (zerop (mod 24 workers))))
  (let* ((primes (string= work "primes"))
         (job (cond (primes #'count-shard) ((string= work "fib") #'fib-shard)
                    (t (error "Unknown workload: ~a" work))))
         (threads (loop for id below workers collect
                        (let ((shard id))
                          (sb-thread:make-thread (lambda () (funcall job shard workers)))))))
    (format t "~d~%" (+ (if primes 1 0) (loop for th in threads sum (sb-thread:join-thread th))))))
