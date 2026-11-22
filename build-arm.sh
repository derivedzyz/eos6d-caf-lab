#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
cd "$(dirname "$0")"
: "${ARM_BINPATH:?Set the GNU Arm Embedded 10.3 bin directory}"
mkdir -p build
components=()
for component in caf6_service caf6_app caf118_binding caf118_native caf118_boot caf118_movie_menu caf118_liveview caf118_guard caf118_worker caf118_memory; do
    "$ARM_BINPATH/arm-none-eabi-gcc" -std=c99 -Os -march=armv5te -marm -mfloat-abi=soft \
        -ffreestanding -fno-builtin -Wall -Wextra -Werror -Wno-unused-function -Iinclude \
        -c "src/$component.c" -o "build/$component.o"
    components+=("build/$component.o")
done
"$ARM_BINPATH/arm-none-eabi-gcc" -march=armv5te -marm -c src/caf118_request.S -o build/caf118_request.o
components+=(build/caf118_request.o)
"$ARM_BINPATH/arm-none-eabi-gcc" -march=armv5te -marm -nostdlib -T extension.ld \
    -Wl,-Map,build/caf118_extension.map "${components[@]}" -lgcc -o build/caf118_extension.elf
"$ARM_BINPATH/arm-none-eabi-objcopy" -O binary build/caf118_extension.elf build/caf118_extension.bin
"$ARM_BINPATH/arm-none-eabi-size" build/caf118_extension.elf
echo 'Built ARM extension only; this binary is not an installable FIR.'
