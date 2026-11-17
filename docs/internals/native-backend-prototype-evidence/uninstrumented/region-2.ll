; AI-authored direct original-bytecode scalar region
target datalayout = "e-m:o-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-n32:64-S128-Fn32"
target triple = "arm64-apple-macosx26.0.0"
declare i32 @bender_native_poll(i32)
define void @backend_llvm_2(ptr %st) #0 {
entry:
  br label %pc3
pc3: ; original PC 3
  %v0 = getelementptr i8, ptr %st, i64 40
  %v1 = load double, ptr %v0, align 8
  %v2 = getelementptr i8, ptr %st, i64 0
  %v3 = load double, ptr %v2, align 8
  %v4 = fcmp olt double %v1, %v3
  %v5 = zext i1 %v4 to i32
  %v6 = getelementptr i8, ptr %st, i64 536
  store i32 %v5, ptr %v6, align 4
  %v7 = getelementptr i8, ptr %st, i64 792
  store i32 2, ptr %v7, align 4
  %v8 = getelementptr i8, ptr %st, i64 1048
  store i32 1, ptr %v8, align 4
  br label %pc4
pc4: ; original PC 4
  %v9 = getelementptr i8, ptr %st, i64 536
  %v10 = load i32, ptr %v9, align 4
  %v11 = icmp eq i32 %v10, 0
  br i1 %v11, label %taken4, label %fallthrough4
fallthrough4:
  br label %pc5
taken4:
  %v12 = getelementptr i8, ptr %st, i64 1280
  store i32 15, ptr %v12, align 4
  %v13 = getelementptr i8, ptr %st, i64 1284
  store i32 0, ptr %v13, align 4
  ret void
pc5: ; original PC 5
  %v14 = getelementptr i8, ptr %st, i64 40
  %v15 = load double, ptr %v14, align 8
  %v16 = getelementptr i8, ptr %st, i64 24
  %v17 = load double, ptr %v16, align 8
  %v18 = fmul double %v15, %v17
  %v19 = bitcast double %v18 to i64
  %v20 = and i64 %v19, 9218868437227405312
  %v21 = icmp ne i64 %v20, 9218868437227405312
  br i1 %v21, label %finite5, label %nonfinite5
nonfinite5:
  %v22 = getelementptr i8, ptr %st, i64 1280
  store i32 5, ptr %v22, align 4
  %v23 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v23, align 4
  ret void
finite5:
  %v24 = getelementptr i8, ptr %st, i64 56
  store double %v18, ptr %v24, align 8
  %v25 = getelementptr i8, ptr %st, i64 796
  store i32 1, ptr %v25, align 4
  %v26 = getelementptr i8, ptr %st, i64 1052
  store i32 1, ptr %v26, align 4
  br label %pc6
pc6: ; original PC 6
  %v27 = getelementptr i8, ptr %st, i64 56
  %v28 = load double, ptr %v27, align 8
  %v29 = getelementptr i8, ptr %st, i64 64
  store double %v28, ptr %v29, align 8
  %v30 = getelementptr i8, ptr %st, i64 800
  store i32 1, ptr %v30, align 4
  %v31 = getelementptr i8, ptr %st, i64 1056
  store i32 1, ptr %v31, align 4
  br label %pc7
pc7: ; original PC 7
  %v32 = getelementptr i8, ptr %st, i64 40
  %v33 = load double, ptr %v32, align 8
  %v34 = getelementptr i8, ptr %st, i64 16
  %v35 = load double, ptr %v34, align 8
  %v36 = fcmp olt double %v33, %v35
  %v37 = zext i1 %v36 to i32
  %v38 = getelementptr i8, ptr %st, i64 548
  store i32 %v37, ptr %v38, align 4
  %v39 = getelementptr i8, ptr %st, i64 804
  store i32 2, ptr %v39, align 4
  %v40 = getelementptr i8, ptr %st, i64 1060
  store i32 1, ptr %v40, align 4
  br label %pc8
pc8: ; original PC 8
  %v41 = getelementptr i8, ptr %st, i64 548
  %v42 = load i32, ptr %v41, align 4
  %v43 = icmp eq i32 %v42, 0
  br i1 %v43, label %taken8, label %fallthrough8
fallthrough8:
  br label %pc9
taken8:
  br label %pc11
pc9: ; original PC 9
  %v44 = getelementptr i8, ptr %st, i64 32
  %v45 = load double, ptr %v44, align 8
  %v46 = getelementptr i8, ptr %st, i64 64
  %v47 = load double, ptr %v46, align 8
  %v48 = fadd double %v45, %v47
  %v49 = bitcast double %v48 to i64
  %v50 = and i64 %v49, 9218868437227405312
  %v51 = icmp ne i64 %v50, 9218868437227405312
  br i1 %v51, label %finite9, label %nonfinite9
nonfinite9:
  %v52 = getelementptr i8, ptr %st, i64 1280
  store i32 9, ptr %v52, align 4
  %v53 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v53, align 4
  ret void
finite9:
  %v54 = getelementptr i8, ptr %st, i64 32
  store double %v48, ptr %v54, align 8
  %v55 = getelementptr i8, ptr %st, i64 784
  store i32 1, ptr %v55, align 4
  %v56 = getelementptr i8, ptr %st, i64 1040
  store i32 1, ptr %v56, align 4
  br label %pc10
pc10: ; original PC 10
  br label %pc12
pc11: ; original PC 11
  %v57 = getelementptr i8, ptr %st, i64 32
  %v58 = load double, ptr %v57, align 8
  %v59 = getelementptr i8, ptr %st, i64 64
  %v60 = load double, ptr %v59, align 8
  %v61 = fsub double %v58, %v60
  %v62 = bitcast double %v61 to i64
  %v63 = and i64 %v62, 9218868437227405312
  %v64 = icmp ne i64 %v63, 9218868437227405312
  br i1 %v64, label %finite11, label %nonfinite11
nonfinite11:
  %v65 = getelementptr i8, ptr %st, i64 1280
  store i32 11, ptr %v65, align 4
  %v66 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v66, align 4
  ret void
finite11:
  %v67 = getelementptr i8, ptr %st, i64 32
  store double %v61, ptr %v67, align 8
  %v68 = getelementptr i8, ptr %st, i64 784
  store i32 1, ptr %v68, align 4
  %v69 = getelementptr i8, ptr %st, i64 1040
  store i32 1, ptr %v69, align 4
  br label %pc12
pc12: ; original PC 12
  %v70 = getelementptr i8, ptr %st, i64 8
  %v71 = load double, ptr %v70, align 8
  %v72 = getelementptr i8, ptr %st, i64 24
  store double %v71, ptr %v72, align 8
  %v73 = getelementptr i8, ptr %st, i64 780
  store i32 1, ptr %v73, align 4
  %v74 = getelementptr i8, ptr %st, i64 1036
  store i32 1, ptr %v74, align 4
  br label %pc13
pc13: ; original PC 13
  %v75 = getelementptr i8, ptr %st, i64 40
  %v76 = load double, ptr %v75, align 8
  %v77 = fadd double %v76, 1.0
  %v78 = bitcast double %v77 to i64
  %v79 = and i64 %v78, 9218868437227405312
  %v80 = icmp ne i64 %v79, 9218868437227405312
  br i1 %v80, label %finite13, label %nonfinite13
nonfinite13:
  %v81 = getelementptr i8, ptr %st, i64 1280
  store i32 13, ptr %v81, align 4
  %v82 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v82, align 4
  ret void
finite13:
  %v83 = getelementptr i8, ptr %st, i64 40
  store double %v77, ptr %v83, align 8
  %v84 = getelementptr i8, ptr %st, i64 788
  store i32 1, ptr %v84, align 4
  %v85 = getelementptr i8, ptr %st, i64 1044
  store i32 1, ptr %v85, align 4
  br label %pc14
pc14: ; original PC 14
  %v86 = call i32 @bender_native_poll(i32 1)
  %v87 = icmp ne i32 %v86, 0
  br i1 %v87, label %interrupt14, label %continue14
interrupt14:
  %v88 = getelementptr i8, ptr %st, i64 1280
  store i32 14, ptr %v88, align 4
  %v89 = getelementptr i8, ptr %st, i64 1284
  store i32 2, ptr %v89, align 4
  ret void
continue14:
  br label %pc3
}
attributes #0 = { "frame-pointer"="all" }
