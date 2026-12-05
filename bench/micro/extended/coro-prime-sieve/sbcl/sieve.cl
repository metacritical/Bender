;;; AI-authored (agent-generated) Common Lisp (SBCL) translation of the coro-prime-sieve benchmark (PLB's
;;; Python/Lua/Go versions: a daisy chain of generators/filters, one per prime found).  SBCL has no coroutines;
;;; each stage is a closure that pulls from its source closure (the same pull dataflow as the Lua coroutine and
;;; Python generator versions).   Usage: app N   (prints N primes)
(declaim (optimize (speed 3) (safety 0) (space 0) (debug 0)))

(defun make-counter ()
  (let ((i 1))
    (declare (type fixnum i))
    (lambda () (incf i))))

(defun make-filter (src prime)
  (declare (type function src) (type fixnum prime))
  (lambda ()
    (loop
      (let ((i (funcall src)))
        (declare (type fixnum i))
        (unless (zerop (rem i prime)) (return i))))))

(defun main ()
  (let* ((args (rest sb-ext:*posix-argv*))
         (n (if args (parse-integer (car (last args))) 1000))
         (ch (make-counter)))
    (declare (type fixnum n) (type function ch))
    (dotimes (k n)
      (let ((prime (funcall ch)))
        (format t "~d~%" prime)
        (setf ch (make-filter ch prime))))))
