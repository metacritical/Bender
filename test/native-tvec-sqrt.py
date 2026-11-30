#!/usr/bin/env python3
"""AI-authored sqrt differential, reusing the division focused matrix."""
import pathlib
# Execute the shared driver with a sqrt fixture and sqrt-specific source proof.
source = pathlib.Path('test/native-tvec-division.py').read_text()
source = source.replace("/ 'division'", "/ 'sqrt'").replace('native-tvec-division.ben', 'native-tvec-sqrt.ben')
source = source.replace("assert 'bender_unwrap_number(bender_numeric_divide_shared(nr' in text", "assert 'bender_unwrap_cfunction(d->constants[' in text")
# The exact VM cfunction is deliberately not reimplemented: a negative-sqrt
# normalization mutant substitutes an unnormalized negative NaN in the raw local.
source = source[:source.index("    nan_mutant = root / 'nan-bits.c'")] + '''    mutant = root / 'nan-bits.c'
    changed, count = re.subn(r'(nr\\d+)( = bender_unwrap_number\\(bender_unwrap_cfunction[^;]+;)', r'\\1\\2 if (isnan(\\1)) { uint64_t bits; memcpy(&bits, &\\1, 8); bits ^= UINT64_C(0x8000000000000000); memcpy(&\\1, &bits, 8); }', text)
    assert count
    mutant.write_text(changed)
    assert not check(source=mutant), 'sqrt NaN-bit mutant survived'
    print('sqrt differential/deopt/budgets/ASan/UBSan and NaN-bit mutant:', strips, pcs)
'''
exec(compile(source, __file__, 'exec'))
