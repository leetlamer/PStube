#!/usr/bin/env python3
"""Compare partial native YUV grids to exact VP9 input, aligning by source PTS."""
import argparse
import hashlib
import json
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path
from compare_picture_audit import grid, chroma_grid


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('ivf', type=Path)
    parser.add_argument('samples', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.ivf.stat().st_size > 128 * 1024 * 1024 or args.samples.stat().st_size > 32 * 1024 * 1024:
        raise ValueError('Capture exceeds diagnostic bounds')
    raw = args.samples.read_bytes()
    if len(raw) < 32 or raw[:8] != b'PSTAUD02':
        raise ValueError('Invalid sample header')
    width, height, gw, gh, count = struct.unpack_from('<5I', raw, 8)
    if not (0 < width <= 4096 and 0 < height <= 2160 and not width % 2 and not height % 2 and (gw, gh) == (64, 36) and count <= 1200):
        raise ValueError('Invalid dimensions/count')
    plane = gw * gh
    record = 8 + 3 * plane
    if len(raw) != 32 + count * record:
        raise ValueError('Invalid sample length')
    native = {}
    for i in range(count):
        at = 32 + i * record
        pts = struct.unpack_from('<Q', raw, at)[0]
        if pts in native or (native and pts <= next(reversed(native))):
            raise ValueError('Non-monotonic native PTS')
        native[pts] = raw[at + 8:at + record]
    with args.ivf.open('rb') as source:
        header = source.read(32)
    if len(header) != 32 or header[:4] != b'DKIF' or header[8:12] != b'VP90' or struct.unpack_from('<HH', header, 12) != (width, height) or struct.unpack_from('<II', header, 16) != (1000000, 1):
        raise ValueError('IVF header mismatch')
    ffmpeg = shutil.which('ffmpeg')
    ffprobe = shutil.which('ffprobe')
    if not ffmpeg or not ffprobe:
        raise RuntimeError('ffmpeg and ffprobe required')
    probe = subprocess.run([ffprobe, '-v', 'error', '-select_streams', 'v:0', '-show_frames', '-show_entries', 'frame=pts', '-of', 'json', str(args.ivf)], check=True, capture_output=True, text=True, timeout=120)
    frames = json.loads(probe.stdout)['frames']
    if len(frames) > 20000:
        raise ValueError('Too many software frames')
    rows = []
    software_hashes = {}
    frame_bytes = width * height * 3 // 2
    with tempfile.TemporaryFile() as errors:
        process = subprocess.Popen([ffmpeg, '-v', 'error', '-i', str(args.ivf), '-map', '0:v:0', '-fps_mode', 'passthrough', '-pix_fmt', 'yuv420p', '-f', 'rawvideo', 'pipe:1'], stdout=subprocess.PIPE, stderr=errors)
        try:
            for index, metadata in enumerate(frames):
                frame = process.stdout.read(frame_bytes)
                if len(frame) != frame_bytes:
                    raise ValueError(f'Software output ended at frame {index}')
                pts = int(metadata['pts'])
                ybytes = width * height
                sampled = grid(frame[:ybytes], width, height, gw, gh) + chroma_grid(frame[ybytes:ybytes + ybytes // 4], width, height, gw, gh) + chroma_grid(frame[ybytes + ybytes // 4:], width, height, gw, gh)
                software_hashes.setdefault(hashlib.sha256(sampled).hexdigest(), []).append(pts)
                if pts in native:
                    differences = [abs(a - b) for a, b in zip(native[pts], sampled)]
                    rows.append({'pts_us': pts, 'software_index': index, 'exact_match': native[pts] == sampled, 'mean_absolute_error': sum(differences) / len(differences), 'max_error': max(differences)})
            if process.stdout.read(1):
                raise ValueError('Extra software output')
            rc = process.wait(timeout=30)
            errors.seek(0)
            if rc:
                raise ValueError(f'Software decoding failed: {errors.read().decode(errors="replace")}')
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
            process.stdout.close()
    matched = {row['pts_us'] for row in rows}
    for row in rows:
        if not row['exact_match']:
            row['matches_other_software_pts'] = software_hashes.get(hashlib.sha256(native[row['pts_us']]).hexdigest(), [])[:16]
    report = {'native_pictures': count, 'software_pictures': len(frames), 'compared_pictures': len(rows), 'unmatched_native_pts': [pts for pts in native if pts not in matched], 'exact_matches': sum(row['exact_match'] for row in rows), 'frames': rows, 'note': 'PTS-aligned sparse YUV grids; permits preroll, trailing packets and partial/zero native output. Not full pixel validation; hardware rounding can differ.'}
    args.output.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({key: value for key, value in report.items() if key != 'frames'}, indent=2))


if __name__ == '__main__':
    main()
