;;; AI-authored best-arm copy: unchanged shipped implementation.
;;;; AI-authored SBCL translation of bench/benchmarksgame/fannkuch.ben.
;;;; Definitions only: callers invoke CL-USER::GAME-MAIN with an integer N.

(in-package #:cl-user)

(declaim (optimize (speed 3) (safety 1) (debug 0)))

(declaim (inline fannkuch-count-flips))
(defun fannkuch-count-flips (q perm)
  (declare (type (simple-array fixnum (*)) q perm))
  (let ((n (length q)))
    (declare (type fixnum n))
    (dotimes (i n)
      (setf (aref q i) (aref perm i)))
    (let ((flips 0)
          (k (aref q 0)))
      (declare (type fixnum flips k))
      (loop while (/= k 0) do
        (let ((i 0) (j k))
          (declare (type fixnum i j))
          (loop while (< i j) do
            (let ((value (aref q i)))
              (setf (aref q i) (aref q j)
                    (aref q j) value))
            (incf i)
            (decf j)))
        (incf flips)
        (setf k (aref q 0)))
      flips)))

(defun fannkuch-core (perm count q n)
  (declare (type (simple-array fixnum (*)) perm count q)
           (type fixnum n))
  (dotimes (i n)
    (setf (aref perm i) i))
  (let ((max-flips 0)
        (sign 1)
        (checksum 0)
        (r n)
        (running t))
    (declare (type fixnum max-flips sign checksum r))
    (loop while running do
      (loop while (/= r 1) do
        (setf (aref count (1- r)) r)
        (decf r))
      (let ((flips (fannkuch-count-flips q perm)))
        (declare (type fixnum flips))
        (when (> flips max-flips)
          (setf max-flips flips))
        (incf checksum (* sign flips)))
      (let ((generated nil))
        (loop while (and (not generated) running) do
          (if (= r n)
              (setf generated t
                    running nil)
              (let ((p0 (aref perm 0)))
                (declare (type fixnum p0))
                (let ((i 0))
                  (declare (type fixnum i))
                  (loop while (< i r) do
                    (setf (aref perm i) (aref perm (1+ i)))
                    (incf i)))
                (setf (aref perm r) p0)
                (decf (aref count r))
                (if (> (aref count r) 0)
                    (setf generated t)
                    (incf r))))))
      (setf sign (- sign)))
    (values checksum max-flips)))

(defun game-main (n)
  "Run fannkuch-redux for integer N and print checksum and maximum flips."
  (declare (type integer n))
  (let* ((perm (make-array n :element-type 'fixnum :initial-element 0))
         (count (make-array n :element-type 'fixnum :initial-element 0))
         (q (make-array n :element-type 'fixnum :initial-element 0)))
    (multiple-value-bind (checksum max-flips) (fannkuch-core perm count q n)
      (format t "~D~%Pfannkuchen(~D) = ~D~%" checksum n max-flips)))
  (values))
