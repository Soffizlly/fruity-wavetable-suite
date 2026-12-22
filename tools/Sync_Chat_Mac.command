#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
/usr/bin/python3 tools/sync_antigravity_chat.py "$@"
