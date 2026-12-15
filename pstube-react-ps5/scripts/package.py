"""Stage just the standalone app, verify its identity and archive the verified bytes."""
from pathlib import Path
import hashlib,json,shutil,zipfile,subprocess,re
root=Path(__file__).resolve().parents[1]
build=root/'build/release-2.1.1'
dist=root/'dist'
title='PTUB50001'
folder='PStube'
stage=dist/'homebrew'/folder
files={key:build/'module'/key for key in ['eboot.bin','sce_sys/param.json','sce_sys/icon0.png','sce_module/libc.prx']}
files['fixtures/pstube-ca.pem']=root/'fixtures/pstube-ca.pem'
sha=lambda data:hashlib.sha256(data).hexdigest()
manifest=json.loads((build/'manifest.json').read_text())
meta=json.loads(files['sce_sys/param.json'].read_bytes())
assert meta['conceptId']=='50001' and meta['contentId']=='UP9000-PTUB50001_00-PSTUBEREACT00001'
assert meta['contentVersion']=='02.001.001' and meta['titleId']==title and meta['contentId'].split('-')[1].startswith(title+'_')
assert meta['localizedParameters']['en-US']['titleName']=='PStube v.2.1.1'
assert sha(files['eboot.bin'].read_bytes())==manifest['sha256']['module/eboot.bin']
assert sha(files['sce_module/libc.prx'].read_bytes())==manifest['sha256']['module/sce_module/libc.prx']
binary=files['eboot.bin'].read_bytes()
prefix=b'/data/homebrew/'+folder.encode()+b'/'
assert all(prefix+sub in binary for sub in (b'settings/',b'cache/',b'logs/pstube-v2.1.1.log'))
assert not re.search(rb'/data/(?!homebrew/PStube(?:/|\x00))|/download0/|/tmp/pstube',binary)
assert b'/data/homebrew/PPSA99922' not in binary
assert all(key in binary for key in (b'native_seek_commit automatic=',b'youtube_direct_refresh',b'youtube_audio_open_retry',b'youtube_audio_read_restart'))
assert b'smarttube_lookup client=' in binary and b'native_web_configuration' not in binary
assert b'PStube/2.0 (PlayStation 5)' not in binary and b'native_watch_page' not in binary
assert b'BEGIN CERTIFICATE' in files['fixtures/pstube-ca.pem'].read_bytes()
subprocess.run([build/'host/ps5-native-tool','self','--inspect','--in',files['eboot.bin']],check=True)
for name,source in files.items():
    target=stage/name;target.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(source,target)
assert set(files)=={str(p.relative_to(stage)) for p in stage.rglob('*') if p.is_file()}
entries={'homebrew/'+folder+'/'+key:(stage/key).read_bytes() for key in files}
for p in [root/'README.md',root/'LICENSE',root/'THIRD_PARTY.md',*sorted((root/'licenses').glob('*'))]:
    entries[str(p.relative_to(root))]=p.read_bytes()
entries['SHA256SUMS']=''.join(sha(data)+'  '+name+'\n' for name,data in entries.items()).encode()
out=dist/'PStube-2.1.1-PS5.zip'
with zipfile.ZipFile(out,'w',zipfile.ZIP_DEFLATED) as z:
    for name,data in entries.items():z.writestr(name,data)
with zipfile.ZipFile(out) as z:
    assert z.testzip() is None and set(z.namelist())==set(entries)
    assert all(z.read(k)==v for k,v in entries.items())
receipt={'title':title,'folder':folder,'version':'2.1.1','sha256':sha(out.read_bytes()),'eboot_sha256':sha(files['eboot.bin'].read_bytes()),'console_test':'pending','uploaded':False}
(dist/'release-2.1.1-receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
print('PASS: '+str(out)+' '+receipt['sha256'])
