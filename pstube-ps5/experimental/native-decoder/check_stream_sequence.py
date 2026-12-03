#!/usr/bin/env python3
"""Compare threaded queue packets with an independent sequential demux oracle."""
import re
import sys
from pathlib import Path
expected = [tuple(line.split()) for line in Path(sys.argv[1]).read_text().splitlines()]
pattern = re.compile(r'video_stream_packet index=(\d+) bytes=(\d+) pts_us=(-?\d+) fnv64=([0-9a-f]+)')
blocks, block = [], []
for index, size, pts, digest in pattern.findall(Path(sys.argv[2]).read_text(errors='replace')):
    if index == '0':
        if len(block) == 32:
            blocks.append(block)
        block = []
    block.append((index, pts, size, digest))
if len(block) == 32:
    blocks.append(block)
assert blocks, 'No complete 32-packet streaming fingerprint block'
for block_number, actual in enumerate(blocks):
    for index, (want, got) in enumerate(zip(expected, actual)):
        assert want == got, f'Block {block_number}, packet {index}: sequential={want}, threaded={got}'
    assert len(expected) == len(actual) == 32
print(f'PASS: {len(blocks)} streamed packet sequences match all 32 sequential byte fingerprints and PTS, including seed handoff')
