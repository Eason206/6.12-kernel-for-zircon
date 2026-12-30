#!/usr/bin/env bash
set -euo pipefail
rev=af63e347589d2845d9db5a2775388cdc966b2a12
mkdir -p work
mkdir work/ack73
curl -fL --retry 2 "https://android.googlesource.com/kernel/common/+archive/$rev.tar.gz" -o work/ack73.tar.gz
tar xzf work/ack73.tar.gz -C work/ack73
test "$(sed -n 's/^SUBLEVEL = //p' work/ack73/Makefile |head -1)" = 2
