#!/bin/sh
set -e

clang++ -std=c++20 -Wall -Wextra \
  src/main.cpp \
  src/network/socket.cpp \
  src/protocol/resp.cpp \
  src/commands/command.cpp \
  src/storage/store.cpp \
  src/config/config.hpp \
  -o redis

exec ./redis