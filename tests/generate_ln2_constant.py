
#!/usr/bin/env python3

import gmpy2
from gmpy2 import mpfr, mpz
from pathlib import Path

BITS = 4096
GUARD_BITS = 256
OUTPUT = Path("tests/pbf_ln2_4096.h")


def generate():
    # Compute ln(2) with substantially more precision than required.
    with gmpy2.context(
        precision=BITS + GUARD_BITS,
        round=gmpy2.RoundDown,
    ):
        ln2_lower = gmpy2.log(mpfr(2))

    with gmpy2.context(
        precision=BITS + GUARD_BITS,
        round=gmpy2.RoundUp,
    ):
        ln2_upper = gmpy2.log(mpfr(2))

    scale = mpz(1) << BITS

    # Directed conversion to integer bounds.
    with gmpy2.context(
        precision=BITS + GUARD_BITS,
        round=gmpy2.RoundDown,
    ):
        lower_scaled = ln2_lower * scale
        L = mpz(gmpy2.floor(lower_scaled))

    with gmpy2.context(
        precision=BITS + GUARD_BITS,
        round=gmpy2.RoundUp,
    ):
        upper_scaled = ln2_upper * scale
        U = mpz(gmpy2.ceil(upper_scaled))

    # For this irrational constant, the interval should be exactly
    # one integer unit wide.
    assert U == L + 1, (
        f"Unexpected interval width: {U - L}"
    )

    # Independent high-precision enclosure check.
    with gmpy2.context(
        precision=BITS + GUARD_BITS + 128,
        round=gmpy2.RoundDown,
    ):
        check_lower = gmpy2.log(mpfr(2))
        assert mpfr(L) / scale <= check_lower

    with gmpy2.context(
        precision=BITS + GUARD_BITS + 128,
        round=gmpy2.RoundUp,
    ):
        check_upper = gmpy2.log(mpfr(2))
        assert check_upper <= mpfr(U) / scale

    return L, U


def format_hex(value):
    # Exactly 1024 hexadecimal digits, without a 0x prefix.
    return format(int(value), "01024x")


def write_header(L, U):
    lower_hex = format_hex(L)
    upper_hex = format_hex(U)

    content = f"""\
#ifndef PBF_LN2_4096_H
#define PBF_LN2_4096_H

#include <stdint.h>

/* hassan: Certified fixed-point ln(2) interval.
 *
 * L = floor(2^4096 * ln(2))
 * U = L + 1
 *
 * Therefore:
 *     L / 2^4096 < ln(2) < U / 2^4096
 *
 * Each hexadecimal string contains exactly 4096 bits.
 * Generated with MPFR directed rounding.
 */

#define PBF_LN2_4096_BITS 4096

static const char pbf_ln2_lower_hex[1025] =
    "{lower_hex}";

static const char pbf_ln2_upper_hex[1025] =
    "{upper_hex}";

#endif
"""

    OUTPUT.write_text(content, encoding="ascii")


def main():
    L, U = generate()
    write_header(L, U)

    print(f"Generated: {OUTPUT}")
    print(f"Precision: {BITS} bits")
    print(f"Lower: 0x{format_hex(L)}")
    print(f"Upper: 0x{format_hex(U)}")
    print("Interval width: 1")
    print("Verification: PASS")


if __name__ == "__main__":
    main()
