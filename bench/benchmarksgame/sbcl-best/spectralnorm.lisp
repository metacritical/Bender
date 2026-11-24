;;; AI-authored SBCL translation of bench/benchmarksgame/spectralnorm.ben.
;;; Entry point: CL-USER::GAME-MAIN, invoked explicitly with integer N.
;;; Best-arm AI-authored specialization uses unboxed double-float arrays.

(in-package #:cl-user)

(declaim (optimize (speed 3) (safety 0) (debug 0)))

(declaim (inline spectralnorm-a))

(defun spectralnorm-a (i j)
  (declare (type fixnum i j)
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
  (declare (type fixnum n)
           (type (simple-array double-float (*)) v w))
  (dotimes (i n w)
    (let ((s 0.0d0))
      (declare (type double-float s))
      (dotimes (j n)
        (incf s (* (spectralnorm-a i j)
                   (the double-float (aref v j)))))
      (setf (aref w i) s))))

(defun spectralnorm-atu (n v w)
  (declare (type fixnum n)
           (type (simple-array double-float (*)) v w))
  (dotimes (i n w)
    (let ((s 0.0d0))
      (declare (type double-float s))
      (dotimes (j n)
        (incf s (* (spectralnorm-a j i)
                   (the double-float (aref v j)))))
      (setf (aref w i) s))))

(defun spectralnorm-atau (n v w tmp)
  (declare (type fixnum n)
           (type (simple-array double-float (*)) v w tmp))
  (spectralnorm-au n v tmp)
  (spectralnorm-atu n tmp w))

(defun game-main (n)
  "Run spectral norm for integer N and print the benchmark result."
  (declare (type fixnum n))
  (let ((u (make-array n :element-type 'double-float :initial-element 1.0d0))
        (v (make-array n :element-type 'double-float :initial-element 0.0d0))
        (tmp (make-array n :element-type 'double-float :initial-element 0.0d0)))
    (dotimes (i 10)
      (declare (ignore i))
      (spectralnorm-atau n u v tmp)
      (spectralnorm-atau n v u tmp))
    (let ((v-bv 0.0d0)
          (vv 0.0d0))
      (declare (type double-float v-bv vv))
      (dotimes (i n)
        (incf v-bv (* (the double-float (aref u i))
                      (the double-float (aref v i))))
        (incf vv (* (the double-float (aref v i))
                    (the double-float (aref v i)))))
      (format t "~,9f~%" (sqrt (/ v-bv vv))))))
