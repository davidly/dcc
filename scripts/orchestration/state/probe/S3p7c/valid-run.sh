#!/bin/bash
# valid-run.sh <cand.c>: strict C99 + builds with ASan/UBSan and runs to completion (rc 0) within 3 s (no infinite loops, no UB hit)
f=$(readlink -f "$1")
clang -fsyntax-only -std=c99 -pedantic-errors -Wall -Wextra -Werror -Wno-unused-variable -Wno-unused-function \
    -Wno-unused-but-set-variable -Wno-unused-parameter -Wno-unused-value -Wno-parentheses -Wno-sign-compare \
    -Wno-dangling-else -Wno-shadow "$f" || exit 1
clang -std=c99 -w -fsanitize=address,undefined -fno-sanitize-recover=all "$f" -o ./cand.exe || exit 1
timeout -k 1 3 ./cand.exe > /dev/null || exit 1
exit 0
