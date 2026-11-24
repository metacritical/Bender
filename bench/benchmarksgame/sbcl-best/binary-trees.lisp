;;; AI-authored best arm: fixnum recursive tree-check results.
;;;; AI-authored SBCL translation of bench/benchmarksgame/binary-trees.ben.
;;;; Definitions only: callers invoke CL-USER::GAME-MAIN with an integer N.

(in-package #:cl-user)

(declaim (optimize (speed 3) (safety 1) (debug 0)))

(declaim (ftype (function (fixnum) cons) binary-trees-bottom-up-tree)
         (ftype (function (cons) fixnum) binary-trees-item-check))
(defun binary-trees-bottom-up-tree (depth)
  "Construct a perfect tree with one cons allocation per node."
  (declare (type fixnum depth))
  (if (zerop depth)
      (cons nil nil)
      (cons (binary-trees-bottom-up-tree (1- depth))
            (binary-trees-bottom-up-tree (1- depth)))))

(defun binary-trees-item-check (tree)
  (declare (type cons tree))
  (let ((left (car tree)))
    (if left
        (+ 1
           (binary-trees-item-check left)
           (binary-trees-item-check (cdr tree)))
        1)))

(defun game-main (n)
  "Run binary-trees for integer N and print the benchmark result."
  (declare (type fixnum n))
  (let* ((min-depth 4)
         (max-depth (max min-depth n))
         (stretch-depth (1+ max-depth))
         (stretch (binary-trees-bottom-up-tree stretch-depth)))
    (format t "stretch tree of depth ~D~C check: ~D~%"
            stretch-depth #\Tab (binary-trees-item-check stretch))
    ;; Rebinding makes the stretch tree collectible before the timed batches.
    (setf stretch nil)
    (let ((long-lived (binary-trees-bottom-up-tree max-depth)))
      (loop for depth fixnum from min-depth to max-depth by 2 do
        (let ((iterations (ash 1 (+ (- max-depth depth) min-depth)))
              (check 0))
          (declare (type fixnum iterations check))
          (dotimes (i iterations)
            (declare (ignore i))
            (incf check
                  (binary-trees-item-check
                   (binary-trees-bottom-up-tree depth))))
          (format t "~D~C trees of depth ~D~C check: ~D~%"
                  iterations #\Tab depth #\Tab check)))
      (format t "long lived tree of depth ~D~C check: ~D~%"
              max-depth #\Tab (binary-trees-item-check long-lived))))
  (values))
