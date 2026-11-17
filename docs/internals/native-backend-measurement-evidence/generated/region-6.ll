; AI-authored direct original-bytecode scalar region
target datalayout = "e-m:o-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-n32:64-S128-Fn32"
target triple = "arm64-apple-macosx26.0.0"
declare i32 @bender_native_poll(i32)
define void @backend_llvm_6(ptr %st) #0 {
entry:
  br label %pc0
pc0: ; original PC 0
  %v0 = getelementptr i8, ptr %st, i64 24
  %v1 = load double, ptr %v0, align 8
  %v2 = getelementptr i8, ptr %st, i64 0
  %v3 = load double, ptr %v2, align 8
  %v4 = fcmp olt double %v1, %v3
  %v5 = zext i1 %v4 to i32
  %v6 = getelementptr i8, ptr %st, i64 528
  store i32 %v5, ptr %v6, align 4
  %v7 = getelementptr i8, ptr %st, i64 784
  store i32 2, ptr %v7, align 4
  %v8 = getelementptr i8, ptr %st, i64 1040
  store i32 1, ptr %v8, align 4
  br label %pc1
pc1: ; original PC 1
  %v9 = getelementptr i8, ptr %st, i64 528
  %v10 = load i32, ptr %v9, align 4
  %v11 = icmp eq i32 %v10, 0
  br i1 %v11, label %taken1, label %fallthrough1
fallthrough1:
  br label %pc2
taken1:
  %v12 = getelementptr i8, ptr %st, i64 1280
  store i32 5, ptr %v12, align 4
  %v13 = getelementptr i8, ptr %st, i64 1284
  store i32 0, ptr %v13, align 4
  ret void
pc2: ; original PC 2
  %v14 = getelementptr i8, ptr %st, i64 16
  %v15 = load double, ptr %v14, align 8
  %v16 = getelementptr i8, ptr %st, i64 8
  %v17 = load double, ptr %v16, align 8
  %v18 = fadd double %v15, %v17
  %v19 = bitcast double %v18 to i64
  %v20 = and i64 %v19, 9218868437227405312
  %v21 = icmp ne i64 %v20, 9218868437227405312
  br i1 %v21, label %finite2, label %nonfinite2
nonfinite2:
  %v22 = getelementptr i8, ptr %st, i64 1280
  store i32 2, ptr %v22, align 4
  %v23 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v23, align 4
  ret void
finite2:
  %v24 = getelementptr i8, ptr %st, i64 16
  store double %v18, ptr %v24, align 8
  %v25 = getelementptr i8, ptr %st, i64 776
  store i32 1, ptr %v25, align 4
  %v26 = getelementptr i8, ptr %st, i64 1032
  store i32 1, ptr %v26, align 4
  br label %pc3
pc3: ; original PC 3
  %v27 = getelementptr i8, ptr %st, i64 24
  %v28 = load double, ptr %v27, align 8
  %v29 = fadd double %v28, 1.0
  %v30 = bitcast double %v29 to i64
  %v31 = and i64 %v30, 9218868437227405312
  %v32 = icmp ne i64 %v31, 9218868437227405312
  br i1 %v32, label %finite3, label %nonfinite3
nonfinite3:
  %v33 = getelementptr i8, ptr %st, i64 1280
  store i32 3, ptr %v33, align 4
  %v34 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v34, align 4
  ret void
finite3:
  %v35 = getelementptr i8, ptr %st, i64 24
  store double %v29, ptr %v35, align 8
  %v36 = getelementptr i8, ptr %st, i64 780
  store i32 1, ptr %v36, align 4
  %v37 = getelementptr i8, ptr %st, i64 1036
  store i32 1, ptr %v37, align 4
  br label %pc4
pc4: ; original PC 4
  %v38 = call i32 @bender_native_poll(i32 1)
  %v39 = icmp ne i32 %v38, 0
  br i1 %v39, label %interrupt4, label %continue4
interrupt4:
  %v40 = getelementptr i8, ptr %st, i64 1280
  store i32 4, ptr %v40, align 4
  %v41 = getelementptr i8, ptr %st, i64 1284
  store i32 2, ptr %v41, align 4
  ret void
continue4:
  br label %pc0
}
attributes #0 = { "frame-pointer"="all" }
