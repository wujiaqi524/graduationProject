#!/usr/bin/env bash
# Source this file; variables apply only to the current shell.
export GRADUATION_DEPS="${GRADUATION_DEPS:-$HOME/.local/share/graduationProject/sysroot}"
export PATH="$GRADUATION_DEPS/usr/bin:$PATH"
export LD_LIBRARY_PATH="$GRADUATION_DEPS/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
