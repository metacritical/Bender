;;; AI-authored SBCL translation of bench/benchmarksgame/mandelbrot.ben.
;;; Entry point: CL-USER::GAME-MAIN, invoked explicitly with integer N.
;;; The output stream is created inside GAME-MAIN and writes PBM bytes to fd 1.

(in-package #:cl-user)

(declaim (optimize (speed 3) (safety 3)))

(declaim (notinline mandel-iter))
(defun mandel-iter (cr ci)
  (declare (type double-float cr ci)
           (notinline mandel-iter))
  (let ((zi 0.0d0)
        (zr 0.0d0)
        (i 0))
    (declare (type double-float zi zr)
             (type fixnum i))
    (loop while (< i 50) do
      ;; Keep the source operation grouping and update order exactly.
      (let* ((zr2 (* zr zr))
             (zi2 (* zi zi)))
        (setf zi (+ (* 2.0d0 (* zr zi)) ci))
        (setf zr (+ (- zr2 zi2) cr)))
      ;; Escape is checked after each update, including the 50th.
      (when (> (+ (* zr zr) (* zi zi)) 4.0d0)
        (return i))
      (incf i))
    i))

(defun game-main (n)
  "Emit the Mandelbrot PBM for integer N to stdout (file descriptor 1)."
  (declare (type integer n))
  (let* ((row-bytes (ceiling n 8))
         (header (format nil "P4~%~D ~D~%" n n))
         (header-length (length header))
         (payload-length (* n row-bytes))
         (output (make-array (+ header-length payload-length)
                             :element-type '(unsigned-byte 8)))
         (position 0))
    ;; The binary fd stream is deliberately created only at the entry point.
    (let ((stream (sb-sys:make-fd-stream 1
                                         :output t
                                         :element-type '(unsigned-byte 8)
                                         :buffering :full)))
      (declare (type stream stream))
      (loop for index below header-length do
        (setf (aref output position)
              (char-code (char header index)))
        (incf position))
      (dotimes (y n)
        ;; Multiply first, then divide, as in the source benchmark.
        (let ((ci (- (/ (* 2.0d0 y) n) 1.0d0)))
          (declare (type double-float ci))
          (let ((byte 0)
                (bits 0))
            (declare (type (unsigned-byte 8) byte)
                     (type fixnum bits))
            (dotimes (x n)
              (let ((cr (- (/ (* 2.0d0 x) n) 1.5d0)))
                (declare (type double-float cr))
                (setf byte (logior (ash byte 1)
                                   (if (= (mandel-iter cr ci) 50) 1 0))))
              (incf bits)
              (when (= bits 8)
                (setf (aref output position) byte)
                (incf position)
                (setf byte 0 bits 0)))
            ;; Unused low bits of a partial final byte are zero.
            (when (> bits 0)
              (setf (aref output position) (ash byte (- 8 bits)))
              (incf position)))))
      (write-sequence output stream)
      (finish-output stream))
  nil))

(defun recurrence-main (n)
  (declare (type fixnum n))
  (let ((total 0))
    (declare (type fixnum total))
    (dotimes (y n)
      (let ((ci (- (/ (* 2.0d0 y) n) 1.0d0)))
        (declare (type double-float ci))
        (dotimes (x n)
          (let ((cr (- (/ (* 2.0d0 x) n) 1.5d0)))
            (declare (type double-float cr))
            (incf total (mandel-iter cr ci))))))
    (format t "~D~%" total)))
