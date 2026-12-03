#!/usr/bin/env python3
"""Build the guarded, data-only launcher diagnostic; performs no console I/O."""
from pathlib import Path
import hashlib,json,shutil,subprocess,importlib.util
ROOT=Path(__file__).resolve().parents[3];APP=ROOT/'pstube-ps5';HERE=Path(__file__).resolve().parent
B=APP/'build/native-v021';OUT=B/'payload-deploy/PStube-Native-Probe';SDK=ROOT/'vendor/ps5-payload-sdk'
OUT.mkdir(parents=True,exist_ok=True);(OUT/'fixtures').mkdir(exist_ok=True)
commands=[]
def run(args):
 args=list(map(str,args));commands.append(args);subprocess.run(args,check=True,timeout=120)
flags=['-target','x86_64-sie-ps5','-std=c++17','-O2','-g','-isysroot',str(SDK),'-isystem',str(SDK/'target/include/c++/v1'),'-isystem',str(SDK/'target/include'),'-fvisibility-nodllstorageclass=default','-fno-stack-protector','-fno-plt','-fno-exceptions','-fno-rtti','-Wall','-Wextra','-Werror']
run(['/usr/bin/clang++',*flags,'-c',HERE/'payload_probe.cpp','-o',B/'payload_probe.o'])
run([ROOT/'build/tools/ld.lld','-m','elf_x86_64','-pie','-T',SDK/'ldscripts/elf_x86_64.x','--eh-frame-hdr','-z','max-page-size=0x4000','--hash-style=gnu','-o',OUT/'eboot.elf',B/'payload_probe.o',SDK/'target/lib/crt1.o','-L',SDK/'target/lib','-ldl','-lc','-lkernel_web','-lSceLibcInternal'])
for name in ('vp9-1080.ivf','vp9-1440.ivf','vp9-2160.ivf'):shutil.copy2(APP/'assets'/name,OUT/'fixtures'/name)
run(['ffmpeg','-hide_banner','-loglevel','error','-f','lavfi','-i','testsrc2=size=1280x720:rate=30','-frames:v','1','-c:v','libx264','-profile:v','high','-preset','ultrafast','-tune','zerolatency','-pix_fmt','yuv420p','-f','h264','-y',OUT/'fixtures/avc-720.h264'])
spec=importlib.util.spec_from_file_location('verify',APP/'scripts/verify-elf.py');module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);report=module.verify(OUT/'eboot.elf')
assert b'sceVideodec2QueryComputeMemoryInfo' not in (OUT/'eboot.elf').read_bytes()
(B/'payload-manifest.json').write_text(json.dumps({'stage':'guarded context diagnostic','console_write_root':'/data','registered':False,'decoder_calls':0,'agc_loads':0,'hardware_decode_tested':False,'commands':commands,'elf':report,'sha256':{str(p.relative_to(OUT)):hashlib.sha256(p.read_bytes()).hexdigest() for p in OUT.rglob('*') if p.is_file()}},indent=2))
print('PASS: guarded launcher ELF; decoder/GPU calls absent. No console changes.')
