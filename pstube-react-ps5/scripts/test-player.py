"""Compile selected v1.2.0 regression checks against the React prototype's source tree."""
from pathlib import Path
import shutil,subprocess
app=Path(__file__).resolve().parents[1]
up=app.parent/'pstube-ps5/experimental/native-decoder'
inc=app/'experimental/native-decoder'
out=app/'build/release-2.0.0/host/regressions'
out.mkdir(parents=True,exist_ok=True)
checks={'live_allocation_pool_test':[],'native_video_navigation_test':[],'video_rebuffer_test':[],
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
print('PASS: streamed Shorts shelf recognition, continuation shape and five-card settings navigation')

exe=out/'channel-uploads'
subprocess.run(['clang++','-std=c++17','-fsanitize=undefined','-fno-sanitize-recover=all',
    app/'tests/channel_uploads.cpp',*[app/'src/shared'/(name+'.cpp') for name in ('core','json')],
    '-lpthread','-o',exe],check=True)
subprocess.run([exe],check=True)
print('PASS: channel uploads feed order, live pinning, continuation ownership and videos-tab fallback')
