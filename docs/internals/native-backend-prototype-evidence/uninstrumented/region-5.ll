; AI-authored direct original-bytecode scalar region
target datalayout = "e-m:o-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-n32:64-S128-Fn32"
target triple = "arm64-apple-macosx26.0.0"
declare i32 @bender_native_poll(i32)
define void @backend_llvm_5(ptr %st) #0 {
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
  store i32 14, ptr %v12, align 4
  %v13 = getelementptr i8, ptr %st, i64 1284
  store i32 0, ptr %v13, align 4
  ret void
pc2: ; original PC 2
  %v14 = getelementptr i8, ptr %st, i64 536
  store i32 1, ptr %v14, align 4
  %v15 = getelementptr i8, ptr %st, i64 792
  store i32 2, ptr %v15, align 4
  %v16 = getelementptr i8, ptr %st, i64 1048
  store i32 1, ptr %v16, align 4
  br label %pc3
pc3: ; original PC 3
  br i1 false, label %taken3, label %fallthrough3
fallthrough3:
  br label %pc4
taken3:
  br label %pc4
pc4: ; original PC 4
  %v17 = getelementptr i8, ptr %st, i64 792
  store i32 3, ptr %v17, align 4
  %v18 = getelementptr i8, ptr %st, i64 1048
  store i32 1, ptr %v18, align 4
  br label %pc5
pc5: ; original PC 5
  br i1 false, label %taken5, label %fallthrough5
fallthrough5:
  br label %pc6
taken5:
  br label %pc6
pc6: ; original PC 6
  %v19 = getelementptr i8, ptr %st, i64 796
  store i32 3, ptr %v19, align 4
  %v20 = getelementptr i8, ptr %st, i64 1052
  store i32 1, ptr %v20, align 4
  br label %pc7
pc7: ; original PC 7
  %v21 = getelementptr i8, ptr %st, i64 796
  store i32 3, ptr %v21, align 4
  %v22 = getelementptr i8, ptr %st, i64 1052
  store i32 1, ptr %v22, align 4
  br label %pc8
pc8: ; original PC 8
  %v23 = getelementptr i8, ptr %st, i64 536
  store i32 1, ptr %v23, align 4
  %v24 = getelementptr i8, ptr %st, i64 792
  store i32 2, ptr %v24, align 4
  %v25 = getelementptr i8, ptr %st, i64 1048
  store i32 1, ptr %v25, align 4
  br label %pc9
pc9: ; original PC 9
  %v26 = getelementptr i8, ptr %st, i64 536
  %v27 = load i32, ptr %v26, align 4
  %v28 = getelementptr i8, ptr %st, i64 540
  store i32 %v27, ptr %v28, align 4
  %v29 = getelementptr i8, ptr %st, i64 796
  store i32 2, ptr %v29, align 4
  %v30 = getelementptr i8, ptr %st, i64 1052
  store i32 1, ptr %v30, align 4
  br label %pc10
pc10: ; original PC 10
  %v31 = getelementptr i8, ptr %st, i64 16
  %v32 = load double, ptr %v31, align 8
  %v33 = getelementptr i8, ptr %st, i64 8
  %v34 = load double, ptr %v33, align 8
  %v35 = fadd double %v32, %v34
  %v36 = bitcast double %v35 to i64
  %v37 = and i64 %v36, 9218868437227405312
  %v38 = icmp ne i64 %v37, 9218868437227405312
  br i1 %v38, label %finite10, label %nonfinite10
nonfinite10:
  %v39 = getelementptr i8, ptr %st, i64 1280
  store i32 10, ptr %v39, align 4
  %v40 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v40, align 4
  ret void
finite10:
  %v41 = getelementptr i8, ptr %st, i64 16
  store double %v35, ptr %v41, align 8
  %v42 = getelementptr i8, ptr %st, i64 776
  store i32 1, ptr %v42, align 4
  %v43 = getelementptr i8, ptr %st, i64 1032
  store i32 1, ptr %v43, align 4
  br label %pc11
pc11: ; original PC 11
  %v44 = getelementptr i8, ptr %st, i64 24
  %v45 = load double, ptr %v44, align 8
  %v46 = fadd double %v45, 1.0
  %v47 = bitcast double %v46 to i64
  %v48 = and i64 %v47, 9218868437227405312
  %v49 = icmp ne i64 %v48, 9218868437227405312
  br i1 %v49, label %finite11, label %nonfinite11
nonfinite11:
  %v50 = getelementptr i8, ptr %st, i64 1280
  store i32 11, ptr %v50, align 4
  %v51 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v51, align 4
  ret void
finite11:
  %v52 = getelementptr i8, ptr %st, i64 24
  store double %v46, ptr %v52, align 8
  %v53 = getelementptr i8, ptr %st, i64 780
  store i32 1, ptr %v53, align 4
  %v54 = getelementptr i8, ptr %st, i64 1036
  store i32 1, ptr %v54, align 4
  br label %pc12
pc12: ; original PC 12
  %v55 = getelementptr i8, ptr %st, i64 24
  %v56 = load double, ptr %v55, align 8
  %v57 = getelementptr i8, ptr %st, i64 0
  %v58 = load double, ptr %v57, align 8
  %v59 = fcmp olt double %v56, %v58
  %v60 = zext i1 %v59 to i32
  %v61 = getelementptr i8, ptr %st, i64 544
  store i32 %v60, ptr %v61, align 4
  %v62 = getelementptr i8, ptr %st, i64 800
  store i32 2, ptr %v62, align 4
  %v63 = getelementptr i8, ptr %st, i64 1056
  store i32 1, ptr %v63, align 4
  br label %pc13
pc13: ; original PC 13
  %v64 = getelementptr i8, ptr %st, i64 544
  %v65 = load i32, ptr %v64, align 4
  %v66 = icmp ne i32 %v65, 0
  br i1 %v66, label %taken13, label %fallthrough13
fallthrough13:
  %v67 = getelementptr i8, ptr %st, i64 1280
  store i32 14, ptr %v67, align 4
  %v68 = getelementptr i8, ptr %st, i64 1284
  store i32 0, ptr %v68, align 4
  ret void
taken13:
  %v69 = call i32 @bender_native_poll(i32 1)
  %v70 = icmp ne i32 %v69, 0
  br i1 %v70, label %interrupt13, label %continue13
interrupt13:
  %v71 = getelementptr i8, ptr %st, i64 1280
  store i32 13, ptr %v71, align 4
  %v72 = getelementptr i8, ptr %st, i64 1284
  store i32 2, ptr %v72, align 4
  ret void
continue13:
  br label %pc0
}
attributes #0 = { "frame-pointer"="all" }
