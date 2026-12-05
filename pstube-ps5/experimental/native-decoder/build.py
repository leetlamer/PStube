#!/usr/bin/env python3
"""Build an isolated native-module query probe, never deploy or register a title."""
from pathlib import Path
import hashlib,json,subprocess,shutil,sys
from title_metadata import versioned_title
ROOT=Path(__file__).resolve().parents[3]
APP=ROOT/'pstube-ps5'; HERE=Path(__file__).resolve().parent
REV='08bcab5de76cb7507ecc0bc3e1d4bca9bea13788'
REF=ROOT/('reference/EVO-PLAYER-PS5-'+REV); NATIVE=REF/'tools/native-app'
HTTPS='--https' in sys.argv
HTTP='--http' in sys.argv or HTTPS
BUFFERED='--buffered' in sys.argv or HTTP
MEDIA='--media' in sys.argv or BUFFERED
AUDIO='--audio' in sys.argv
PACED='--paced' in sys.argv or AUDIO or MEDIA
PRESENT='--present' in sys.argv or PACED
SUSTAINED='--sustained' in sys.argv or PRESENT
BUILD=APP/('build/native-v196' if HTTPS else 'build/native-v028' if HTTP else 'build/native-v027' if BUFFERED else 'build/native-v026' if MEDIA else 'build/native-v025' if AUDIO else 'build/native-v024' if PACED else 'build/native-v023' if PRESENT else 'build/native-v022' if SUSTAINED else 'build/native-v021'); OUT=BUILD/'module'; SDK=ROOT/'vendor/ps5-payload-sdk'
LD=ROOT/'build/tools/ld.lld'
commands=[]
def run(args):
    args=list(map(str,args)); commands.append(args)
    subprocess.run(args,check=True,timeout=120)

def main():
    for path in (OUT/'sce_module',OUT/'sce_sys',BUILD/'host'):path.mkdir(parents=True,exist_ok=True)
    assert (HERE/'third_party/sce_videodec2.h').read_bytes()==(REF/'projects/evoplayer/media/include/sce/sce_videodec2.h').read_bytes()
    tool=BUILD/'host/ps5-native-tool'; libc=BUILD/'host/libc-builder'
    run(['/usr/bin/clang++','-std=c++20','-O2','-Wall','-Wextra','-Werror',*[NATIVE/n for n in ('native_app_builder.cpp','self_container.cpp','elf_object.cpp','sce_module_writer.cpp')],'-lz','-o',tool])
    run(['/usr/bin/clang++','-std=c++20','-O2','-Wall','-Wextra','-Werror',NATIVE/'libc_builder.cpp','-o',libc])
    if HTTPS:
        version=int(BUILD.name.split('v')[-1])
        metadata=versioned_title(json.loads((HERE/'title-template.json').read_text()),version)
        (OUT/'sce_sys/param.json').write_text(json.dumps(metadata,indent=2)+'\n')
    font=(APP/'assets/NotoSans-Regular.ttf').read_bytes()
    (BUILD/'native_ui_font.h').write_text('#pragma once\ninline const unsigned char NativeUiFont[]={'+','.join(map(str,font))+'};\n')
    with (BUILD/'native_ui_font.h').open('a') as header:
        symbols=(APP/'assets/DejaVuSans.ttf').read_bytes()
        header.write('inline const unsigned char NativeSymbolFont[]={'+','.join(map(str,symbols))+'};\n')
    flags=['-target','x86_64-sie-ps5','-isysroot',str(SDK),'-isystem',str(SDK/'target/include/c++/v1'),'-isystem',str(SDK/'target/include'),'-O2','-g','-fPIC','-fvisibility=hidden','-fvisibility-nodllstorageclass=default','-fno-stack-protector','-fno-plt','-ffunction-sections','-fdata-sections','-Wall','-Wextra','-Werror']
    for name,source in [('main',HERE/'payload_probe.cpp'),('app_crt',NATIVE/'app_crt.cpp')]:
        run(['/usr/bin/clang++',*flags,'-std=c++17','-fno-exceptions','-fno-rtti','-DPSTUBE_REGISTERED_TITLE',*(['-DPSTUBE_NATIVE_SUSTAINED'] if SUSTAINED else []),*(['-DPSTUBE_NATIVE_PRESENT'] if PRESENT else []),*(['-DPSTUBE_NATIVE_PACED'] if PACED else []),*(['-DPSTUBE_NATIVE_AUDIO'] if AUDIO else []),*(['-DPSTUBE_NATIVE_MEDIA','-I'+str(APP/'build/codecs/install/include')] if MEDIA else []),*(['-DPSTUBE_NATIVE_BUFFERED'] if BUFFERED else []),*(['-DPSTUBE_NATIVE_HTTP','-I'+str(ROOT/'vendor/pacbrew-v0.40.2/user/homebrew/include')] if HTTP else []),*(['-DPSTUBE_NATIVE_HTTPS','-DPSTUBE_NATIVE_ALLOC_AUDIT','-DPSTUBE_NATIVE_POOL_PROBE','-DPSTUBE_NATIVE_BETA_UI','-DPSTUBE_PREPARED_TRUST','-I'+str(BUILD)] if HTTPS else []),'-c',source,'-o',BUILD/(name+'.o')])
    if HTTPS:
        for sharedName in ['core','json','app_state','app_ui','oauth','tv_oauth','live_hls']:
            run(['/usr/bin/clang++',*flags,'-std=c++17','-fno-exceptions','-fno-rtti','-I'+str(APP/'third_party'),'-DSTBI_NO_THREAD_LOCALS','-c',APP/('src/shared/'+sharedName+'.cpp'),'-o',BUILD/(sharedName+'.o')])
    # Only the symbol actually called is emitted; never import guessed APIs.
    stub=BUILD/'videodec_stub.c';stub.write_text(''.join('void '+name+'(void) {}\n' for name in ['sceVideodec2QueryComputeMemoryInfo','sceVideodec2AllocateComputeQueue','sceVideodec2ReleaseComputeQueue','sceVideodec2QueryDecoderMemoryInfo','sceVideodec2CreateDecoder','sceVideodec2DeleteDecoder','sceVideodec2Reset','sceVideodec2Decode','sceVideodec2Flush']))
    run(['/usr/bin/clang',*flags,'-c',stub,'-o',BUILD/'videodec_stub.o'])
    so=BUILD/'libSceVideodec2.so'
    run([LD,'-m','elf_x86_64','-shared','-soname','libSceVideodec2.sprx','-o',so,BUILD/'videodec_stub.o'])
    # GPU service dependency modules are positional, matching the public app path.
    imports=[so,SDK/'target/lib/libSceAgc.so',SDK/'target/lib/libSceAgcDriver.so']
    networkInputs=[]
    if HTTP:
        ports=ROOT/'vendor/pacbrew-v0.40.2/user/homebrew'
        pins=json.loads((APP/'third_party/network-manifest.json').read_text())
        for name,digest in pins['libraries'].items():assert hashlib.sha256((ports/'lib'/('lib'+name+'.a')).read_bytes()).hexdigest()==digest
        run(['/usr/bin/clang',*flags,'-I'+str(ports/'include'),'-c',APP/'src/console_curl.c','-o',BUILD/'console_curl.o'])
        networkInputs=[BUILD/'console_curl.o','--start-group',*[ports/'lib'/('lib'+n+'.a') for n in ['curl','ssl','crypto','psl','zstd','z']],'--end-group','--wrap=fcntl']
        if HTTPS:networkInputs += [BUILD/'core.o',BUILD/'json.o',BUILD/'app_state.o',BUILD/'app_ui.o',BUILD/'oauth.o',BUILD/'tv_oauth.o',BUILD/'live_hls.o',SDK/'target/lib/libc++.a',SDK/'target/lib/libc++abi.a',SDK/'target/lib/libunwind.a']
        if HTTPS:networkInputs += ['--wrap='+n for n in ['malloc','calloc','av_malloc','av_mallocz','av_realloc','av_realloc_f','posix_memalign','realloc','free','av_free']]
    codecInputs=[]
    if MEDIA:
        codecInputs=['--start-group',*[APP/'build/codecs/install/lib'/('lib'+n+'.a') for n in ['avformat','swresample','avcodec','avutil']],'--end-group']
    run([LD,'-L',SDK/'target/lib','-m','elf_x86_64','-pie','-T',NATIVE/'ps5-pie.ld','--eh-frame-hdr','--version-script',NATIVE/'app-symbols.map','--exclude-libs=ALL','-e','_start','-z','max-page-size=0x4000','-o',BUILD/'llvm-pie.elf',BUILD/'app_crt.o',BUILD/'main.o',*imports,*codecInputs,*networkInputs,'--as-needed',*[p for p in sorted((SDK/'target/lib').glob('*.so')) if not (MEDIA and 'PosixForWebKit' in p.name)],*(['--start-group',SDK/'target/lib/libc.a','--end-group'] if MEDIA else [])])
    run([tool,'link','--in',BUILD/'llvm-pie.elf','--out',BUILD/'native-module.elf','--stub-dir',SDK/'target/lib','--stub',so,'--module-sdk','0x02000009','--companion-sdk','0x08050001','--file-name','eboot.elf'])
    run([tool,'self','--sign','--in',BUILD/'native-module.elf','--out',OUT/'eboot.bin','--magic','0x1D3D154F'])
    # Regenerate public clean-room shim twice to establish deterministic bytes.
    outputs=[]
    for label in ('a','b'):
        raw=BUILD/('libc-'+label+'.elf');signed=BUILD/('libc-'+label+'.prx')
        run([libc,NATIVE/'runtime/api-surface.txt',NATIVE/'runtime/imports.txt',raw])
        run([tool,'self','--sign','--in',raw,'--out',signed]);outputs.append(signed.read_bytes())
    assert outputs[0]==outputs[1]
    assert hashlib.sha256(outputs[0]).hexdigest()=='e6ff45d16adf687855cc3b33b0c8a4132b6504360b221e0a34c7e99fb3ba0036'
    (OUT/'sce_module/libc.prx').write_bytes(outputs[0]);shutil.copy2(APP/'sce_sys/icon0.png',OUT/'sce_sys/icon0.png')
    run([tool,'self','--inspect','--in',OUT/'eboot.bin'])
    hashes={str(p.relative_to(BUILD)):hashlib.sha256(p.read_bytes()).hexdigest() for p in (OUT/'eboot.bin',OUT/'sce_module/libc.prx',BUILD/'native-module.elf',BUILD/'main.o')}
    (BUILD/'manifest.json').write_text(json.dumps({'reference_commit':REV,'stage':'Native PStube v.196: Cached 4K playback controls, parallel tiling and account history' if HTTPS else 'unverified repeated-frame timing test' if SUSTAINED else 'rebuilt picture probe; see matching console evidence','deployed':False,'title_registered':False,'title_metadata':'App-owned metadata generated from the existing registered title template' if HTTPS else 'omitted for isolated probe','sha256':hashes,'commands':commands},indent=2))
    print('PASS: isolated native test built; container integrity valid. No upload or console execution performed by this script.')
if __name__=='__main__':main()
