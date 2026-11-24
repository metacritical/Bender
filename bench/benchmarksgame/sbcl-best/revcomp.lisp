;;; AI-authored best-arm reverse complement; buffered binary stdin and stdout.
(in-package #:cl-user)
(declaim (optimize (speed 3) (safety 0) (debug 0)))

(defun rc-read-bytes ()
  (let ((stream (sb-sys:make-fd-stream 0 :input t :element-type '(unsigned-byte 8) :auto-close nil))
        (result (make-array 0 :element-type '(unsigned-byte 8) :adjustable t :fill-pointer 0))
        (chunk (make-array 65536 :element-type '(unsigned-byte 8))))
    (loop for n fixnum = (read-sequence chunk stream)
          while (plusp n) do
            (loop for i fixnum below n do (vector-push-extend (aref chunk i) result)))
    (coerce result '(simple-array (unsigned-byte 8) (*)))))

(declaim (type (simple-array (unsigned-byte 8) (*)) *rc-table*))
(defparameter *rc-table*
  (let ((table (make-array 256 :element-type '(unsigned-byte 8))))
    (dotimes (i 256) (setf (aref table i) i))
    (loop for a across "ACGTUMRWSYKVHDBNacgtumrwsykvhdbn"
          for b across "TGCAAKYWSRMBDHVNTGCAAKYWSRMBDHVN"
          do (setf (aref table (char-code a)) (char-code b)))
    table))

(defun game-main ()
  (let* ((data (rc-read-bytes))
         (n (length data))
         (out (make-array 0 :element-type '(unsigned-byte 8) :adjustable t :fill-pointer 0))
         (bases (make-array 0 :element-type '(unsigned-byte 8) :adjustable t :fill-pointer 0))
         (active nil))
    (declare (type (simple-array (unsigned-byte 8) (*)) data)
             (type fixnum n))
    (labels ((emit-bases ()
               (when active
                 (loop for i fixnum downfrom (1- (length bases)) to 0
                       for col fixnum from 1 do
                   (vector-push-extend (aref *rc-table* (aref bases i)) out)
                   (when (zerop (mod col 60)) (vector-push-extend 10 out)))
                 (unless (zerop (mod (length bases) 60)) (vector-push-extend 10 out))
                 (setf (fill-pointer bases) 0))))
      (loop with start fixnum = 0
            while (< start n) do
              (let ((end (or (position 10 data :start start) n)))
                (declare (type fixnum end))
                (if (and (< start end) (= (aref data start) 62))
                    (progn (emit-bases) (setf active t)
                           (loop for i fixnum from start below end do
                             (vector-push-extend (aref data i) out))
                           (vector-push-extend 10 out))
                    (when active
                      (loop for i fixnum from start below end do
                        (vector-push-extend (aref data i) bases))))
                (setf start (1+ end))))
      (emit-bases))
    (let ((stream (sb-sys:make-fd-stream 1 :output t :element-type '(unsigned-byte 8) :buffering :full :auto-close nil)))
      (write-sequence out stream)
      (finish-output stream)))
  nil)
