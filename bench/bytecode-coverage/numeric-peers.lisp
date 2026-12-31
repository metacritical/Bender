;;; Keep the benchmark iteration order, including the last partial group.
;;; AI-authored by OpenAI GPT-6.3 Astra.
(in-package :cl-user)
(declaim (optimize (speed 3) (safety 1) (debug 0)))
(declaim (notinline mandel-iter layout-fixed layout-indexed layout-nested cpu-run))

(defun mandel-iter (cr ci)
  (declare (type double-float cr ci))
  (loop with zr of-type double-float = 0d0
        with zi of-type double-float = 0d0
        for i of-type fixnum from 0
        while (and (< i 255) (< (+ (* zr zr) (* zi zi)) 4d0))
        do (psetf zr (+ (- (* zr zr) (* zi zi)) cr)
                  zi (+ (* 2d0 (* zr zi)) ci))
        finally (return i)))

(defun grid (n)
  (declare (type (integer 0 4096) n))
  (let ((total 0))
    (declare (type fixnum total))
    (dotimes (y n total)
      (dotimes (x n)
        (incf total (the fixnum (mandel-iter (- (/ x 40d0) 2d0) (- (/ y 40d0) 1.5d0))))))))

(defun cpu-run (n)
  ;; All products are positive and below 2^46. This peer uses fixnums.
  (declare (type fixnum n))
  (let ((x 1))
    (declare (type (integer 1 2147483646) x))
    (dotimes (i n x)
      (setf x (rem (* x 16807) 2147483647)))))

(defmacro layout-function (name indexed nested)
  `(defun ,name (n seed)
     (declare (type (integer 0 65536) n) (type double-float seed))
     (let ((a (make-array 2 :element-type 'double-float :initial-contents (list seed 0.25d0)))
           (b (make-array 2 :element-type 'double-float :initial-contents '(0.5d0 0.75d0)))
           (i 0) (key 0))
       (declare (type fixnum i) (type bit key))
       (flet ((update ()
                (let ((other (- 1 key)))
                  (setf (aref a key) (+ (* (aref a key) 0.875d0) (* (aref b key) 0.125d0))
                        (aref b other) (+ (* (aref b other) 0.75d0)
                                          (+ (* (aref a key) 0.125d0) (* i 0.000244140625d0)))
                        (aref b key) (aref a other)
                        (aref a other) (+ (* (aref a other) 0.75d0) (* (aref b other) 0.25d0)))
                  ,@(when indexed '((setf key other)))
                  (incf i))))
         (declare (inline update))
         (loop while (< i n) do
           ,(if nested
                '(let ((end (min n (+ i 4)))) (loop while (< i end) do (update)))
                '(update))))
       (+ (+ (aref a 0) (aref a 1)) (+ (aref b 0) (aref b 1))))))

(layout-function layout-fixed nil nil)
(layout-function layout-indexed t nil)
(layout-function layout-nested t t)

(defun layout-batch (fn n calls)
  (let ((total 0d0))
    (declare (type double-float total))
    (dotimes (i calls)
      (incf total (the double-float (funcall fn n (* (1+ (mod i 16)) 0.125d0)))))
    (format t "~16,'0x~%" (ldb (byte 64 0) (sb-kernel:double-float-bits total)))))
