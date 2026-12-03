#!/usr/bin/env python3
"""Package local test artifacts; never uploads, registers titles or edits a console."""
from pathlib import Path
import hashlib,json,shutil,zipfile,sys
ROOT=Path(__file__).resolve().parents[3];APP=ROOT/'pstube-ps5';B=APP/'build/native-v021';TITLE='PPSA99921'
registered='--registered-candidate' in sys.argv
if registered:
 proof=json.loads((APP/'test-results/native-v021-inventory/title-check.json').read_text())
 assert proof['candidate']==TITLE and proof['collision'] is False
 OUT=B/'deploy'/TITLE;shutil.copytree(B/'module',OUT,dirs_exist_ok=True)
 param={'ageLevel':{'default':0},'applicationCategoryType':0,'applicationDrmType':'free','attribute':1644167168,'attribute2':0,'attribute3':524352,'conceptId':'99921','contentBadgeType':1,'contentId':'UP9000-PPSA99921_00-PSTUBENATIVE0001','contentVersion':'01.021.001','downloadDataSize':256,'gameIntent':{'permittedIntents':[{'intentType':'launchActivity'}]},'kernel':{'flexibleMemorySize':1073741824},'localizedParameters':{'defaultLanguage':'en-US','en-US':{'titleName':'PStube Native Decoder Test'}},'masterVersion':'01.00','requiredSystemSoftwareVersion':'0x0000000000000000','sdkVersion':'0x0000000000000000','titleId':TITLE,'versionFileUri':''}
 (OUT/'sce_sys/param.json').write_text(json.dumps(param,indent=2)+'\n')
 shutil.copytree(B/'payload-deploy/PStube-Native-Probe/fixtures',OUT/'fixtures',dirs_exist_ok=True)
 name='PStube-PS5-Native-v0.21-registered-candidate.zip';stage='Console-verified hardware picture probe: AVC720 and VP9 1080/1440/2160; not a realtime video player'
else:
 OUT=B/'payload-deploy/PStube-Native-Probe';name='PStube-PS5-Native-Probe-v0.21.zip';stage='guarded launcher context diagnostic; no hardware decoding'
(OUT/'README.txt').write_text('PStube 0.21 native decoder development\n'+stage+'\n\nThe working beta 0.20 is separate and unchanged. Read the matching development notes before using this diagnostic.\n')
report={str(p.relative_to(OUT)):hashlib.sha256(p.read_bytes()).hexdigest() for p in OUT.rglob('*') if p.is_file()}
(B/('registered-package-manifest.json' if registered else 'payload-package-manifest.json')).write_text(json.dumps({'title':TITLE if registered else None,'stage':stage,'deployed':False,'sha256':report},indent=2))
archive=APP/'dist'/name
with zipfile.ZipFile(archive,'w',zipfile.ZIP_DEFLATED) as z:
 for p in OUT.rglob('*'):
  if p.is_file():z.write(p,str(p.relative_to(OUT.parent)))
assert zipfile.ZipFile(archive).testzip() is None
print(archive,hashlib.sha256(archive.read_bytes()).hexdigest())
