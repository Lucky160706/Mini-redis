#!/bin/sh
set -e

clang++ -std=c++20 -Wall -Wextra \
  src/main.cpp \
  src/network/socket.cpp \
  src/protocol/resp.cpp \
  src/commands/command.cpp \
  src/storage/store.cpp \
  src/persistence/rdb.cpp \
  src/replication/replication.cpp \
  -o redis

exec ./redis "$@"