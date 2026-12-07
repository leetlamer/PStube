"""Generate the two original motion-and-tone clips used by live playback diagnostics."""
from pathlib import Path
import subprocess

fixtures = Path(__file__).resolve().parents[1] / 'fixtures'
for width, height in ((2560, 1440), (3840, 2160)):
    fps = 60
    video = (f'smptehdbars=size={width}x{height}:rate={fps}[bg];'
             f'color=white:size=32x{height}:rate={fps}[bar];'
             '[bg][bar]overlay=x=mod(t*(W-w)/2\\,W-w):y=0')
    audio = 'aevalsrc=0.12*sin(2*PI*660*t)*lt(mod(t\\,1)\\,0.12):s=48000'
    subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y',
                    '-f', 'lavfi', '-i', video, '-f', 'lavfi', '-i', audio,
                    '-t', '6', '-c:v', 'libvpx-vp9', '-deadline', 'realtime',
                    '-cpu-used', '8', '-threads', '6', '-row-mt', '1', '-g', str(fps),
                    '-pix_fmt', 'yuv420p', '-b:v', '0', '-crf', '32',
                    '-c:a', 'aac', '-ac', '2', '-b:a', '96k',
                    '-movflags', '+empty_moov+frag_keyframe+default_base_moof',
                    fixtures / f'live-{height}.mp4'], check=True)
