;;; AI-authored SBCL translation of bench/benchmarksgame/spectralnorm.ben.
;;; Entry point: CL-USER::GAME-MAIN, invoked explicitly with integer N.
;;; Vectors deliberately use boxed double-floats (general/simple vectors),
;;; matching the source benchmark's ordinary array semantics.

(in-package #:cl-user)

(declaim (optimize (speed 3) (safety 3)))

(defun spectralnorm-a (i j)
  (declare (type integer i j)
           (inline spectralnorm-a))
  ;; The Bender source's :double hint makes these operands double-valued.
  (let* ((di (coerce i 'double-float))
         (dj (coerce j 'double-float))
         (t-value (+ di dj)))
    (/ 1.0d0
       (+ (/ (* t-value (+ t-value 1.0d0)) 2.0d0)
          di
          1.0d0))))

(defun spectralnorm-au (n v w)
  (declare (type integer n)
           (type simple-vector v w))
  (dotimes (i n w)
    (let ((s 0.0d0))
      (declare (type double-float s))
      (dotimes (j n)
        (incf s (* (spectralnorm-a i j)
                   (the double-float (svref v j)))))
      (setf (svref w i) s))))

(defun spectralnorm-atu (n v w)
  (declare (type integer n)
           (type simple-vector v w))
  (dotimes (i n w)
    (let ((s 0.0d0))
      (declare (type double-float s))
      (dotimes (j n)
        (incf s (* (spectralnorm-a j i)
                   (the double-float (svref v j)))))
      (setf (svref w i) s))))

(defun spectralnorm-atau (n v w tmp)
  (declare (type integer n)
           (type simple-vector v w tmp))
  (spectralnorm-au n v tmp)
  (spectralnorm-atu n tmp w))

(defun game-main (n)
  "Run spectral norm for integer N and print the benchmark result."
  (declare (type integer n))
  ;; No ELEMENT-TYPE is specified intentionally: these are ordinary vectors
  ;; containing boxed double-floats, rather than specialized unboxed arrays.
  (let ((u (make-array n :initial-element 1.0d0))
        (v (make-array n :initial-element 0.0d0))
        (tmp (make-array n :initial-element 0.0d0)))
    (dotimes (i 10)
      (declare (ignore i))
      (spectralnorm-atau n u v tmp)
      (spectralnorm-atau n v u tmp))
    (let ((v-bv 0.0d0)
          (vv 0.0d0))
      (declare (type double-float v-bv vv))
      (dotimes (i n)
        (incf v-bv (* (the double-float (svref u i))
                      (the double-float (svref v i))))
        (incf vv (* (the double-float (svref v i))
                    (the double-float (svref v i)))))
      (format t "~,9f~%" (sqrt (/ v-bv vv))))))
