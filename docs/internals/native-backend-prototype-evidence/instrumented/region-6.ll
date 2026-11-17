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
  %v9 = getelementptr i8, ptr %st, i64 1288
  %v10 = load i64, ptr %v9, align 8
  %v11 = add i64 %v10, 1
  %v12 = getelementptr i8, ptr %st, i64 1288
  store i64 %v11, ptr %v12, align 8
  %v13 = getelementptr i8, ptr %st, i64 1304
  %v14 = load i64, ptr %v13, align 8
  %v15 = add i64 %v14, 1
  %v16 = getelementptr i8, ptr %st, i64 1304
  store i64 %v15, ptr %v16, align 8
  br label %pc1
pc1: ; original PC 1
  %v17 = getelementptr i8, ptr %st, i64 1288
  %v18 = load i64, ptr %v17, align 8
  %v19 = add i64 %v18, 1
  %v20 = getelementptr i8, ptr %st, i64 1288
  store i64 %v19, ptr %v20, align 8
  %v21 = getelementptr i8, ptr %st, i64 528
  %v22 = load i32, ptr %v21, align 4
  %v23 = icmp eq i32 %v22, 0
  br i1 %v23, label %taken1, label %fallthrough1
fallthrough1:
  %v24 = getelementptr i8, ptr %st, i64 1312
  %v25 = load i64, ptr %v24, align 8
  %v26 = add i64 %v25, 1
  %v27 = getelementptr i8, ptr %st, i64 1312
  store i64 %v26, ptr %v27, align 8
  br label %pc2
taken1:
  %v28 = getelementptr i8, ptr %st, i64 1312
  %v29 = load i64, ptr %v28, align 8
  %v30 = add i64 %v29, 1
  %v31 = getelementptr i8, ptr %st, i64 1312
  store i64 %v30, ptr %v31, align 8
  %v32 = getelementptr i8, ptr %st, i64 1280
  store i32 5, ptr %v32, align 4
  %v33 = getelementptr i8, ptr %st, i64 1284
  store i32 0, ptr %v33, align 4
  ret void
pc2: ; original PC 2
  %v34 = getelementptr i8, ptr %st, i64 16
  %v35 = load double, ptr %v34, align 8
  %v36 = getelementptr i8, ptr %st, i64 8
  %v37 = load double, ptr %v36, align 8
  %v38 = fadd double %v35, %v37
  %v39 = bitcast double %v38 to i64
  %v40 = and i64 %v39, 9218868437227405312
  %v41 = icmp ne i64 %v40, 9218868437227405312
  br i1 %v41, label %finite2, label %nonfinite2
nonfinite2:
  %v42 = getelementptr i8, ptr %st, i64 1280
  store i32 2, ptr %v42, align 4
  %v43 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v43, align 4
  ret void
finite2:
  %v44 = getelementptr i8, ptr %st, i64 16
  store double %v38, ptr %v44, align 8
  %v45 = getelementptr i8, ptr %st, i64 776
  store i32 1, ptr %v45, align 4
  %v46 = getelementptr i8, ptr %st, i64 1032
  store i32 1, ptr %v46, align 4
  %v47 = getelementptr i8, ptr %st, i64 1288
  %v48 = load i64, ptr %v47, align 8
  %v49 = add i64 %v48, 1
  %v50 = getelementptr i8, ptr %st, i64 1288
  store i64 %v49, ptr %v50, align 8
  %v51 = getelementptr i8, ptr %st, i64 1320
  %v52 = load i64, ptr %v51, align 8
  %v53 = add i64 %v52, 1
  %v54 = getelementptr i8, ptr %st, i64 1320
  store i64 %v53, ptr %v54, align 8
  br label %pc3
pc3: ; original PC 3
  %v55 = getelementptr i8, ptr %st, i64 24
  %v56 = load double, ptr %v55, align 8
  %v57 = fadd double %v56, 1.0
  %v58 = bitcast double %v57 to i64
  %v59 = and i64 %v58, 9218868437227405312
  %v60 = icmp ne i64 %v59, 9218868437227405312
  br i1 %v60, label %finite3, label %nonfinite3
nonfinite3:
  %v61 = getelementptr i8, ptr %st, i64 1280
  store i32 3, ptr %v61, align 4
  %v62 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v62, align 4
  ret void
finite3:
  %v63 = getelementptr i8, ptr %st, i64 24
  store double %v57, ptr %v63, align 8
  %v64 = getelementptr i8, ptr %st, i64 780
  store i32 1, ptr %v64, align 4
  %v65 = getelementptr i8, ptr %st, i64 1036
  store i32 1, ptr %v65, align 4
  %v66 = getelementptr i8, ptr %st, i64 1288
  %v67 = load i64, ptr %v66, align 8
  %v68 = add i64 %v67, 1
  %v69 = getelementptr i8, ptr %st, i64 1288
  store i64 %v68, ptr %v69, align 8
  %v70 = getelementptr i8, ptr %st, i64 1328
  %v71 = load i64, ptr %v70, align 8
  %v72 = add i64 %v71, 1
  %v73 = getelementptr i8, ptr %st, i64 1328
  store i64 %v72, ptr %v73, align 8
  br label %pc4
pc4: ; original PC 4
  %v74 = getelementptr i8, ptr %st, i64 1288
  %v75 = load i64, ptr %v74, align 8
  %v76 = add i64 %v75, 1
  %v77 = getelementptr i8, ptr %st, i64 1288
  store i64 %v76, ptr %v77, align 8
  %v78 = getelementptr i8, ptr %st, i64 1296
  %v79 = load i64, ptr %v78, align 8
  %v80 = add i64 %v79, 1
  %v81 = getelementptr i8, ptr %st, i64 1296
  store i64 %v80, ptr %v81, align 8
  %v82 = call i32 @bender_native_poll(i32 1)
  %v83 = icmp ne i32 %v82, 0
  br i1 %v83, label %interrupt4, label %continue4
interrupt4:
  %v84 = getelementptr i8, ptr %st, i64 1280
  store i32 4, ptr %v84, align 4
  %v85 = getelementptr i8, ptr %st, i64 1284
  store i32 2, ptr %v85, align 4
  ret void
continue4:
  %v86 = getelementptr i8, ptr %st, i64 1336
  %v87 = load i64, ptr %v86, align 8
  %v88 = add i64 %v87, 1
  %v89 = getelementptr i8, ptr %st, i64 1336
  store i64 %v88, ptr %v89, align 8
  br label %pc0
}
attributes #0 = { "frame-pointer"="all" }
