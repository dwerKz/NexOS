#!/usr/bin/env bash
# Everything that must pass before a commit.
set -euo pipefail
cd "$(dirname "$0")/../.."
SRC=$(find kernel portable bsp tests tools config applications -name '*.c' -o -name '*.h')

echo "== format";  clang-format --dry-run --Werror $SRC
echo "== host";    cmake --preset host >/dev/null; cmake --build --preset host
ctest --preset host --output-junit report.xml
echo "== arm";     cmake --preset arm >/dev/null;  cmake --build --preset arm
ctest --preset arm --output-junit report.xml
echo "== tools";   python3 -m pytest -q tests/tools
echo "== cppcheck"
cppcheck --quiet --error-exitcode=1 --enable=warning,style,performance,portability --std=c11 \
    --inline-suppr --suppress=missingIncludeSystem -Ikernel/include -Ikernel/core -Iconfig \
    -Iportable/host/test_backend -Iportable/arm/cortex_m4 kernel portable
echo "== clang-tidy (portable code, host build)"
# casting-through-void is off: the (void *) step documents alignment-checked container casts.
clang-tidy -p build/host --quiet --warnings-as-errors='*' \
    --checks='-*,clang-analyzer-*,bugprone-*,-bugprone-easily-swappable-parameters,-bugprone-casting-through-void,-clang-analyzer-security.insecureAPI.*' \
    kernel/*/*.c portable/host/test_backend/*.c
echo "ALL CHECKS PASSED"
