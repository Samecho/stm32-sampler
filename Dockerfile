FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends gcc-arm-none-eabi libnewlib-arm-none-eabi cmake ninja-build gcc libc6-dev git ca-certificates python3 && rm -rf /var/lib/apt/lists/*
WORKDIR /work
