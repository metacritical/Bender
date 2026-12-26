;; AI-authored port of Stalin benchmarks/integ.sc.
(defun integrate-1d (lower upper f)
  (declare (double-float lower upper) (function f))
  (let ((d (/ (- upper lower) 8.0d0)))
    (* (+ (* (funcall f lower) 0.5d0)
          (funcall f (+ lower d))
          (funcall f (+ lower (* 2.0d0 d)))
          (funcall f (+ lower (* 3.0d0 d)))
          (funcall f (+ lower (* 4.0d0 d)))
          (funcall f (- upper (* 3.0d0 d)))
          (funcall f (- upper (* 2.0d0 d)))
          (funcall f (- upper d))
          (* (funcall f upper) 0.5d0))
       d)))

(defun integrate-2d (x0 x1 y0 y1 f)
  (integrate-1d y0 y1
                (lambda (y)
                  (integrate-1d x0 x1 (lambda (x) (funcall f x y))))))

(defun numeric-total (n)
  (let ((total 0.0d0))
    (loop for i from 1 to n do
      (incf total (integrate-2d 0.0d0 (* i 1.0d0) 0.0d0 (* i 2.0d0)
                               (lambda (x y) (* x y)))))
    total))

(defun analytical-total (n)
  (let ((total 0.0d0))
    (loop for i from 1 to n do
      (let ((square (* (* i i) 1.0d0)))
        (incf total (* square square))))
    total))

(defun summed-error (n)
  (let ((total 0.0d0))
    (loop for i from 1 to n do
      (let ((error (- (numeric-total i) (analytical-total i))))
        (incf total (* error error))))
    total))

(format t "~,1f~%" (summed-error 1000))
