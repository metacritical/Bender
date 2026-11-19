# V0 squared-norm bound: explicit IEEE-754 derivation

AI-authored proof clarification after Luna review. This defines the exact execution assumptions of the certificate obligation `:fp-mode :strict-binary64-no-contraction`: **IEEE-754 binary64 round-to-nearest, ties-to-even (RN), FLT_EVAL_METHOD=0, separate rounded multiplications and addition (no FMA/contraction or reassociation), gradual underflow (no FTZ/DAZ), and no fast-math assumptions**. The verifier does not inspect the host floating-point control register; a future consumer must establish these obligations at execution. Other rounding/evaluation modes are not authorized by this certificate. Earlier comments describing all IEEE modes are not a broader authorization.

Let η=2^-1074 (minimum positive subnormal), N=2^-1022 (minimum positive normal), and u=2^-53. Let finite binary64 component values x,y be the **same current versions** used by their checked square instructions. The verifier separately proves their arithmetic finite before applying this norm rule. Let

    a = RN(x*x), b = RN(y*y), s = RN(a+b).

The theorem's continuing ordered edge establishes s≤R, where R≥1 is its finite positive threshold. Squares a,b are nonnegative, including signed zero as a nonnegative numeric value. RN is monotone and RN(a)=a, so a≤RN(a+b)=s≤R, and likewise b≤R. The argument depends on both square temporaries surviving unchanged until the sum/comparison and component versions surviving until the backedge; the recognizer checks these dependencies and dominance.

## Normal rounded square

When a≥N, RN's relative error implies

    x² ≤ a/(1-u) ≤ a*(1+2^-52).

The second inequality follows from u≤1/2 and 1/(1-u)≤1+2u. It remains valid at the normal/subnormal transition using the RN absolute-error bound. Consequently

    |x| ≤ sqrt(R*(1+2^-52)) < 2*sqrt(R) ≤ radius.

The selected radius is a power of two with radius²≥4R. This margin deliberately avoids asserting the tight real bound sqrt(R) from a rounded square test.

## Zero rounded square (underflow)

If a=0, RN implies 0≤x²≤η/2 (ties-to-even can select zero), hence x²<η. Because R≥1 and η≪1, |x|<sqrt(η)<sqrt(R)<radius. This covers ±0 and sufficiently small normal or subnormal components whose square rounds to zero; it does not assume a number tag implies finiteness.

## Nonzero subnormal rounded square

The normal relative-error formula must **not** be applied to a nonzero subnormal. RN instead gives x²≤a+η/2. Since a≥η, x²≤1.5a≤1.5R<4R, and therefore |x|<2sqrt(R)≤radius. Together with the zero and normal cases this completes the bound for every finite component admitted by the prior arithmetic proof. The same derivation applies to y.

## Strictness and classification

The bytecode comparator is ordered `s > R`; continuing is its false branch. Under prior finiteness, this is exactly s≤R, including equality and signed zero. NaN cannot be interpreted as a bounded continuing value merely because `NaN > R` is false: the rule requires separately established finite component and arithmetic facts. Inf/NaN inputs and FTZ/DAZ/non-RN execution are outside this theorem's authorized domain. The test oracle explicitly checks equality, adjacent component encodings, and the first escaping adjacent encoding.

`test/native-region-norm-ieee.c` is an independent concrete RN boundary oracle, not verifier authority. It reads the certified R/radius values from command arguments and tests bit-specific boundary/underflow cases with actual separate rounded operations, plus classification expected values. Test output and command are archived in `ieee-boundary-test.log`. No emitter or runtime production change is made by this clarification.
