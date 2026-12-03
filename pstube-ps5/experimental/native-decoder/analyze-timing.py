#!/usr/bin/env python3
"""Summarize the bounded native decoder test. Does not measure rendered FPS."""
import argparse,json,re,hashlib
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('log',type=Path);a=p.parse_args()
data=a.log.read_bytes();text=data.decode(errors='replace');rows=[]
for line in text.splitlines():
    if 'sustained_result ' not in line: continue
    raw=dict(re.findall(r'(\w+)=([^ ]+)',line));row={k:(v if k=='size' else int(v)) for k,v in raw.items()}
    row['driver_picture_rate']=round(row['pictures']*1e6/row['driver_us'],2) if row['driver_us'] else None
    row['batch_wall_picture_rate']=round(row['pictures']*1e6/row['wall_us'],2) if row['wall_us'] else None
    rows.append(row)
expected={(size,i) for size in ['2560x1440','3840x2160'] for i in range(3)}
passed={(r['size'],r['pass']) for r in rows if r['count_match']==1 and r['pictures']==120}
complete=passed==expected and len(rows)==6 and 'probe_complete success=1 fixture_pictures=6' in text
print(json.dumps({'log_sha256':hashlib.sha256(data).hexdigest(),'complete':complete,'results':rows,
 'limits':'Local synthetic 120-frame batches, three fresh decoder sessions per size; rates exclude rendering/audio/network and are not sustained playback FPS.'},indent=2))
raise SystemExit(0 if complete else 1)
