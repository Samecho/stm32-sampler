#!/usr/bin/env bash
set -euo pipefail
mkdir -p out
cc -std=c11 -Wall -Wextra -Werror -Isrc src/frame.c test/frame_test.c -o out/frame-test
out/frame-test
cc -std=c11 -Wall -Wextra -Werror -Isrc src/frame.c test/queue_model.c -o out/queue-model
out/queue-model > out/queue-model.csv
python3 -m unittest discover -s test -p 'test_*.py'

build() {
    local name=$1
    shift
    cmake -S . -B "build/$name" -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake \
        -DFETCHCONTENT_BASE_DIR=/vendor -DCMAKE_BUILD_TYPE=Release "$@"
    cmake --build "build/$name" --parallel 4
    cp "build/$name/sampler.elf" "out/$name.elf"
}
build dma -DSAMPLE_HZ=1000 -DUART_BAUD=115200
build polling -DSAMPLE_HZ=1000 -DUART_BAUD=115200 -DPOLLING=ON
build overload -DSAMPLE_HZ=1000 -DUART_BAUD=9600
build watchdog -DSAMPLE_HZ=1000 -DUART_BAUD=115200 -DSTALL_AFTER_FRAMES=32
