; AI-authored direct original-bytecode scalar region
target datalayout = "e-m:o-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-n32:64-S128-Fn32"
target triple = "arm64-apple-macosx26.0.0"
declare i32 @bender_native_poll(i32)
define void @backend_llvm_0(ptr %st) #0 {
entry:
  br label %pc2
pc2: ; original PC 2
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
  br label %pc3
pc3: ; original PC 3
  %v9 = getelementptr i8, ptr %st, i64 528
  %v10 = load i32, ptr %v9, align 4
  %v11 = icmp eq i32 %v10, 0
  br i1 %v11, label %taken3, label %fallthrough3
fallthrough3:
  br label %pc4
taken3:
  %v12 = getelementptr i8, ptr %st, i64 1280
  store i32 13, ptr %v12, align 4
  %v13 = getelementptr i8, ptr %st, i64 1284
  store i32 0, ptr %v13, align 4
  ret void
pc4: ; original PC 4
  %v14 = getelementptr i8, ptr %st, i64 24
  %v15 = load double, ptr %v14, align 8
  %v16 = fcmp olt double %v15, 3.0
  %v17 = zext i1 %v16 to i32
  %v18 = getelementptr i8, ptr %st, i64 532
  store i32 %v17, ptr %v18, align 4
  %v19 = getelementptr i8, ptr %st, i64 788
  store i32 2, ptr %v19, align 4
  %v20 = getelementptr i8, ptr %st, i64 1044
  store i32 1, ptr %v20, align 4
  br label %pc5
pc5: ; original PC 5
  %v21 = getelementptr i8, ptr %st, i64 532
  %v22 = load i32, ptr %v21, align 4
  %v23 = icmp eq i32 %v22, 0
  br i1 %v23, label %taken5, label %fallthrough5
fallthrough5:
  br label %pc6
taken5:
  br label %pc9
pc6: ; original PC 6
  %v24 = getelementptr i8, ptr %st, i64 24
  %v25 = load double, ptr %v24, align 8
  %v26 = getelementptr i8, ptr %st, i64 8
  %v27 = load double, ptr %v26, align 8
  %v28 = fmul double %v25, %v27
  %v29 = bitcast double %v28 to i64
  %v30 = and i64 %v29, 9218868437227405312
  %v31 = icmp ne i64 %v30, 9218868437227405312
  br i1 %v31, label %finite6, label %nonfinite6
nonfinite6:
  %v32 = getelementptr i8, ptr %st, i64 1280
  store i32 6, ptr %v32, align 4
  %v33 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v33, align 4
  ret void
finite6:
  %v34 = getelementptr i8, ptr %st, i64 48
  store double %v28, ptr %v34, align 8
  %v35 = getelementptr i8, ptr %st, i64 792
  store i32 1, ptr %v35, align 4
  %v36 = getelementptr i8, ptr %st, i64 1048
  store i32 1, ptr %v36, align 4
  br label %pc7
pc7: ; original PC 7
  %v37 = getelementptr i8, ptr %st, i64 16
  %v38 = load double, ptr %v37, align 8
  %v39 = getelementptr i8, ptr %st, i64 48
  %v40 = load double, ptr %v39, align 8
  %v41 = fadd double %v38, %v40
  %v42 = bitcast double %v41 to i64
  %v43 = and i64 %v42, 9218868437227405312
  %v44 = icmp ne i64 %v43, 9218868437227405312
  br i1 %v44, label %finite7, label %nonfinite7
nonfinite7:
  %v45 = getelementptr i8, ptr %st, i64 1280
  store i32 7, ptr %v45, align 4
  %v46 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v46, align 4
  ret void
finite7:
  %v47 = getelementptr i8, ptr %st, i64 16
  store double %v41, ptr %v47, align 8
  %v48 = getelementptr i8, ptr %st, i64 776
  store i32 1, ptr %v48, align 4
  %v49 = getelementptr i8, ptr %st, i64 1032
  store i32 1, ptr %v49, align 4
  br label %pc8
pc8: ; original PC 8
  br label %pc11
pc9: ; original PC 9
  %v50 = getelementptr i8, ptr %st, i64 24
  %v51 = load double, ptr %v50, align 8
  %v52 = getelementptr i8, ptr %st, i64 8
  %v53 = load double, ptr %v52, align 8
  %v54 = fmul double %v51, %v53
  %v55 = bitcast double %v54 to i64
  %v56 = and i64 %v55, 9218868437227405312
  %v57 = icmp ne i64 %v56, 9218868437227405312
  br i1 %v57, label %finite9, label %nonfinite9
nonfinite9:
  %v58 = getelementptr i8, ptr %st, i64 1280
  store i32 9, ptr %v58, align 4
  %v59 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v59, align 4
  ret void
finite9:
  %v60 = getelementptr i8, ptr %st, i64 48
  store double %v54, ptr %v60, align 8
  %v61 = getelementptr i8, ptr %st, i64 792
  store i32 1, ptr %v61, align 4
  %v62 = getelementptr i8, ptr %st, i64 1048
  store i32 1, ptr %v62, align 4
  br label %pc10
pc10: ; original PC 10
  %v63 = getelementptr i8, ptr %st, i64 16
  %v64 = load double, ptr %v63, align 8
  %v65 = getelementptr i8, ptr %st, i64 48
  %v66 = load double, ptr %v65, align 8
  %v67 = fsub double %v64, %v66
  %v68 = bitcast double %v67 to i64
  %v69 = and i64 %v68, 9218868437227405312
  %v70 = icmp ne i64 %v69, 9218868437227405312
  br i1 %v70, label %finite10, label %nonfinite10
nonfinite10:
  %v71 = getelementptr i8, ptr %st, i64 1280
  store i32 10, ptr %v71, align 4
  %v72 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v72, align 4
  ret void
finite10:
  %v73 = getelementptr i8, ptr %st, i64 16
  store double %v67, ptr %v73, align 8
  %v74 = getelementptr i8, ptr %st, i64 776
  store i32 1, ptr %v74, align 4
  %v75 = getelementptr i8, ptr %st, i64 1032
  store i32 1, ptr %v75, align 4
  br label %pc11
pc11: ; original PC 11
  %v76 = getelementptr i8, ptr %st, i64 24
  %v77 = load double, ptr %v76, align 8
  %v78 = fadd double %v77, 1.0
  %v79 = bitcast double %v78 to i64
  %v80 = and i64 %v79, 9218868437227405312
  %v81 = icmp ne i64 %v80, 9218868437227405312
  br i1 %v81, label %finite11, label %nonfinite11
nonfinite11:
  %v82 = getelementptr i8, ptr %st, i64 1280
  store i32 11, ptr %v82, align 4
  %v83 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v83, align 4
  ret void
finite11:
  %v84 = getelementptr i8, ptr %st, i64 24
  store double %v78, ptr %v84, align 8
  %v85 = getelementptr i8, ptr %st, i64 780
  store i32 1, ptr %v85, align 4
  %v86 = getelementptr i8, ptr %st, i64 1036
  store i32 1, ptr %v86, align 4
  br label %pc12
pc12: ; original PC 12
  %v87 = call i32 @bender_native_poll(i32 1)
  %v88 = icmp ne i32 %v87, 0
  br i1 %v88, label %interrupt12, label %continue12
interrupt12:
  %v89 = getelementptr i8, ptr %st, i64 1280
  store i32 12, ptr %v89, align 4
  %v90 = getelementptr i8, ptr %st, i64 1284
  store i32 2, ptr %v90, align 4
  ret void
continue12:
  br label %pc2
}
attributes #0 = { "frame-pointer"="all" }
