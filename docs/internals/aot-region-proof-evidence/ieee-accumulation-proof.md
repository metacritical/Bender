# Bounded additive induction: RN rounding and iteration derivation

AI-authored derivation under user direction, independently reviewed by Opus. Conditional on strictbinary64 RN ties-to-even, FLT_EVAL_METHOD0, no contraction/reassociation/fastmath, gradual underflow—the same certificate FP obligations as the norm rule. Facts are semantic finite intervals, not native representation tags.

## Counter and per-iteration contribution

The unique loopcounter initializes exact0, uniqueunit+1 is dominated by `counter < bound` trueedge and dominates solebackedge. Bound argument is checked finite[lo,hi],0≤lo≤hi≤INT32MAX and never written throughloop; additiveV1 refuses any loopcapture/effect. Hence the total traversals are atmostn=ceil(hi)≤INT32MAX even for fractionalhi (2.5permits3iterations). Counter is seeded [0,n] at header; on trueedge it is [0,max(0,n−1)]. When n=0 the trueedge is actually unreachable; retaining [0,0] is a safe overapproximation, not execution permission.

Each candidate accumulator has finite prefixinitializer. Its only allowed writes are `add/sub acc acc f`, atmostonce per header→latch path. Forward DAG max-write-count joins enforce this. Every other read of acc, crossaccumulatorcontribution, reassignment or secondwrite refuses. All loopwrittenother slots starttop so a contribution read before a later write is not assumed stable. Execute the DAG using only guarded/constants/exactcounter/independentlyknown finite facts; B is maximum absolute endpoint of the resulting contribution interval over all reachable write sites. Skippedwrites are zero contributions. Branchweighted/max-path proof is generic, not an opcode-PC fixture.

## Floating recurrence bound

Write a_k=RN(a_(k−1) ± f_k), |f_k|≤B. For normal results, RNrelativeerror≤u=2^-53. Subnormal sums of two binary64 inputs are exact when in the gradualunderflow range; an added η/2 absolute term (η=2^-1074) is conservative regardless. Taking magnitudes and unrolling gives

    |a_k| ≤ (1+u)^k (|a_0| + kB + kη).

For k≤n≤2^31−1, ku<2^-22. Using log(1+u)≤u and exp(t)≤1+2t for 0≤t≤1/2 yields

    (1+u)^k ≤ exp(ku) ≤ 1+2ku < 1+2^-21.

Thus tiny accumulatedrounding is safely absorbed by a factor4, not a perstepdoubling. A naive `2*n*B` without bounding k/u would be unjustified in general. Implementation computes product=RN(nB), target=RN(4*RN(RN(max|a0|+product)+RN(nη))) and chooses the next containing poweroftwo radius. Atmostthree finite positive scale/add RNroundings have relative loss tiny compared with4: target≥3.99*(max|a0|+nB) where normal, with minnormalfloor covering underflow. Therefore radius encloses every k≤n result, including subnormalinitializers/contributions. Intermediate recurrence values remain farbelowoverflow because radius≤2^500.

The rule refuses if rounded nB>2^500 or target>2^500, or either is nonfinite; targetmargin itself is the operative limit (e.g. a0=0,n=1,B=2^498 yieldsradius2^500 andaccepts; nextrepresentableB refuses). Initial magnitude2^498 with n=0 similarlyaccepts, itsnextrepresentablevalue refuses. It never widens overflow to a finitefact. All theoremclosedfacts remain conditional on originalguard checks and effectfreeCFG; they do not permit reordered arithmetic, polling, capturecache or suppressedpublication.

## Reviewed adversarial evidence

Original asm tests prevent compilerDCE from removing intendedbadwrites: overwrite→accumulation-write, twowrites→multiple-accumulations-per-iteration, write/skipdiamond andboundmax, stalecontribution→unbounded-contribution, crossaccumulator/dependentread/reversedoperands refuse, bodyboundwrite/headerLDU/negativelo refuse, fractionalhi→ceil, product/initializerbothsides2^500margin. Existingweighted/extraordinarysource certifies; NaN/Infguardbounds never provefinite. Testoracle/differentialchecks corroborate but do not replace induction.
