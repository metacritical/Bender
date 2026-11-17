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
  %v9 = getelementptr i8, ptr %st, i64 1288
  %v10 = load i64, ptr %v9, align 8
  %v11 = add i64 %v10, 1
  %v12 = getelementptr i8, ptr %st, i64 1288
  store i64 %v11, ptr %v12, align 8
  %v13 = getelementptr i8, ptr %st, i64 1320
  %v14 = load i64, ptr %v13, align 8
  %v15 = add i64 %v14, 1
  %v16 = getelementptr i8, ptr %st, i64 1320
  store i64 %v15, ptr %v16, align 8
  br label %pc3
pc3: ; original PC 3
  %v17 = getelementptr i8, ptr %st, i64 1288
  %v18 = load i64, ptr %v17, align 8
  %v19 = add i64 %v18, 1
  %v20 = getelementptr i8, ptr %st, i64 1288
  store i64 %v19, ptr %v20, align 8
  %v21 = getelementptr i8, ptr %st, i64 528
  %v22 = load i32, ptr %v21, align 4
  %v23 = icmp eq i32 %v22, 0
  br i1 %v23, label %taken3, label %fallthrough3
fallthrough3:
  %v24 = getelementptr i8, ptr %st, i64 1328
  %v25 = load i64, ptr %v24, align 8
  %v26 = add i64 %v25, 1
  %v27 = getelementptr i8, ptr %st, i64 1328
  store i64 %v26, ptr %v27, align 8
  br label %pc4
taken3:
  %v28 = getelementptr i8, ptr %st, i64 1328
  %v29 = load i64, ptr %v28, align 8
  %v30 = add i64 %v29, 1
  %v31 = getelementptr i8, ptr %st, i64 1328
  store i64 %v30, ptr %v31, align 8
  %v32 = getelementptr i8, ptr %st, i64 1280
  store i32 13, ptr %v32, align 4
  %v33 = getelementptr i8, ptr %st, i64 1284
  store i32 0, ptr %v33, align 4
  ret void
pc4: ; original PC 4
  %v34 = getelementptr i8, ptr %st, i64 24
  %v35 = load double, ptr %v34, align 8
  %v36 = fcmp olt double %v35, 3.0
  %v37 = zext i1 %v36 to i32
  %v38 = getelementptr i8, ptr %st, i64 532
  store i32 %v37, ptr %v38, align 4
  %v39 = getelementptr i8, ptr %st, i64 788
  store i32 2, ptr %v39, align 4
  %v40 = getelementptr i8, ptr %st, i64 1044
  store i32 1, ptr %v40, align 4
  %v41 = getelementptr i8, ptr %st, i64 1288
  %v42 = load i64, ptr %v41, align 8
  %v43 = add i64 %v42, 1
  %v44 = getelementptr i8, ptr %st, i64 1288
  store i64 %v43, ptr %v44, align 8
  %v45 = getelementptr i8, ptr %st, i64 1336
  %v46 = load i64, ptr %v45, align 8
  %v47 = add i64 %v46, 1
  %v48 = getelementptr i8, ptr %st, i64 1336
  store i64 %v47, ptr %v48, align 8
  br label %pc5
pc5: ; original PC 5
  %v49 = getelementptr i8, ptr %st, i64 1288
  %v50 = load i64, ptr %v49, align 8
  %v51 = add i64 %v50, 1
  %v52 = getelementptr i8, ptr %st, i64 1288
  store i64 %v51, ptr %v52, align 8
  %v53 = getelementptr i8, ptr %st, i64 532
  %v54 = load i32, ptr %v53, align 4
  %v55 = icmp eq i32 %v54, 0
  br i1 %v55, label %taken5, label %fallthrough5
fallthrough5:
  %v56 = getelementptr i8, ptr %st, i64 1344
  %v57 = load i64, ptr %v56, align 8
  %v58 = add i64 %v57, 1
  %v59 = getelementptr i8, ptr %st, i64 1344
  store i64 %v58, ptr %v59, align 8
  br label %pc6
taken5:
  %v60 = getelementptr i8, ptr %st, i64 1344
  %v61 = load i64, ptr %v60, align 8
  %v62 = add i64 %v61, 1
  %v63 = getelementptr i8, ptr %st, i64 1344
  store i64 %v62, ptr %v63, align 8
  br label %pc9
pc6: ; original PC 6
  %v64 = getelementptr i8, ptr %st, i64 24
  %v65 = load double, ptr %v64, align 8
  %v66 = getelementptr i8, ptr %st, i64 8
  %v67 = load double, ptr %v66, align 8
  %v68 = fmul double %v65, %v67
  %v69 = bitcast double %v68 to i64
  %v70 = and i64 %v69, 9218868437227405312
  %v71 = icmp ne i64 %v70, 9218868437227405312
  br i1 %v71, label %finite6, label %nonfinite6
nonfinite6:
  %v72 = getelementptr i8, ptr %st, i64 1280
  store i32 6, ptr %v72, align 4
  %v73 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v73, align 4
  ret void
finite6:
  %v74 = getelementptr i8, ptr %st, i64 48
  store double %v68, ptr %v74, align 8
  %v75 = getelementptr i8, ptr %st, i64 792
  store i32 1, ptr %v75, align 4
  %v76 = getelementptr i8, ptr %st, i64 1048
  store i32 1, ptr %v76, align 4
  %v77 = getelementptr i8, ptr %st, i64 1288
  %v78 = load i64, ptr %v77, align 8
  %v79 = add i64 %v78, 1
  %v80 = getelementptr i8, ptr %st, i64 1288
  store i64 %v79, ptr %v80, align 8
  %v81 = getelementptr i8, ptr %st, i64 1352
  %v82 = load i64, ptr %v81, align 8
  %v83 = add i64 %v82, 1
  %v84 = getelementptr i8, ptr %st, i64 1352
  store i64 %v83, ptr %v84, align 8
  br label %pc7
pc7: ; original PC 7
  %v85 = getelementptr i8, ptr %st, i64 16
  %v86 = load double, ptr %v85, align 8
  %v87 = getelementptr i8, ptr %st, i64 48
  %v88 = load double, ptr %v87, align 8
  %v89 = fadd double %v86, %v88
  %v90 = bitcast double %v89 to i64
  %v91 = and i64 %v90, 9218868437227405312
  %v92 = icmp ne i64 %v91, 9218868437227405312
  br i1 %v92, label %finite7, label %nonfinite7
nonfinite7:
  %v93 = getelementptr i8, ptr %st, i64 1280
  store i32 7, ptr %v93, align 4
  %v94 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v94, align 4
  ret void
finite7:
  %v95 = getelementptr i8, ptr %st, i64 16
  store double %v89, ptr %v95, align 8
  %v96 = getelementptr i8, ptr %st, i64 776
  store i32 1, ptr %v96, align 4
  %v97 = getelementptr i8, ptr %st, i64 1032
  store i32 1, ptr %v97, align 4
  %v98 = getelementptr i8, ptr %st, i64 1288
  %v99 = load i64, ptr %v98, align 8
  %v100 = add i64 %v99, 1
  %v101 = getelementptr i8, ptr %st, i64 1288
  store i64 %v100, ptr %v101, align 8
  %v102 = getelementptr i8, ptr %st, i64 1360
  %v103 = load i64, ptr %v102, align 8
  %v104 = add i64 %v103, 1
  %v105 = getelementptr i8, ptr %st, i64 1360
  store i64 %v104, ptr %v105, align 8
  br label %pc8
pc8: ; original PC 8
  %v106 = getelementptr i8, ptr %st, i64 1288
  %v107 = load i64, ptr %v106, align 8
  %v108 = add i64 %v107, 1
  %v109 = getelementptr i8, ptr %st, i64 1288
  store i64 %v108, ptr %v109, align 8
  %v110 = getelementptr i8, ptr %st, i64 1368
  %v111 = load i64, ptr %v110, align 8
  %v112 = add i64 %v111, 1
  %v113 = getelementptr i8, ptr %st, i64 1368
  store i64 %v112, ptr %v113, align 8
  br label %pc11
pc9: ; original PC 9
  %v114 = getelementptr i8, ptr %st, i64 24
  %v115 = load double, ptr %v114, align 8
  %v116 = getelementptr i8, ptr %st, i64 8
  %v117 = load double, ptr %v116, align 8
  %v118 = fmul double %v115, %v117
  %v119 = bitcast double %v118 to i64
  %v120 = and i64 %v119, 9218868437227405312
  %v121 = icmp ne i64 %v120, 9218868437227405312
  br i1 %v121, label %finite9, label %nonfinite9
nonfinite9:
  %v122 = getelementptr i8, ptr %st, i64 1280
  store i32 9, ptr %v122, align 4
  %v123 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v123, align 4
  ret void
finite9:
  %v124 = getelementptr i8, ptr %st, i64 48
  store double %v118, ptr %v124, align 8
  %v125 = getelementptr i8, ptr %st, i64 792
  store i32 1, ptr %v125, align 4
  %v126 = getelementptr i8, ptr %st, i64 1048
  store i32 1, ptr %v126, align 4
  %v127 = getelementptr i8, ptr %st, i64 1288
  %v128 = load i64, ptr %v127, align 8
  %v129 = add i64 %v128, 1
  %v130 = getelementptr i8, ptr %st, i64 1288
  store i64 %v129, ptr %v130, align 8
  %v131 = getelementptr i8, ptr %st, i64 1376
  %v132 = load i64, ptr %v131, align 8
  %v133 = add i64 %v132, 1
  %v134 = getelementptr i8, ptr %st, i64 1376
  store i64 %v133, ptr %v134, align 8
  br label %pc10
pc10: ; original PC 10
  %v135 = getelementptr i8, ptr %st, i64 16
  %v136 = load double, ptr %v135, align 8
  %v137 = getelementptr i8, ptr %st, i64 48
  %v138 = load double, ptr %v137, align 8
  %v139 = fsub double %v136, %v138
  %v140 = bitcast double %v139 to i64
  %v141 = and i64 %v140, 9218868437227405312
  %v142 = icmp ne i64 %v141, 9218868437227405312
  br i1 %v142, label %finite10, label %nonfinite10
nonfinite10:
  %v143 = getelementptr i8, ptr %st, i64 1280
  store i32 10, ptr %v143, align 4
  %v144 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v144, align 4
  ret void
finite10:
  %v145 = getelementptr i8, ptr %st, i64 16
  store double %v139, ptr %v145, align 8
  %v146 = getelementptr i8, ptr %st, i64 776
  store i32 1, ptr %v146, align 4
  %v147 = getelementptr i8, ptr %st, i64 1032
  store i32 1, ptr %v147, align 4
  %v148 = getelementptr i8, ptr %st, i64 1288
  %v149 = load i64, ptr %v148, align 8
  %v150 = add i64 %v149, 1
  %v151 = getelementptr i8, ptr %st, i64 1288
  store i64 %v150, ptr %v151, align 8
  %v152 = getelementptr i8, ptr %st, i64 1384
  %v153 = load i64, ptr %v152, align 8
  %v154 = add i64 %v153, 1
  %v155 = getelementptr i8, ptr %st, i64 1384
  store i64 %v154, ptr %v155, align 8
  br label %pc11
pc11: ; original PC 11
  %v156 = getelementptr i8, ptr %st, i64 24
  %v157 = load double, ptr %v156, align 8
  %v158 = fadd double %v157, 1.0
  %v159 = bitcast double %v158 to i64
  %v160 = and i64 %v159, 9218868437227405312
  %v161 = icmp ne i64 %v160, 9218868437227405312
  br i1 %v161, label %finite11, label %nonfinite11
nonfinite11:
  %v162 = getelementptr i8, ptr %st, i64 1280
  store i32 11, ptr %v162, align 4
  %v163 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v163, align 4
  ret void
finite11:
  %v164 = getelementptr i8, ptr %st, i64 24
  store double %v158, ptr %v164, align 8
  %v165 = getelementptr i8, ptr %st, i64 780
  store i32 1, ptr %v165, align 4
  %v166 = getelementptr i8, ptr %st, i64 1036
  store i32 1, ptr %v166, align 4
  %v167 = getelementptr i8, ptr %st, i64 1288
  %v168 = load i64, ptr %v167, align 8
  %v169 = add i64 %v168, 1
  %v170 = getelementptr i8, ptr %st, i64 1288
  store i64 %v169, ptr %v170, align 8
  %v171 = getelementptr i8, ptr %st, i64 1392
  %v172 = load i64, ptr %v171, align 8
  %v173 = add i64 %v172, 1
  %v174 = getelementptr i8, ptr %st, i64 1392
  store i64 %v173, ptr %v174, align 8
  br label %pc12
pc12: ; original PC 12
  %v175 = getelementptr i8, ptr %st, i64 1288
  %v176 = load i64, ptr %v175, align 8
  %v177 = add i64 %v176, 1
  %v178 = getelementptr i8, ptr %st, i64 1288
  store i64 %v177, ptr %v178, align 8
  %v179 = getelementptr i8, ptr %st, i64 1296
  %v180 = load i64, ptr %v179, align 8
  %v181 = add i64 %v180, 1
  %v182 = getelementptr i8, ptr %st, i64 1296
  store i64 %v181, ptr %v182, align 8
  %v183 = call i32 @bender_native_poll(i32 1)
  %v184 = icmp ne i32 %v183, 0
  br i1 %v184, label %interrupt12, label %continue12
interrupt12:
  %v185 = getelementptr i8, ptr %st, i64 1280
  store i32 12, ptr %v185, align 4
  %v186 = getelementptr i8, ptr %st, i64 1284
  store i32 2, ptr %v186, align 4
  ret void
continue12:
  %v187 = getelementptr i8, ptr %st, i64 1400
  %v188 = load i64, ptr %v187, align 8
  %v189 = add i64 %v188, 1
  %v190 = getelementptr i8, ptr %st, i64 1400
  store i64 %v189, ptr %v190, align 8
  br label %pc2
}
attributes #0 = { "frame-pointer"="all" }
