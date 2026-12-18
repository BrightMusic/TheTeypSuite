#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The Teyp Suite's tape tests: build and run tests/host/tape_test.c against tape.c and the sequencer that plays it (seq.c,
# pattern.c; no libm, no synth: the sequencer only needs synth.h's enums).
#   sh tests/host/tape_test.sh
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
mkdir -p build/host
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DPLAT_HOST \
    -Iapp -Iapp/seq -Iapp/dsp -Ibase/include \
    -o build/host/tape_test tests/host/tape_test.c app/seq/seq.c app/seq/pattern.c app/seq/tape.c
build/host/tape_test
