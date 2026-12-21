"""Stage just the standalone app, verify its identity and archive the verified bytes."""
from pathlib import Path
import hashlib,json,shutil,zipfile,subprocess,re
root=Path(__file__).resolve().parents[1]
build=root/'build/release-2.3.0'
dist=root/'dist'
title='PTUB50001'
folder='PStube'
stage=dist/'2.3.0'/'homebrew'/folder
files={key:build/'module'/key for key in ['eboot.bin','sce_sys/param.json','sce_sys/icon0.png','sce_module/libc.prx']}
files['fixtures/pstube-ca.pem']=root/'fixtures/pstube-ca.pem'
sha=lambda data:hashlib.sha256(data).hexdigest()
manifest=json.loads((build/'manifest.json').read_text())
meta=json.loads(files['sce_sys/param.json'].read_bytes())
assert meta['conceptId']=='50001' and meta['contentId']=='UP9000-PTUB50001_00-PSTUBEREACT00001'
assert meta['contentVersion']=='02.003.000' and meta['titleId']==title and meta['contentId'].split('-')[1].startswith(title+'_')
assert meta['localizedParameters']['en-US']['titleName']=='PStube v.2.3.0'
assert sha(files['eboot.bin'].read_bytes())==manifest['sha256']['module/eboot.bin']
assert sha(files['sce_module/libc.prx'].read_bytes())==manifest['sha256']['module/sce_module/libc.prx']
binary=files['eboot.bin'].read_bytes()
prefix=b'/data/homebrew/'+folder.encode()+b'/'
assert all(prefix+sub in binary for sub in (b'settings/',b'cache\x00',b'logs/pstube-v2.3.0.log',b'logs/pstube-v2.3.0.previous.log',b'logs/pstube-v2.3.0.fallback.log'))
assert not re.search(rb'/data/(?!homebrew/PStube(?:/|\x00))|/download0/|/tmp/pstube',binary)
assert b'/data/homebrew/PPSA99922' not in binary
assert all(key in binary for key in (b'native_seek_commit automatic=',b'youtube_direct_refresh',b'youtube_audio_open_retry',b'youtube_audio_read_restart'))
assert all(key in binary for key in (b'native_deferred_details started=',b'native_seek_sheet_result foreground=',
                                     b'native_playback_failure stage=',b'native_attempt_failure pass=',b'native_session_failure height=',b'youtube_format_expired slot=',b'startup=%d account_media=%d'))
assert all(key in binary for key in (b'Playback network engine',b'HTTP/2 preferred',b'media_protocol engine=',b'youtube_decode_budget',b'playbackEngine',b'nghttp2'))
assert all(key in binary for key in (b'native_startup_services',b'native_startup_sponsor',b'native_startup_preview',b'native_next_prepare used=1',b'decoder_queue_rebuild delay_us=',b'eligible_tail=',b'native_black_outro',b'youtube_window_boundary',b'youtube_refresh_fallback',b'media_output_idle_waits',b'native_wait_controls',b'youtube_refresh_alternate',b'native_cache_hits',b'native_cache_reads',b'/icon-',b'/metadata-',b'.jpgcache',b'youtube_sync max_lag_us=',b'Clear metadata',b'storage_clear kind=',b'native_artwork_publish',b'youtube_audio_resume'))
assert all(key in binary for key in (b'native_subscriptions cards=', b'vod_auto_reduce current=',
                                    b'vod_background_refresh started=', b'vod_denied_tail queued='))
assert b'smarttube_lookup client=' in binary and b'native_web_configuration' not in binary
assert b'PStube/2.0 (PlayStation 5)' not in binary and b'native_watch_page' not in binary
assert all(key in binary for key in (b'native_selected_details started=',b'native_selected_details used=1',
                                    b'remaining_wait_us=',b'PStube 2.3.0 launch'))
assert all(key in binary for key in (b'native_loading_ring frames=',b'vod_refusal video=',b'vod_recovery_result presented=',b'vod_reload next_client='))
assert b'2.3.0-rc' not in binary and b'v.2.3.0\x00' in binary
assert b'vod_seek_refresh from_us=' in binary
assert b'Do you want to exit PStube?' in binary and b'native_exit_prompt' in binary
assert b'https://github.com/sponsors/leetlamer' in binary and b'Sponsor PStube' in binary
assert b'BEGIN CERTIFICATE' in files['fixtures/pstube-ca.pem'].read_bytes()
subprocess.run([build/'host/ps5-native-tool','self','--inspect','--in',files['eboot.bin']],check=True)
for name,source in files.items():
    target=stage/name;target.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(source,target)
assert set(files)=={str(p.relative_to(stage)) for p in stage.rglob('*') if p.is_file()}
assert all((stage/name).read_bytes()==source.read_bytes() for name,source in files.items())
entries={'homebrew/'+folder+'/'+key:(stage/key).read_bytes() for key in files}
for p in [root/'README.md',root/'LICENSE',root/'THIRD_PARTY.md',*sorted((root/'licenses').glob('*'))]:
    entries[str(p.relative_to(root))]=p.read_bytes()
entries['SHA256SUMS']=''.join(sha(data)+'  '+name+'\n' for name,data in entries.items()).encode()
out=dist/'PStube-2.3.0-PS5.zip'
with zipfile.ZipFile(out,'w',zipfile.ZIP_DEFLATED) as z:
    for name,data in entries.items():z.writestr(name,data)
with zipfile.ZipFile(out) as z:
    assert z.testzip() is None and set(z.namelist())==set(entries)
    assert all(z.read(k)==v for k,v in entries.items())
receipt={'title':title,'folder':folder,'version':'2.3.0','sha256':sha(out.read_bytes()),'eboot_sha256':sha(files['eboot.bin'].read_bytes()),'elf_sha256':sha((build/'native-module.elf').read_bytes()),'console_test':'pending','uploaded':False}
(dist/'release-2.3.0-receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
print('PASS: '+str(out)+' '+receipt['sha256'])
