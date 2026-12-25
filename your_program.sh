#!/bin/sh
set -e

clang++ -std=c++20 -Wall -Wextra \
  src/main.cpp \
  src/network/socket.cpp \
  -o redis

exec ./redis