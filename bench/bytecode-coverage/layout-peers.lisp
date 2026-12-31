;;; Independent SBCL peers for the tree, vector and closure checks.
;;; AI-authored by OpenAI GPT-6.3 Astra.
(in-package :cl-user)
(declaim (optimize (speed 3) (safety 1) (debug 0)))

(defstruct (node (:constructor pair-record (left right))) left right)

(defun pair-table (left right)
  (let ((node (make-hash-table :test 'eq :size 2)))
    (setf (gethash :left node) left (gethash :right node) right)
    node))

(defmacro tree-pair (build walk constructor type left right)
  `(progn
     (defun ,build (depth)
       (declare (type (integer 0 19) depth))
       (if (zerop depth)
           (,constructor nil nil)
           (,constructor (,build (1- depth)) (,build (1- depth)))))
     (defun ,walk (node)
       (declare (type ,type node))
       (if ,left
           (+ 1 (the fixnum (,walk ,left)) (the fixnum (,walk ,right)))
           1))))

(tree-pair build-record walk-record pair-record node
           (node-left node) (node-right node))
(tree-pair build-array walk-array vector simple-vector
           (svref node 0) (svref node 1))
(tree-pair build-table walk-table pair-table hash-table
           (gethash :left node) (gethash :right node))

(defstruct (xyz (:constructor xyz (x y z)))
  (x 0d0 :type double-float) (y 0d0 :type double-float) (z 0d0 :type double-float))

(defun xyz-table (x y z)
  (let ((table (make-hash-table :test 'eq :size 3)))
    (setf (gethash :x table) x (gethash :y table) y (gethash :z table) z)
    table))

;;; Preserve the original order: three velocity updates followed by three
;;; position updates. The array variant uses a generic vector of numbers.
(defmacro oscillator (name type)
  (labels ((at (obj i)
             (ecase type
               (xyz `(,(nth i '(xyz-x xyz-y xyz-z)) ,obj))
               (simple-vector `(svref ,obj ,i))
               (hash-table `(gethash ,(nth i '(:x :y :z)) ,obj))))
           (updates (dst src op scale)
             (loop for i below 3
                   collect `(setf ,(at dst i)
                                  (,op (the double-float ,(at dst i))
                                       (* ,scale (the double-float ,(at src i))))))))
    `(defun ,name (p v n)
       (declare (type ,type p v) (type fixnum n))
       (dotimes (i n)
         ,@(updates 'v 'p '- 0.001d0)
         ,@(updates 'p 'v '+ 0.01d0))
       (list ,@(loop for i below 3 collect (at 'p i))))))

(oscillator step-record xyz)
(oscillator step-array simple-vector)
(oscillator step-table hash-table)

(defun make-capturing-loop (bias)
  (declare (type double-float bias))
  (lambda (n)
    (declare (type fixnum n))
    (let ((sum 0d0))
      (dotimes (i n sum)
        (incf sum (+ i bias))))))

(defun closure-load (n rounds)
  (declare (type fixnum n rounds))
  (let ((left (make-capturing-loop 3d0))
        (right (make-capturing-loop 7d0))
        (total 0d0))
    (assert (and (not (eq left right)) (= 7 (funcall left 2))
                 (= 15 (funcall right 2)) (= 7 (funcall left 2))))
    (dotimes (r rounds (truncate total))
      (incf total (funcall left n))
      (incf total (funcall right n)))))
