"""Compile selected v1.2.0 regression checks against the React prototype's source tree."""
from pathlib import Path
import shutil,subprocess
app=Path(__file__).resolve().parents[1]
up=app.parent/'pstube-ps5/experimental/native-decoder'
inc=app/'experimental/native-decoder'
out=app/'build/release-2.3.0/host/regressions'
out.mkdir(parents=True,exist_ok=True)
scale_test=out/'scale-1440'
subprocess.run(['clang++','-std=c++17','-O2','-Wall','-Wextra','-Werror','-fsanitize=undefined',
    '-fno-sanitize-recover=all',app/'tests/scale_1440.cpp','-o',scale_test],check=True)
subprocess.run([scale_test],check=True)
window_test=out/'playback-window'
subprocess.run(['clang++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined',
    '-fno-sanitize-recover=all',app/'tests/playback_window.cpp','-o',window_test],check=True)
subprocess.run([window_test],check=True)
wait_test=out/'playback-wait'
subprocess.run(['clang++','-std=c++17','-O1','-Wall','-Wextra','-Werror','-fsanitize=undefined',
    '-fno-sanitize-recover=all',app/'tests/playback_wait.cpp','-lpthread','-o',wait_test],check=True)
subprocess.run([wait_test],check=True,timeout=10)
checks={'live_allocation_pool_test':[],'native_video_navigation_test':[],'video_rebuffer_test':[],'session_test':[],'nv12_layout_test':[],
        'native_channel_directory_test':['core','json','tv_oauth'],'native_watch_history_test':['core','json','tv_oauth']}
for name,shared in checks.items():
    source=out/(name+'.cpp');shutil.copyfile(up/source.name,source)
    exe=out/name
    subprocess.run(['clang++','-std=c++17','-g','-O1','-Wall','-Wextra','-Werror',
        '-fsanitize=undefined','-fno-sanitize-recover=all','-I'+str(inc),source,
        *[app/'src/shared'/(unit+'.cpp') for unit in shared],'-lpthread',*(['-lcurl'] if name=='native_watch_history_test' else []),'-o',exe],check=True)
    args=[]
    if name=='native_channel_directory_test':
        args=[next((app.parent/'reference').glob('MediaServiceCore*/**/tv/2025.08.22_subscriptions.json')),'960']
    subprocess.run([exe,*args],check=True)

source=app/'tests/tv_playback_request.cpp'
session=out/'live-session'
subprocess.run(['clang++','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all',
    app/'tests/live_session.cpp',*[app/'src/shared'/(unit+'.cpp') for unit in ['core','json','oauth','tv_oauth']],
    '-lpthread','-o',session],check=True)
subprocess.run([session],check=True)

exe=out/'tv-playback-request'
subprocess.run(['clang++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined',
    '-fno-sanitize-recover=all',source,*[app/'src/shared'/(unit+'.cpp') for unit in ['core','json','tv_oauth']],'-lcurl','-o',exe],check=True)
subprocess.run([exe],check=True)

exe=out/'live-quality'
subprocess.run(['clang++','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all',
    app/'tests/live_quality.cpp',app/'src/shared/live_hls.cpp','-o',exe],check=True)
subprocess.run([exe],check=True)
print('PASS: live 4K offers, external audio, ceiling and channel photo origins')

exe=out/'live-recovery'
subprocess.run(['clang++','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all',
    app/'tests/live_recovery.cpp',app/'src/shared/core.cpp',app/'src/shared/json.cpp','-o',exe],check=True)
subprocess.run([exe],check=True)
print('PASS: live playlist discontinuity, bounded recovery, 4K HEVC format parsing and selection')

exe=out/'live-sabr'
subprocess.run(['clang++','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all',
    app/'tests/live_sabr.cpp',app/'src/shared/core.cpp',app/'src/shared/json.cpp','-o',exe],check=True)
subprocess.run([exe],check=True)
print('PASS: URL-less 1440p/2160p live selection, SABR continuation, UMP media validation and fallback')

exe=out/'seek-delay'
subprocess.run(['clang++','-std=c++17','-O1','-Wall','-Wextra','-Werror','-fsanitize=undefined',
    '-fno-sanitize-recover=all',app/'tests/seek_delay.cpp','-o',exe],check=True)
subprocess.run([exe],check=True)
print('PASS: seek preview countdown, hold, release, repeated taps, deadline input and cursor limits')

exe=out/'menu-input'
subprocess.run(['clang++','-std=c++17','-O1','-Wall','-Wextra','-Werror','-fsanitize=undefined',
    '-fno-sanitize-recover=all',app/'tests/menu_input.cpp','-o',exe],check=True)
subprocess.run([exe],check=True)
print('PASS: remote Back, exit confirmation, modal input, held seek acceleration and direction changes')

exe=out/'audio-index-storage'
subprocess.run(['clang++','-std=c++17','-O1','-Wall','-Wextra','-Werror','-fsanitize=undefined',
    '-fno-sanitize-recover=all',app/'tests/audio_index_storage.cpp','-lpthread','-o',exe],check=True)
subprocess.run([exe],check=True)
print('PASS: simulated heap rejection at AAC packet 2150, 12 long index grows, thread isolation, release and final picture timing')

exe=out/'live-pool-capacity'
subprocess.run(['clang++','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all',
    app/'tests/live_pool_capacity.cpp','-lpthread','-o',exe],check=True)
subprocess.run([exe],check=True)

exe=out/'live-dash'
subprocess.run(['clang++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined','-fno-sanitize-recover=all',
    app/'tests/live_dash.cpp',app/'src/shared/core.cpp',app/'src/shared/json.cpp','-lexpat','-o',exe],check=True)
subprocess.run([exe],check=True)

exe=out/'live-master-refresh'
subprocess.run(['clang++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined',
    '-fno-sanitize-recover=all',app/'tests/live_master_refresh.cpp',app/'src/shared/live_hls.cpp','-lpthread','-lcurl','-o',exe],check=True)
subprocess.run([exe],check=True)
print('PASS: live master refresh discovers UHD, honors a lowered limit, handles unchanged or failed responses and reuses the reader handle only while idle')

exe=out/'live-hls-sample'
subprocess.run(['clang++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined',
    '-fno-sanitize-recover=all',app/'tests/live_hls_sample.cpp',app/'src/shared/live_hls.cpp','-o',exe],check=True)
subprocess.run([exe,app/'fixtures/live-1440.mp4',app/'fixtures/live-2160.mp4'],check=True)
print('PASS: rolling HLS windows, both VP9 renditions, six exact fragments and end of stream')

exe=out/'thumbnail-worker'
ffmpeg=Path(subprocess.check_output(['brew','--prefix','ffmpeg'],text=True).strip())
exe=out/'video-range-denial'
subprocess.run(['clang++','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all',
    app/'tests/video_range_denial.cpp','-I'+str(ffmpeg/'include'),'-L'+str(ffmpeg/'lib'),
    '-lavutil','-lcurl','-o',exe],check=True)
subprocess.run([exe],check=True)
print('PASS: immediate 403 handoff, successful 503 retry, unrelated HTTP errors and cancellation')
vod=out/'vod-sabr'
subprocess.run(['clang++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined','-fno-sanitize-recover=all',
    app/'tests/vod_sabr.cpp',app/'src/shared/core.cpp',app/'src/shared/json.cpp','-I'+str(ffmpeg/'include'),
    '-lcurl','-o',vod],check=True)
subprocess.run([vod],check=True)
for kind,signal,codec in [('video','testsrc2=size=160x90:rate=10','libvpx-vp9'),('audio','sine=sample_rate=48000','aac')]:
    fixture=out/('vod-'+kind)
    fixture.mkdir(exist_ok=True)
    subprocess.run([ffmpeg/'bin/ffmpeg','-v','error','-y','-f','lavfi','-i',signal,'-t','0.5','-c',codec,
        '-f','dash','-seg_duration','2','-init_seg_name','init','-media_seg_name','seg-$Number$',
        fixture/'manifest.mpd'],check=True)
    init,segment=fixture/'init',fixture/'seg-1'
    result=fixture/'assembled'
    subprocess.run([vod,kind,init,segment,result],check=True)
    data=result.read_bytes()
    assert data==init.read_bytes()+segment.read_bytes()
    decoded=subprocess.run([ffmpeg/'bin/ffmpeg','-v','error','-xerror','-i','pipe:0','-f','framemd5','-'],
                           input=data,stdout=subprocess.PIPE,check=True)
    assert any(line.startswith(b'0,') for line in decoded.stdout.splitlines())
print('PASS: non-seekable demux and decode of segmented WebM VP9 and fragmented MP4 AAC')
print('PASS: on-demand VP9 and AAC segment selection, seek origin, ordered reads, EOF, gaps, cancellation and service denials')
audioFixtures=[]
for fmt in ('mpegts','adts'):
    fixture=out/('probe.'+fmt)
    subprocess.run([ffmpeg/'bin/ffmpeg','-v','error','-y','-f','lavfi','-i','sine=frequency=440:duration=2',
                    '-c:a','aac','-b:a','128k','-f',fmt,fixture],check=True)
    audioFixtures.append(fixture)
probe=out/'live-input-probe'
subprocess.run(['clang++','-std=c++17','-fsanitize=undefined',app/'tests/live_input_probe.cpp',
                '-I'+str(ffmpeg/'include'),'-L'+str(ffmpeg/'lib'),'-lavformat','-lavcodec','-lavutil','-o',probe],check=True)
subprocess.run([probe,app/'fixtures/live-2160.mp4',*audioFixtures],check=True)
print('PASS: first packet preserved for fragmented MP4, MPEG-TS and ADTS; unknown prefixes use automatic probing')
aac=out/'prepared.mp4'
opus=out/'prepared.webm'
indexed=out/'resume.m4a'
dash=out/'resume.mp4'
for path,duration,options in [(aac,150,['-ar','44100','-c:a','aac','-movflags','+empty_moov+default_base_moof','-frag_duration','9980000']),
                              (indexed,610,['-ar','44100','-c:a','aac','-movflags','+faststart']),
                              (dash,610,['-ar','44100','-c:a','aac','-movflags','+dash+global_sidx','-frag_duration','9980000']),
                              (opus,2,['-c:a','libopus'])]:
    subprocess.run([ffmpeg/'bin/ffmpeg','-v','error','-y','-f','lavfi','-i',f'sine=frequency=440:duration={duration}',
                    *options,path],check=True)
prepared=out/'prepared-audio'
subprocess.run(['clang++','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all',app/'tests/prepared_audio.cpp',
                '-I'+str(ffmpeg/'include'),'-L'+str(ffmpeg/'lib'),'-lavformat','-lavcodec','-lswresample','-lavutil','-o',prepared],check=True)
subprocess.run([prepared,aac,opus,indexed,dash],check=True)
print('PASS: direct AAC and Opus, segmented fallback, bounded audio open retry and playback restart policy')
subprocess.run(['clang++','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all',
    app/'tests/thumbnail_worker.cpp','-I'+str(ffmpeg/'include'),'-L'+str(ffmpeg/'lib'),
    '-lavcodec','-lavutil','-lpthread','-o',exe],check=True)
subprocess.run([exe,app.parent/'pstube-ps5/test-results/native-v151-run/pstube-native-thumbnail-last.jpg'],check=True)

exe=out/'card-ratings-queue'
subprocess.run(['clang++','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all',
    app/'tests/card_ratings_queue.cpp','-lpthread','-o',exe],check=True)
subprocess.run([exe],check=True)
print('PASS: card ratings handoff, draining, shutdown and accelerated directional input')

exe=out/'home-shorts'
subprocess.run(['clang++','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all',
    app/'tests/home_shorts.cpp',app/'src/shared/core.cpp',app/'src/shared/json.cpp','-o',exe],check=True)
subprocess.run([exe],check=True)
print('PASS: streamed Shorts shelf recognition, continuation shape and six-card settings navigation')

exe=out/'channel-uploads'
subprocess.run(['clang++','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all',
    app/'tests/channel_uploads.cpp',*[app/'src/shared'/(name+'.cpp') for name in ('core','json')],
    '-lpthread','-o',exe],check=True)
subprocess.run([exe],check=True)
print('PASS: channel uploads feed order, live pinning, continuation ownership and videos-tab fallback')

exe=out/'frame-guard'
subprocess.run(['clang++','-std=c++17','-O2','-fsanitize=undefined','-fno-sanitize-recover=all',
    app/'tests/frame_guard.cpp','-o',exe],check=True)
subprocess.run([exe],check=True)

exe=out/'playback-queue'
subprocess.run(['clang++','-std=c++17','-Wno-return-type','-O2','-fsanitize=undefined','-fno-sanitize-recover=all',
    '-I'+str(inc),'-I'+str(out),app/'tests/playback_queue.cpp','-lpthread','-o',exe],check=True)
subprocess.run([exe],check=True,timeout=20)
