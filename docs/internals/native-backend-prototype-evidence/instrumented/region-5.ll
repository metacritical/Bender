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
  store i32 14, ptr %v32, align 4
  %v33 = getelementptr i8, ptr %st, i64 1284
  store i32 0, ptr %v33, align 4
  ret void
pc2: ; original PC 2
  %v34 = getelementptr i8, ptr %st, i64 536
  store i32 1, ptr %v34, align 4
  %v35 = getelementptr i8, ptr %st, i64 792
  store i32 2, ptr %v35, align 4
  %v36 = getelementptr i8, ptr %st, i64 1048
  store i32 1, ptr %v36, align 4
  %v37 = getelementptr i8, ptr %st, i64 1288
  %v38 = load i64, ptr %v37, align 8
  %v39 = add i64 %v38, 1
  %v40 = getelementptr i8, ptr %st, i64 1288
  store i64 %v39, ptr %v40, align 8
  %v41 = getelementptr i8, ptr %st, i64 1320
  %v42 = load i64, ptr %v41, align 8
  %v43 = add i64 %v42, 1
  %v44 = getelementptr i8, ptr %st, i64 1320
  store i64 %v43, ptr %v44, align 8
  br label %pc3
pc3: ; original PC 3
  %v45 = getelementptr i8, ptr %st, i64 1288
  %v46 = load i64, ptr %v45, align 8
  %v47 = add i64 %v46, 1
  %v48 = getelementptr i8, ptr %st, i64 1288
  store i64 %v47, ptr %v48, align 8
  br i1 false, label %taken3, label %fallthrough3
fallthrough3:
  %v49 = getelementptr i8, ptr %st, i64 1328
  %v50 = load i64, ptr %v49, align 8
  %v51 = add i64 %v50, 1
  %v52 = getelementptr i8, ptr %st, i64 1328
  store i64 %v51, ptr %v52, align 8
  br label %pc4
taken3:
  %v53 = getelementptr i8, ptr %st, i64 1328
  %v54 = load i64, ptr %v53, align 8
  %v55 = add i64 %v54, 1
  %v56 = getelementptr i8, ptr %st, i64 1328
  store i64 %v55, ptr %v56, align 8
  br label %pc4
pc4: ; original PC 4
  %v57 = getelementptr i8, ptr %st, i64 792
  store i32 3, ptr %v57, align 4
  %v58 = getelementptr i8, ptr %st, i64 1048
  store i32 1, ptr %v58, align 4
  %v59 = getelementptr i8, ptr %st, i64 1288
  %v60 = load i64, ptr %v59, align 8
  %v61 = add i64 %v60, 1
  %v62 = getelementptr i8, ptr %st, i64 1288
  store i64 %v61, ptr %v62, align 8
  %v63 = getelementptr i8, ptr %st, i64 1336
  %v64 = load i64, ptr %v63, align 8
  %v65 = add i64 %v64, 1
  %v66 = getelementptr i8, ptr %st, i64 1336
  store i64 %v65, ptr %v66, align 8
  br label %pc5
pc5: ; original PC 5
  %v67 = getelementptr i8, ptr %st, i64 1288
  %v68 = load i64, ptr %v67, align 8
  %v69 = add i64 %v68, 1
  %v70 = getelementptr i8, ptr %st, i64 1288
  store i64 %v69, ptr %v70, align 8
  br i1 false, label %taken5, label %fallthrough5
fallthrough5:
  %v71 = getelementptr i8, ptr %st, i64 1344
  %v72 = load i64, ptr %v71, align 8
  %v73 = add i64 %v72, 1
  %v74 = getelementptr i8, ptr %st, i64 1344
  store i64 %v73, ptr %v74, align 8
  br label %pc6
taken5:
  %v75 = getelementptr i8, ptr %st, i64 1344
  %v76 = load i64, ptr %v75, align 8
  %v77 = add i64 %v76, 1
  %v78 = getelementptr i8, ptr %st, i64 1344
  store i64 %v77, ptr %v78, align 8
  br label %pc6
pc6: ; original PC 6
  %v79 = getelementptr i8, ptr %st, i64 796
  store i32 3, ptr %v79, align 4
  %v80 = getelementptr i8, ptr %st, i64 1052
  store i32 1, ptr %v80, align 4
  %v81 = getelementptr i8, ptr %st, i64 1288
  %v82 = load i64, ptr %v81, align 8
  %v83 = add i64 %v82, 1
  %v84 = getelementptr i8, ptr %st, i64 1288
  store i64 %v83, ptr %v84, align 8
  %v85 = getelementptr i8, ptr %st, i64 1352
  %v86 = load i64, ptr %v85, align 8
  %v87 = add i64 %v86, 1
  %v88 = getelementptr i8, ptr %st, i64 1352
  store i64 %v87, ptr %v88, align 8
  br label %pc7
pc7: ; original PC 7
  %v89 = getelementptr i8, ptr %st, i64 796
  store i32 3, ptr %v89, align 4
  %v90 = getelementptr i8, ptr %st, i64 1052
  store i32 1, ptr %v90, align 4
  %v91 = getelementptr i8, ptr %st, i64 1288
  %v92 = load i64, ptr %v91, align 8
  %v93 = add i64 %v92, 1
  %v94 = getelementptr i8, ptr %st, i64 1288
  store i64 %v93, ptr %v94, align 8
  %v95 = getelementptr i8, ptr %st, i64 1360
  %v96 = load i64, ptr %v95, align 8
  %v97 = add i64 %v96, 1
  %v98 = getelementptr i8, ptr %st, i64 1360
  store i64 %v97, ptr %v98, align 8
  br label %pc8
pc8: ; original PC 8
  %v99 = getelementptr i8, ptr %st, i64 536
  store i32 1, ptr %v99, align 4
  %v100 = getelementptr i8, ptr %st, i64 792
  store i32 2, ptr %v100, align 4
  %v101 = getelementptr i8, ptr %st, i64 1048
  store i32 1, ptr %v101, align 4
  %v102 = getelementptr i8, ptr %st, i64 1288
  %v103 = load i64, ptr %v102, align 8
  %v104 = add i64 %v103, 1
  %v105 = getelementptr i8, ptr %st, i64 1288
  store i64 %v104, ptr %v105, align 8
  %v106 = getelementptr i8, ptr %st, i64 1368
  %v107 = load i64, ptr %v106, align 8
  %v108 = add i64 %v107, 1
  %v109 = getelementptr i8, ptr %st, i64 1368
  store i64 %v108, ptr %v109, align 8
  br label %pc9
pc9: ; original PC 9
  %v110 = getelementptr i8, ptr %st, i64 536
  %v111 = load i32, ptr %v110, align 4
  %v112 = getelementptr i8, ptr %st, i64 540
  store i32 %v111, ptr %v112, align 4
  %v113 = getelementptr i8, ptr %st, i64 796
  store i32 2, ptr %v113, align 4
  %v114 = getelementptr i8, ptr %st, i64 1052
  store i32 1, ptr %v114, align 4
  %v115 = getelementptr i8, ptr %st, i64 1288
  %v116 = load i64, ptr %v115, align 8
  %v117 = add i64 %v116, 1
  %v118 = getelementptr i8, ptr %st, i64 1288
  store i64 %v117, ptr %v118, align 8
  %v119 = getelementptr i8, ptr %st, i64 1376
  %v120 = load i64, ptr %v119, align 8
  %v121 = add i64 %v120, 1
  %v122 = getelementptr i8, ptr %st, i64 1376
  store i64 %v121, ptr %v122, align 8
  br label %pc10
pc10: ; original PC 10
  %v123 = getelementptr i8, ptr %st, i64 16
  %v124 = load double, ptr %v123, align 8
  %v125 = getelementptr i8, ptr %st, i64 8
  %v126 = load double, ptr %v125, align 8
  %v127 = fadd double %v124, %v126
  %v128 = bitcast double %v127 to i64
  %v129 = and i64 %v128, 9218868437227405312
  %v130 = icmp ne i64 %v129, 9218868437227405312
  br i1 %v130, label %finite10, label %nonfinite10
nonfinite10:
  %v131 = getelementptr i8, ptr %st, i64 1280
  store i32 10, ptr %v131, align 4
  %v132 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v132, align 4
  ret void
finite10:
  %v133 = getelementptr i8, ptr %st, i64 16
  store double %v127, ptr %v133, align 8
  %v134 = getelementptr i8, ptr %st, i64 776
  store i32 1, ptr %v134, align 4
  %v135 = getelementptr i8, ptr %st, i64 1032
  store i32 1, ptr %v135, align 4
  %v136 = getelementptr i8, ptr %st, i64 1288
  %v137 = load i64, ptr %v136, align 8
  %v138 = add i64 %v137, 1
  %v139 = getelementptr i8, ptr %st, i64 1288
  store i64 %v138, ptr %v139, align 8
  %v140 = getelementptr i8, ptr %st, i64 1384
  %v141 = load i64, ptr %v140, align 8
  %v142 = add i64 %v141, 1
  %v143 = getelementptr i8, ptr %st, i64 1384
  store i64 %v142, ptr %v143, align 8
  br label %pc11
pc11: ; original PC 11
  %v144 = getelementptr i8, ptr %st, i64 24
  %v145 = load double, ptr %v144, align 8
  %v146 = fadd double %v145, 1.0
  %v147 = bitcast double %v146 to i64
  %v148 = and i64 %v147, 9218868437227405312
  %v149 = icmp ne i64 %v148, 9218868437227405312
  br i1 %v149, label %finite11, label %nonfinite11
nonfinite11:
  %v150 = getelementptr i8, ptr %st, i64 1280
  store i32 11, ptr %v150, align 4
  %v151 = getelementptr i8, ptr %st, i64 1284
  store i32 1, ptr %v151, align 4
  ret void
finite11:
  %v152 = getelementptr i8, ptr %st, i64 24
  store double %v146, ptr %v152, align 8
  %v153 = getelementptr i8, ptr %st, i64 780
  store i32 1, ptr %v153, align 4
  %v154 = getelementptr i8, ptr %st, i64 1036
  store i32 1, ptr %v154, align 4
  %v155 = getelementptr i8, ptr %st, i64 1288
  %v156 = load i64, ptr %v155, align 8
  %v157 = add i64 %v156, 1
  %v158 = getelementptr i8, ptr %st, i64 1288
  store i64 %v157, ptr %v158, align 8
  %v159 = getelementptr i8, ptr %st, i64 1392
  %v160 = load i64, ptr %v159, align 8
  %v161 = add i64 %v160, 1
  %v162 = getelementptr i8, ptr %st, i64 1392
  store i64 %v161, ptr %v162, align 8
  br label %pc12
pc12: ; original PC 12
  %v163 = getelementptr i8, ptr %st, i64 24
  %v164 = load double, ptr %v163, align 8
  %v165 = getelementptr i8, ptr %st, i64 0
  %v166 = load double, ptr %v165, align 8
  %v167 = fcmp olt double %v164, %v166
  %v168 = zext i1 %v167 to i32
  %v169 = getelementptr i8, ptr %st, i64 544
  store i32 %v168, ptr %v169, align 4
  %v170 = getelementptr i8, ptr %st, i64 800
  store i32 2, ptr %v170, align 4
  %v171 = getelementptr i8, ptr %st, i64 1056
  store i32 1, ptr %v171, align 4
  %v172 = getelementptr i8, ptr %st, i64 1288
  %v173 = load i64, ptr %v172, align 8
  %v174 = add i64 %v173, 1
  %v175 = getelementptr i8, ptr %st, i64 1288
  store i64 %v174, ptr %v175, align 8
  %v176 = getelementptr i8, ptr %st, i64 1400
  %v177 = load i64, ptr %v176, align 8
  %v178 = add i64 %v177, 1
  %v179 = getelementptr i8, ptr %st, i64 1400
  store i64 %v178, ptr %v179, align 8
  br label %pc13
pc13: ; original PC 13
  %v180 = getelementptr i8, ptr %st, i64 1288
  %v181 = load i64, ptr %v180, align 8
  %v182 = add i64 %v181, 1
  %v183 = getelementptr i8, ptr %st, i64 1288
  store i64 %v182, ptr %v183, align 8
  %v184 = getelementptr i8, ptr %st, i64 544
  %v185 = load i32, ptr %v184, align 4
  %v186 = icmp ne i32 %v185, 0
  br i1 %v186, label %taken13, label %fallthrough13
fallthrough13:
  %v187 = getelementptr i8, ptr %st, i64 1408
  %v188 = load i64, ptr %v187, align 8
  %v189 = add i64 %v188, 1
  %v190 = getelementptr i8, ptr %st, i64 1408
  store i64 %v189, ptr %v190, align 8
  %v191 = getelementptr i8, ptr %st, i64 1280
  store i32 14, ptr %v191, align 4
  %v192 = getelementptr i8, ptr %st, i64 1284
  store i32 0, ptr %v192, align 4
  ret void
taken13:
  %v193 = getelementptr i8, ptr %st, i64 1296
  %v194 = load i64, ptr %v193, align 8
  %v195 = add i64 %v194, 1
  %v196 = getelementptr i8, ptr %st, i64 1296
  store i64 %v195, ptr %v196, align 8
  %v197 = call i32 @bender_native_poll(i32 1)
  %v198 = icmp ne i32 %v197, 0
  br i1 %v198, label %interrupt13, label %continue13
interrupt13:
  %v199 = getelementptr i8, ptr %st, i64 1280
  store i32 13, ptr %v199, align 4
  %v200 = getelementptr i8, ptr %st, i64 1284
  store i32 2, ptr %v200, align 4
  ret void
continue13:
  %v201 = getelementptr i8, ptr %st, i64 1408
  %v202 = load i64, ptr %v201, align 8
  %v203 = add i64 %v202, 1
  %v204 = getelementptr i8, ptr %st, i64 1408
  store i64 %v203, ptr %v204, align 8
  br label %pc0
}
attributes #0 = { "frame-pointer"="all" }
