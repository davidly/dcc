#!/bin/sh
exec clang -fsanitize=address,undefined -fno-omit-frame-pointer -g -O1 "$@"
