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
  %v21 = getelementptr i8, ptr %st, i64 544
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
  store i32 10, ptr %v32, align 4
  %v33 = getelementptr i8, ptr %st, i64 1284
  store i32 0, ptr %v33, align 4
  ret void
pc2: ; original PC 2
  %v34 = getelementptr i8, ptr %st, i64 8
  %v35 = load double, ptr %v34, align 8
  %v36 = getelementptr i8, ptr %st, i64 48
  store double %v35, ptr %v36, align 8
  %v37 = getelementptr i8, ptr %st, i64 792
  store i32 1, ptr %v37, align 4
  %v38 = getelementptr i8, ptr %st, i64 1048
  store i32 1, ptr %v38, align 4
  %v39 = getelementptr i8, ptr %st, i64 1288
  %v40 = load i64, ptr %v39, align 8
  %v41 = add i64 %v40, 1
  %v42 = getelementptr i8, ptr %st, i64 1288
  store i64 %v41, ptr %v42, align 8
  %v43 = getelementptr i8, ptr %st, i64 1320
  %v44 = load i64, ptr %v43, align 8
  %v45 = add i64 %v44, 1
  %v46 = getelementptr i8, ptr %st, i64 1320
  store i64 %v45, ptr %v46, align 8
  br label %pc3
pc3: ; original PC 3
  %v47 = getelementptr i8, ptr %st, i64 48
  %v48 = load double, ptr %v47, align 8
  %v49 = getelementptr i8, ptr %st, i64 56
  store double %v48, ptr %v49, align 8
  %v50 = getelementptr i8, ptr %st, i64 796
  store i32 1, ptr %v50, align 4
  %v51 = getelementptr i8, ptr %st, i64 1052
  store i32 1, ptr %v51, align 4
  %v52 = getelementptr i8, ptr %st, i64 1288
  %v53 = load i64, ptr %v52, align 8
  %v54 = add i64 %v53, 1
  %v55 = getelementptr i8, ptr %st, i64 1288
  store i64 %v54, ptr %v55, align 8
  %v56 = getelementptr i8, ptr %st, i64 1328
  %v57 = load i64, ptr %v56, align 8
  %v58 = add i64 %v57, 1
  %v59 = getelementptr i8, ptr %st, i64 1328
  store i64 %v58, ptr %v59, align 8
  br label %pc4
pc4: ; original PC 4
  %v60 = getelementptr i8, ptr %st, i64 56
  %v61 = load double, ptr %v60, align 8
  %v62 = getelementptr i8, ptr %st, i64 56
  store double %v61, ptr %v62, align 8
  %v63 = getelementptr i8, ptr %st, i64 796
  store i32 1, ptr %v63, align 4
  %v64 = getelementptr i8, ptr %st, i64 1052
  store i32 1, ptr %v64, align 4
  %v65 = getelementptr i8, ptr %st, i64 1288
  %v66 = load i64, ptr %v65, align 8
  %v67 = add i64 %v66, 1
  %v68 = getelementptr i8, ptr %st, i64 1288
  store i64 %v67, ptr %v68, align 8
  %v69 = getelementptr i8, ptr %st, i64 1336
  %v70 = load i64, ptr %v69, align 8
  %v71 = add i64 %v70, 1
  %v72 = getelementptr i8, ptr %st, i64 1336
  store i64 %v71, ptr %v72, align 8
  br label %pc5
pc5: ; original PC 5
  %v73 = getelementptr i8, ptr %st, i64 56
  %v74 = load double, ptr %v73, align 8
  %v75 = getelementptr i8, ptr %st, i64 56
  store double %v74, ptr %v75, align 8
  %v76 = getelementptr i8, ptr %st, i64 796
  store i32 1, ptr %v76, align 4
  %v77 = getelementptr i8, ptr %st, i64 1052
  store i32 1, ptr %v77, align 4
  %v78 = getelementptr i8, ptr %st, i64 1288
  %v79 = load i64, ptr %v78, align 8
  %v80 = add i64 %v79, 1
  %v81 = getelementptr i8, ptr %st, i64 1288
  store i64 %v80, ptr %v81, align 8
  %v82 = getelementptr i8, ptr %st, i64 1344
  %v83 = load i64, ptr %v82, align 8
  %v84 = add i64 %v83, 1
  %v85 = getelementptr i8, ptr %st, i64 1344
  store i64 %v84, ptr %v85, align 8
  br label %pc6
pc6: ; original PC 6
  %v86 = getelementptr i8, ptr %st, i64 24
  %v87 = load double, ptr %v86, align 8
  %v88 = getelementptr i8, ptr %st, i64 56
  %v89 = load double, ptr %v88, align 8
  %v90 = fmul double %v87, %v89
  %v91 = bitcast double %v90 to i64
  %v92 = and i64 %v91, 9218868437227405312
  %v93 = icmp ne i64 %v92, 9218868437227405312
  br i1 %v93, label %finite6, label %nonfinite6
nonfinite6:
  %v94 = getelementptr i8, ptr %st, i64 1280
  store i32 6, ptr %v94, align 4
  %v95 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v95, align 4
  ret void
finite6:
  %v96 = getelementptr i8, ptr %st, i64 40
  store double %v90, ptr %v96, align 8
  %v97 = getelementptr i8, ptr %st, i64 788
  store i32 1, ptr %v97, align 4
  %v98 = getelementptr i8, ptr %st, i64 1044
  store i32 1, ptr %v98, align 4
  %v99 = getelementptr i8, ptr %st, i64 1288
  %v100 = load i64, ptr %v99, align 8
  %v101 = add i64 %v100, 1
  %v102 = getelementptr i8, ptr %st, i64 1288
  store i64 %v101, ptr %v102, align 8
  %v103 = getelementptr i8, ptr %st, i64 1352
  %v104 = load i64, ptr %v103, align 8
  %v105 = add i64 %v104, 1
  %v106 = getelementptr i8, ptr %st, i64 1352
  store i64 %v105, ptr %v106, align 8
  br label %pc7
pc7: ; original PC 7
  %v107 = getelementptr i8, ptr %st, i64 16
  %v108 = load double, ptr %v107, align 8
  %v109 = getelementptr i8, ptr %st, i64 40
  %v110 = load double, ptr %v109, align 8
  %v111 = fadd double %v108, %v110
  %v112 = bitcast double %v111 to i64
  %v113 = and i64 %v112, 9218868437227405312
  %v114 = icmp ne i64 %v113, 9218868437227405312
  br i1 %v114, label %finite7, label %nonfinite7
nonfinite7:
  %v115 = getelementptr i8, ptr %st, i64 1280
  store i32 7, ptr %v115, align 4
  %v116 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v116, align 4
  ret void
finite7:
  %v117 = getelementptr i8, ptr %st, i64 16
  store double %v111, ptr %v117, align 8
  %v118 = getelementptr i8, ptr %st, i64 776
  store i32 1, ptr %v118, align 4
  %v119 = getelementptr i8, ptr %st, i64 1032
  store i32 1, ptr %v119, align 4
  %v120 = getelementptr i8, ptr %st, i64 1288
  %v121 = load i64, ptr %v120, align 8
  %v122 = add i64 %v121, 1
  %v123 = getelementptr i8, ptr %st, i64 1288
  store i64 %v122, ptr %v123, align 8
  %v124 = getelementptr i8, ptr %st, i64 1360
  %v125 = load i64, ptr %v124, align 8
  %v126 = add i64 %v125, 1
  %v127 = getelementptr i8, ptr %st, i64 1360
  store i64 %v126, ptr %v127, align 8
  br label %pc8
pc8: ; original PC 8
  %v128 = getelementptr i8, ptr %st, i64 24
  %v129 = load double, ptr %v128, align 8
  %v130 = fadd double %v129, 1.0
  %v131 = bitcast double %v130 to i64
  %v132 = and i64 %v131, 9218868437227405312
  %v133 = icmp ne i64 %v132, 9218868437227405312
  br i1 %v133, label %finite8, label %nonfinite8
nonfinite8:
  %v134 = getelementptr i8, ptr %st, i64 1280
  store i32 8, ptr %v134, align 4
  %v135 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v135, align 4
  ret void
finite8:
  %v136 = getelementptr i8, ptr %st, i64 24
  store double %v130, ptr %v136, align 8
  %v137 = getelementptr i8, ptr %st, i64 780
  store i32 1, ptr %v137, align 4
  %v138 = getelementptr i8, ptr %st, i64 1036
  store i32 1, ptr %v138, align 4
  %v139 = getelementptr i8, ptr %st, i64 1288
  %v140 = load i64, ptr %v139, align 8
  %v141 = add i64 %v140, 1
  %v142 = getelementptr i8, ptr %st, i64 1288
  store i64 %v141, ptr %v142, align 8
  %v143 = getelementptr i8, ptr %st, i64 1368
  %v144 = load i64, ptr %v143, align 8
  %v145 = add i64 %v144, 1
  %v146 = getelementptr i8, ptr %st, i64 1368
  store i64 %v145, ptr %v146, align 8
  br label %pc9
pc9: ; original PC 9
  %v147 = getelementptr i8, ptr %st, i64 1288
  %v148 = load i64, ptr %v147, align 8
  %v149 = add i64 %v148, 1
  %v150 = getelementptr i8, ptr %st, i64 1288
  store i64 %v149, ptr %v150, align 8
  %v151 = getelementptr i8, ptr %st, i64 1296
  %v152 = load i64, ptr %v151, align 8
  %v153 = add i64 %v152, 1
  %v154 = getelementptr i8, ptr %st, i64 1296
  store i64 %v153, ptr %v154, align 8
  %v155 = call i32 @bender_native_poll(i32 1)
  %v156 = icmp ne i32 %v155, 0
  br i1 %v156, label %interrupt9, label %continue9
interrupt9:
  %v157 = getelementptr i8, ptr %st, i64 1280
  store i32 9, ptr %v157, align 4
  %v158 = getelementptr i8, ptr %st, i64 1284
  store i32 2, ptr %v158, align 4
  ret void
continue9:
  %v159 = getelementptr i8, ptr %st, i64 1376
  %v160 = load i64, ptr %v159, align 8
  %v161 = add i64 %v160, 1
  %v162 = getelementptr i8, ptr %st, i64 1376
  store i64 %v161, ptr %v162, align 8
  br label %pc0
}
attributes #0 = { "frame-pointer"="all" }
