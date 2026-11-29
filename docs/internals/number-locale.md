# Numeric locale audit (AI-authored)

Language number text uses the C numeric locale, including user-facing floating
conversions in string/format and buffer/format. Dates remain locale-aware.
The existing libc algorithm, precision, exponent spelling, padding and rounding
are unchanged. In particular describe still uses DBL_DIG significant digits and
normalizes negative zero; it is not an exact arbitrary-double serializer. JDN
uses 17 significant digits, preserves finite doubles, and rejects NaN/infinity.
Changing these existing C-locale contracts is intentionally out of scope.

## Conversion inventory

Locations below refer to the source before this patch (the helper shifts the
last strtod.c location). No libc strtod/strtof/sscanf number parsing exists in
src/core.

* pp.c:46-59 number_to_string_b: describe, string, pp, %q, %v/%V and ordinary
  printed numbers. snprintf %.0f or %.15g; formerly locale-sensitive.
* pp.c:75 integer_to_string_b: explicit decimal digit extraction, no locale.
* pp.c:399-404 JDN number output delegates to buffer_dtostr; non-finites rejected.
* strtod.c:534-547 buffer_dtostr: snprintf %.17g; formerly replaced commas only.
* pp.c:982,988,994,1002 and 1168,1177,1185: integer snprintf format conversions;
  no floating decimal point. The format grammar disallows grouping flags.
* pp.c:1013,1196: C varargs and language-value floating snprintf conversions,
  respectively; shared by string/format, buffer/format, formatted IO and runtime
  diagnostics. Includes a/A, e/E, f, g/G; formerly locale-sensitive.
* pp.c:1030,1204: string snprintf conversions, no numeric conversion.
* corelib.c:409 scan-number -> scan_number_base; parse.c:463,466 reader ->
  scan_numeric/scan_number; peg.c:461 numeric capture -> scan_number_base.
* strtod.c:252-399 explicit radix/mantissa/exponent parser, literal '.' handling;
  strtod.c:404,466,486,500 integer/suffixed-number parsing: explicit digit parser.
* inttypes.c:128,156 string constructors -> custom signed/unsigned integer
  scanners; inttypes.c:76,82 integer text via snprintf PRId64/PRIu64.
* marsh.c:535,571 numeric encoding and :1639,1653 decoding are binary, not text.
  No JSON module in src/core; JDN is the text data representation above.
* os.c:2013-2042 os/strftime -> libc strftime, intentionally locale-aware under
  its documented ISO C89 contract. os/date uses numeric calendar fields, not a
  number text parser. os.c:2154 os/setlocale remains process-wide.
* Other snprintf sites: corelib.c:73 configuration versions, ev.c:4387,4919
  error codes/pipe names, net.c:413 and os.c:2684 paths, os.c:1369 error code,
  vm.c:4474,4481 hash/path, tvec.c:219 lengths, proc.c:3083,3101 and
  gc_mark.c:191,199/gc_sweep.c:180/gc_teardown.c:63 diagnostics. These contain
  only integers/pointers/strings, not floating-point number text. Direct libc
  fprintf diagnostics in vm.c:157,168,1822 and gc_pressure.c:76 print floats
  in the process locale; language formatted output routes through pp.c.

## Implementation and concurrency

An immutable C numeric locale is initialized once, using pthread_once on POSIX
and InitOnceExecuteOnce on Windows. Darwin/FreeBSD and Windows use explicit
locale snprintf variants; other POSIX systems temporarily select the immutable
locale with thread-local uselocale and restore the prior locale immediately.
In these normal paths no process-global setlocale or localeconv pointer is used. Thus concurrent
lanes have no shared mutable formatting state, and a process locale change
cannot change the selected numeric convention. Concurrent setlocale itself
retains its platform limitations for other locale-aware OS operations.
The locale object intentionally lives for the process lifetime. If pthread_once
fails, the portable fallback is used; failure to restore a thread locale panics.
On Windows the required length is computed separately so truncation follows the
C99 snprintf return and termination contract.

Targets lacking LC_NUMERIC_MASK select a portable snprintf/localeconv fallback;
BENDER_NUMBER_LOCALE_FALLBACK explicitly selects it for verification. It replaces
the full decimal-point string, compacts multibyte separators, and restores
field-width padding lost to compaction before applying caller truncation. This fallback inherits libc's restriction against concurrent
process-wide setlocale (ordinary concurrent formatting remains safe). Targets
without thread-local locale support cannot provide a stronger setlocale race
guarantee using portable C alone.

## Upstream check

Fetched https://raw.githubusercontent.com/janet-lang/janet/master/src/core/pp.c
on 2026-11-29. Upstream still calls plain snprintf at lines 57,1044,1227 for
these floating paths, so the same process-locale dependency remains upstream.
