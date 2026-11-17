; AI-authored direct original-bytecode scalar region
target datalayout = "e-m:o-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-n32:64-S128-Fn32"
target triple = "arm64-apple-macosx26.0.0"
declare i32 @bender_native_poll(i32)
define void @backend_llvm_4(ptr %st) #0 {
entry:
  br label %pc0
pc0: ; original PC 0
  %v0 = getelementptr i8, ptr %st, i64 24
  %v1 = load double, ptr %v0, align 8
  %v2 = getelementptr i8, ptr %st, i64 0
  %v3 = load double, ptr %v2, align 8
  %v4 = fcmp olt double %v1, %v3
  %v5 = zext i1 %v4 to i32
  %v6 = getelementptr i8, ptr %st, i64 544
  store i32 %v5, ptr %v6, align 4
  %v7 = getelementptr i8, ptr %st, i64 800
  store i32 2, ptr %v7, align 4
  %v8 = getelementptr i8, ptr %st, i64 1056
  store i32 1, ptr %v8, align 4
  br label %pc1
pc1: ; original PC 1
  %v9 = getelementptr i8, ptr %st, i64 544
  %v10 = load i32, ptr %v9, align 4
  %v11 = icmp eq i32 %v10, 0
  br i1 %v11, label %taken1, label %fallthrough1
fallthrough1:
  br label %pc2
taken1:
  %v12 = getelementptr i8, ptr %st, i64 1280
  store i32 10, ptr %v12, align 4
  %v13 = getelementptr i8, ptr %st, i64 1284
  store i32 0, ptr %v13, align 4
  ret void
pc2: ; original PC 2
  %v14 = getelementptr i8, ptr %st, i64 8
  %v15 = load double, ptr %v14, align 8
  %v16 = getelementptr i8, ptr %st, i64 48
  store double %v15, ptr %v16, align 8
  %v17 = getelementptr i8, ptr %st, i64 792
  store i32 1, ptr %v17, align 4
  %v18 = getelementptr i8, ptr %st, i64 1048
  store i32 1, ptr %v18, align 4
  br label %pc3
pc3: ; original PC 3
  %v19 = getelementptr i8, ptr %st, i64 48
  %v20 = load double, ptr %v19, align 8
  %v21 = getelementptr i8, ptr %st, i64 56
  store double %v20, ptr %v21, align 8
  %v22 = getelementptr i8, ptr %st, i64 796
  store i32 1, ptr %v22, align 4
  %v23 = getelementptr i8, ptr %st, i64 1052
  store i32 1, ptr %v23, align 4
  br label %pc4
pc4: ; original PC 4
  %v24 = getelementptr i8, ptr %st, i64 56
  %v25 = load double, ptr %v24, align 8
  %v26 = getelementptr i8, ptr %st, i64 56
  store double %v25, ptr %v26, align 8
  %v27 = getelementptr i8, ptr %st, i64 796
  store i32 1, ptr %v27, align 4
  %v28 = getelementptr i8, ptr %st, i64 1052
  store i32 1, ptr %v28, align 4
  br label %pc5
pc5: ; original PC 5
  %v29 = getelementptr i8, ptr %st, i64 56
  %v30 = load double, ptr %v29, align 8
  %v31 = getelementptr i8, ptr %st, i64 56
  store double %v30, ptr %v31, align 8
  %v32 = getelementptr i8, ptr %st, i64 796
  store i32 1, ptr %v32, align 4
  %v33 = getelementptr i8, ptr %st, i64 1052
  store i32 1, ptr %v33, align 4
  br label %pc6
pc6: ; original PC 6
  %v34 = getelementptr i8, ptr %st, i64 24
  %v35 = load double, ptr %v34, align 8
  %v36 = getelementptr i8, ptr %st, i64 56
  %v37 = load double, ptr %v36, align 8
  %v38 = fmul double %v35, %v37
  %v39 = bitcast double %v38 to i64
  %v40 = and i64 %v39, 9218868437227405312
  %v41 = icmp ne i64 %v40, 9218868437227405312
  br i1 %v41, label %finite6, label %nonfinite6
nonfinite6:
  %v42 = getelementptr i8, ptr %st, i64 1280
  store i32 6, ptr %v42, align 4
  %v43 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v43, align 4
  ret void
finite6:
  %v44 = getelementptr i8, ptr %st, i64 40
  store double %v38, ptr %v44, align 8
  %v45 = getelementptr i8, ptr %st, i64 788
  store i32 1, ptr %v45, align 4
  %v46 = getelementptr i8, ptr %st, i64 1044
  store i32 1, ptr %v46, align 4
  br label %pc7
pc7: ; original PC 7
  %v47 = getelementptr i8, ptr %st, i64 16
  %v48 = load double, ptr %v47, align 8
  %v49 = getelementptr i8, ptr %st, i64 40
  %v50 = load double, ptr %v49, align 8
  %v51 = fadd double %v48, %v50
  %v52 = bitcast double %v51 to i64
  %v53 = and i64 %v52, 9218868437227405312
  %v54 = icmp ne i64 %v53, 9218868437227405312
  br i1 %v54, label %finite7, label %nonfinite7
nonfinite7:
  %v55 = getelementptr i8, ptr %st, i64 1280
  store i32 7, ptr %v55, align 4
  %v56 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v56, align 4
  ret void
finite7:
  %v57 = getelementptr i8, ptr %st, i64 16
  store double %v51, ptr %v57, align 8
  %v58 = getelementptr i8, ptr %st, i64 776
  store i32 1, ptr %v58, align 4
  %v59 = getelementptr i8, ptr %st, i64 1032
  store i32 1, ptr %v59, align 4
  br label %pc8
pc8: ; original PC 8
  %v60 = getelementptr i8, ptr %st, i64 24
  %v61 = load double, ptr %v60, align 8
  %v62 = fadd double %v61, 1.0
  %v63 = bitcast double %v62 to i64
  %v64 = and i64 %v63, 9218868437227405312
  %v65 = icmp ne i64 %v64, 9218868437227405312
  br i1 %v65, label %finite8, label %nonfinite8
nonfinite8:
  %v66 = getelementptr i8, ptr %st, i64 1280
  store i32 8, ptr %v66, align 4
  %v67 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v67, align 4
  ret void
finite8:
  %v68 = getelementptr i8, ptr %st, i64 24
  store double %v62, ptr %v68, align 8
  %v69 = getelementptr i8, ptr %st, i64 780
  store i32 1, ptr %v69, align 4
  %v70 = getelementptr i8, ptr %st, i64 1036
  store i32 1, ptr %v70, align 4
  br label %pc9
pc9: ; original PC 9
  %v71 = call i32 @bender_native_poll(i32 1)
  %v72 = icmp ne i32 %v71, 0
  br i1 %v72, label %interrupt9, label %continue9
interrupt9:
  %v73 = getelementptr i8, ptr %st, i64 1280
  store i32 9, ptr %v73, align 4
  %v74 = getelementptr i8, ptr %st, i64 1284
  store i32 2, ptr %v74, align 4
  ret void
continue9:
  br label %pc0
}
attributes #0 = { "frame-pointer"="all" }
