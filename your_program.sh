#!/bin/sh
set -e

g++ -std=c++20 -Wall -Wextra \
  src/main.cpp \
  src/network/socket.cpp \
  src/protocol/resp.cpp \
  src/commands/command.cpp \
  src/storage/store.cpp \
  src/persistence/rdb.cpp \
  src/replication/replication.cpp \
  src/config/config.cpp \
  src/server/connection.cpp \
  src/pubsub/pubsub.cpp \
  src/storage/sorted_set.cpp \
  src/persistence/aof.cpp \
  src/server/server.cpp \
  -o redis

exec ./redis "$@"