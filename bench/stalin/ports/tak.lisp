;; AI-authored SBCL port of the public-domain Stalin tak.sc.
(defun tak (x y z)
  (declare (type fixnum x y z))
  (if (< y x)
      (tak (tak (1- x) y z) (tak (1- y) z x) (tak (1- z) x y))
      z))

(dotimes (i 1000)
  (format t "~d~%" (tak 18 12 6)))
