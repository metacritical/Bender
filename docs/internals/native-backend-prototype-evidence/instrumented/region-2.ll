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
  %v9 = getelementptr i8, ptr %st, i64 1288
  %v10 = load i64, ptr %v9, align 8
  %v11 = add i64 %v10, 1
  %v12 = getelementptr i8, ptr %st, i64 1288
  store i64 %v11, ptr %v12, align 8
  %v13 = getelementptr i8, ptr %st, i64 1328
  %v14 = load i64, ptr %v13, align 8
  %v15 = add i64 %v14, 1
  %v16 = getelementptr i8, ptr %st, i64 1328
  store i64 %v15, ptr %v16, align 8
  br label %pc4
pc4: ; original PC 4
  %v17 = getelementptr i8, ptr %st, i64 1288
  %v18 = load i64, ptr %v17, align 8
  %v19 = add i64 %v18, 1
  %v20 = getelementptr i8, ptr %st, i64 1288
  store i64 %v19, ptr %v20, align 8
  %v21 = getelementptr i8, ptr %st, i64 536
  %v22 = load i32, ptr %v21, align 4
  %v23 = icmp eq i32 %v22, 0
  br i1 %v23, label %taken4, label %fallthrough4
fallthrough4:
  %v24 = getelementptr i8, ptr %st, i64 1336
  %v25 = load i64, ptr %v24, align 8
  %v26 = add i64 %v25, 1
  %v27 = getelementptr i8, ptr %st, i64 1336
  store i64 %v26, ptr %v27, align 8
  br label %pc5
taken4:
  %v28 = getelementptr i8, ptr %st, i64 1336
  %v29 = load i64, ptr %v28, align 8
  %v30 = add i64 %v29, 1
  %v31 = getelementptr i8, ptr %st, i64 1336
  store i64 %v30, ptr %v31, align 8
  %v32 = getelementptr i8, ptr %st, i64 1280
  store i32 15, ptr %v32, align 4
  %v33 = getelementptr i8, ptr %st, i64 1284
  store i32 0, ptr %v33, align 4
  ret void
pc5: ; original PC 5
  %v34 = getelementptr i8, ptr %st, i64 40
  %v35 = load double, ptr %v34, align 8
  %v36 = getelementptr i8, ptr %st, i64 24
  %v37 = load double, ptr %v36, align 8
  %v38 = fmul double %v35, %v37
  %v39 = bitcast double %v38 to i64
  %v40 = and i64 %v39, 9218868437227405312
  %v41 = icmp ne i64 %v40, 9218868437227405312
  br i1 %v41, label %finite5, label %nonfinite5
nonfinite5:
  %v42 = getelementptr i8, ptr %st, i64 1280
  store i32 5, ptr %v42, align 4
  %v43 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v43, align 4
  ret void
finite5:
  %v44 = getelementptr i8, ptr %st, i64 56
  store double %v38, ptr %v44, align 8
  %v45 = getelementptr i8, ptr %st, i64 796
  store i32 1, ptr %v45, align 4
  %v46 = getelementptr i8, ptr %st, i64 1052
  store i32 1, ptr %v46, align 4
  %v47 = getelementptr i8, ptr %st, i64 1288
  %v48 = load i64, ptr %v47, align 8
  %v49 = add i64 %v48, 1
  %v50 = getelementptr i8, ptr %st, i64 1288
  store i64 %v49, ptr %v50, align 8
  %v51 = getelementptr i8, ptr %st, i64 1344
  %v52 = load i64, ptr %v51, align 8
  %v53 = add i64 %v52, 1
  %v54 = getelementptr i8, ptr %st, i64 1344
  store i64 %v53, ptr %v54, align 8
  br label %pc6
pc6: ; original PC 6
  %v55 = getelementptr i8, ptr %st, i64 56
  %v56 = load double, ptr %v55, align 8
  %v57 = getelementptr i8, ptr %st, i64 64
  store double %v56, ptr %v57, align 8
  %v58 = getelementptr i8, ptr %st, i64 800
  store i32 1, ptr %v58, align 4
  %v59 = getelementptr i8, ptr %st, i64 1056
  store i32 1, ptr %v59, align 4
  %v60 = getelementptr i8, ptr %st, i64 1288
  %v61 = load i64, ptr %v60, align 8
  %v62 = add i64 %v61, 1
  %v63 = getelementptr i8, ptr %st, i64 1288
  store i64 %v62, ptr %v63, align 8
  %v64 = getelementptr i8, ptr %st, i64 1352
  %v65 = load i64, ptr %v64, align 8
  %v66 = add i64 %v65, 1
  %v67 = getelementptr i8, ptr %st, i64 1352
  store i64 %v66, ptr %v67, align 8
  br label %pc7
pc7: ; original PC 7
  %v68 = getelementptr i8, ptr %st, i64 40
  %v69 = load double, ptr %v68, align 8
  %v70 = getelementptr i8, ptr %st, i64 16
  %v71 = load double, ptr %v70, align 8
  %v72 = fcmp olt double %v69, %v71
  %v73 = zext i1 %v72 to i32
  %v74 = getelementptr i8, ptr %st, i64 548
  store i32 %v73, ptr %v74, align 4
  %v75 = getelementptr i8, ptr %st, i64 804
  store i32 2, ptr %v75, align 4
  %v76 = getelementptr i8, ptr %st, i64 1060
  store i32 1, ptr %v76, align 4
  %v77 = getelementptr i8, ptr %st, i64 1288
  %v78 = load i64, ptr %v77, align 8
  %v79 = add i64 %v78, 1
  %v80 = getelementptr i8, ptr %st, i64 1288
  store i64 %v79, ptr %v80, align 8
  %v81 = getelementptr i8, ptr %st, i64 1360
  %v82 = load i64, ptr %v81, align 8
  %v83 = add i64 %v82, 1
  %v84 = getelementptr i8, ptr %st, i64 1360
  store i64 %v83, ptr %v84, align 8
  br label %pc8
pc8: ; original PC 8
  %v85 = getelementptr i8, ptr %st, i64 1288
  %v86 = load i64, ptr %v85, align 8
  %v87 = add i64 %v86, 1
  %v88 = getelementptr i8, ptr %st, i64 1288
  store i64 %v87, ptr %v88, align 8
  %v89 = getelementptr i8, ptr %st, i64 548
  %v90 = load i32, ptr %v89, align 4
  %v91 = icmp eq i32 %v90, 0
  br i1 %v91, label %taken8, label %fallthrough8
fallthrough8:
  %v92 = getelementptr i8, ptr %st, i64 1368
  %v93 = load i64, ptr %v92, align 8
  %v94 = add i64 %v93, 1
  %v95 = getelementptr i8, ptr %st, i64 1368
  store i64 %v94, ptr %v95, align 8
  br label %pc9
taken8:
  %v96 = getelementptr i8, ptr %st, i64 1368
  %v97 = load i64, ptr %v96, align 8
  %v98 = add i64 %v97, 1
  %v99 = getelementptr i8, ptr %st, i64 1368
  store i64 %v98, ptr %v99, align 8
  br label %pc11
pc9: ; original PC 9
  %v100 = getelementptr i8, ptr %st, i64 32
  %v101 = load double, ptr %v100, align 8
  %v102 = getelementptr i8, ptr %st, i64 64
  %v103 = load double, ptr %v102, align 8
  %v104 = fadd double %v101, %v103
  %v105 = bitcast double %v104 to i64
  %v106 = and i64 %v105, 9218868437227405312
  %v107 = icmp ne i64 %v106, 9218868437227405312
  br i1 %v107, label %finite9, label %nonfinite9
nonfinite9:
  %v108 = getelementptr i8, ptr %st, i64 1280
  store i32 9, ptr %v108, align 4
  %v109 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v109, align 4
  ret void
finite9:
  %v110 = getelementptr i8, ptr %st, i64 32
  store double %v104, ptr %v110, align 8
  %v111 = getelementptr i8, ptr %st, i64 784
  store i32 1, ptr %v111, align 4
  %v112 = getelementptr i8, ptr %st, i64 1040
  store i32 1, ptr %v112, align 4
  %v113 = getelementptr i8, ptr %st, i64 1288
  %v114 = load i64, ptr %v113, align 8
  %v115 = add i64 %v114, 1
  %v116 = getelementptr i8, ptr %st, i64 1288
  store i64 %v115, ptr %v116, align 8
  %v117 = getelementptr i8, ptr %st, i64 1376
  %v118 = load i64, ptr %v117, align 8
  %v119 = add i64 %v118, 1
  %v120 = getelementptr i8, ptr %st, i64 1376
  store i64 %v119, ptr %v120, align 8
  br label %pc10
pc10: ; original PC 10
  %v121 = getelementptr i8, ptr %st, i64 1288
  %v122 = load i64, ptr %v121, align 8
  %v123 = add i64 %v122, 1
  %v124 = getelementptr i8, ptr %st, i64 1288
  store i64 %v123, ptr %v124, align 8
  %v125 = getelementptr i8, ptr %st, i64 1384
  %v126 = load i64, ptr %v125, align 8
  %v127 = add i64 %v126, 1
  %v128 = getelementptr i8, ptr %st, i64 1384
  store i64 %v127, ptr %v128, align 8
  br label %pc12
pc11: ; original PC 11
  %v129 = getelementptr i8, ptr %st, i64 32
  %v130 = load double, ptr %v129, align 8
  %v131 = getelementptr i8, ptr %st, i64 64
  %v132 = load double, ptr %v131, align 8
  %v133 = fsub double %v130, %v132
  %v134 = bitcast double %v133 to i64
  %v135 = and i64 %v134, 9218868437227405312
  %v136 = icmp ne i64 %v135, 9218868437227405312
  br i1 %v136, label %finite11, label %nonfinite11
nonfinite11:
  %v137 = getelementptr i8, ptr %st, i64 1280
  store i32 11, ptr %v137, align 4
  %v138 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v138, align 4
  ret void
finite11:
  %v139 = getelementptr i8, ptr %st, i64 32
  store double %v133, ptr %v139, align 8
  %v140 = getelementptr i8, ptr %st, i64 784
  store i32 1, ptr %v140, align 4
  %v141 = getelementptr i8, ptr %st, i64 1040
  store i32 1, ptr %v141, align 4
  %v142 = getelementptr i8, ptr %st, i64 1288
  %v143 = load i64, ptr %v142, align 8
  %v144 = add i64 %v143, 1
  %v145 = getelementptr i8, ptr %st, i64 1288
  store i64 %v144, ptr %v145, align 8
  %v146 = getelementptr i8, ptr %st, i64 1392
  %v147 = load i64, ptr %v146, align 8
  %v148 = add i64 %v147, 1
  %v149 = getelementptr i8, ptr %st, i64 1392
  store i64 %v148, ptr %v149, align 8
  br label %pc12
pc12: ; original PC 12
  %v150 = getelementptr i8, ptr %st, i64 8
  %v151 = load double, ptr %v150, align 8
  %v152 = getelementptr i8, ptr %st, i64 24
  store double %v151, ptr %v152, align 8
  %v153 = getelementptr i8, ptr %st, i64 780
  store i32 1, ptr %v153, align 4
  %v154 = getelementptr i8, ptr %st, i64 1036
  store i32 1, ptr %v154, align 4
  %v155 = getelementptr i8, ptr %st, i64 1288
  %v156 = load i64, ptr %v155, align 8
  %v157 = add i64 %v156, 1
  %v158 = getelementptr i8, ptr %st, i64 1288
  store i64 %v157, ptr %v158, align 8
  %v159 = getelementptr i8, ptr %st, i64 1400
  %v160 = load i64, ptr %v159, align 8
  %v161 = add i64 %v160, 1
  %v162 = getelementptr i8, ptr %st, i64 1400
  store i64 %v161, ptr %v162, align 8
  br label %pc13
pc13: ; original PC 13
  %v163 = getelementptr i8, ptr %st, i64 40
  %v164 = load double, ptr %v163, align 8
  %v165 = fadd double %v164, 1.0
  %v166 = bitcast double %v165 to i64
  %v167 = and i64 %v166, 9218868437227405312
  %v168 = icmp ne i64 %v167, 9218868437227405312
  br i1 %v168, label %finite13, label %nonfinite13
nonfinite13:
  %v169 = getelementptr i8, ptr %st, i64 1280
  store i32 13, ptr %v169, align 4
  %v170 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v170, align 4
  ret void
finite13:
  %v171 = getelementptr i8, ptr %st, i64 40
  store double %v165, ptr %v171, align 8
  %v172 = getelementptr i8, ptr %st, i64 788
  store i32 1, ptr %v172, align 4
  %v173 = getelementptr i8, ptr %st, i64 1044
  store i32 1, ptr %v173, align 4
  %v174 = getelementptr i8, ptr %st, i64 1288
  %v175 = load i64, ptr %v174, align 8
  %v176 = add i64 %v175, 1
  %v177 = getelementptr i8, ptr %st, i64 1288
  store i64 %v176, ptr %v177, align 8
  %v178 = getelementptr i8, ptr %st, i64 1408
  %v179 = load i64, ptr %v178, align 8
  %v180 = add i64 %v179, 1
  %v181 = getelementptr i8, ptr %st, i64 1408
  store i64 %v180, ptr %v181, align 8
  br label %pc14
pc14: ; original PC 14
  %v182 = getelementptr i8, ptr %st, i64 1288
  %v183 = load i64, ptr %v182, align 8
  %v184 = add i64 %v183, 1
  %v185 = getelementptr i8, ptr %st, i64 1288
  store i64 %v184, ptr %v185, align 8
  %v186 = getelementptr i8, ptr %st, i64 1296
  %v187 = load i64, ptr %v186, align 8
  %v188 = add i64 %v187, 1
  %v189 = getelementptr i8, ptr %st, i64 1296
  store i64 %v188, ptr %v189, align 8
  %v190 = call i32 @bender_native_poll(i32 1)
  %v191 = icmp ne i32 %v190, 0
  br i1 %v191, label %interrupt14, label %continue14
interrupt14:
  %v192 = getelementptr i8, ptr %st, i64 1280
  store i32 14, ptr %v192, align 4
  %v193 = getelementptr i8, ptr %st, i64 1284
  store i32 2, ptr %v193, align 4
  ret void
continue14:
  %v194 = getelementptr i8, ptr %st, i64 1416
  %v195 = load i64, ptr %v194, align 8
  %v196 = add i64 %v195, 1
  %v197 = getelementptr i8, ptr %st, i64 1416
  store i64 %v196, ptr %v197, align 8
  br label %pc3
}
attributes #0 = { "frame-pointer"="all" }
