#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The recordings LoFM-1's samples are made from: tools/samples/fetch.py.
exec python3 "$(dirname "$0")/fetch.py"
