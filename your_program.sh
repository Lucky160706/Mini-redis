#!/bin/sh

set -e

cd "$(dirname "$0")"

# Create the local build directory.
mkdir -p build-local

# Compile the Redis server.
clang++ -std=c++23 -pthread src/*.cpp -o build-local/redis

# Start the Redis server.
exec ./build-local/redis "$@"