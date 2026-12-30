# PocketBignum

A maintained extension of [PocketBignum](https://github.com/arturo-lang/arturo/tree/ee39b97325966827dd65018262f1f7565c5c2deb/src/extras/pocketbignum), focused on correctness, security, testing, and GMP/MPFR compatibility for integration into Trust Wallet Core.

## Upstream

- Project: [Arturo](https://github.com/arturo-lang/arturo)
- Original component: `src/extras/pocketbignum`
- Pinned upstream revision: `ee39b97325966827dd65018262f1f7565c5c2deb`
- Upstream license: MIT

The original PocketBignum copyright and license notices are preserved.

## Changes and additions

Changes made in this repository are identified with `hassan:` comments in the source code.

The repository includes:

- The PocketBignum single-header implementation.
- GMP-compatible declarations in `gmp.h`.
- MPFR-compatible declarations in `mpfr.h`.
- Additional arithmetic and floating-point functionality.
- Differential tests against GMP and MPFR.
- Allocation-failure, boundary, rounding, and lifecycle tests.

## Testing

The test suite uses system GMP and MPFR as reference implementations for differential testing.

Build and run with CMake:

```bash
cmake -S . -B build-64 -DPBN_LIMB_BITS=64 -DCMAKE_BUILD_TYPE=Release
cmake --build build-64 -j$(nproc)
ctest --test-dir build-64 --output-on-failure
```

For 32-bit limbs:

```bash
cmake -S . -B build-32 -DPBN_LIMB_BITS=32 -DCMAKE_BUILD_TYPE=Release
cmake --build build-32 -j$(nproc)
ctest --test-dir build-32 --output-on-failure
```

GMP and MPFR are currently required by the test suite as reference libraries. Their use in testing does not mean they have been eliminated from all development or build workflows.

## Project status

This is an actively developed compatibility and validation effort. API coverage, numerical correctness, memory safety, and performance are being evaluated incrementally.

Passing tests do not, by themselves, establish complete GMP/MPFR compatibility or production readiness.

## Acknowledgements

This project was developed by Hassan with assistance from **OpenAI's ChatGPT**. ChatGPT was used as a development assistant for code analysis, implementation guidance, compatibility research, test design, debugging, and documentation.

All code changes, design decisions, test results, and release decisions are reviewed and validated by the project maintainer. The use of ChatGPT does not imply endorsement, certification, or maintenance of this project by OpenAI.

