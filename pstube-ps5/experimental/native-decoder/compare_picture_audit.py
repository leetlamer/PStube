#!/usr/bin/env python3
"""Compare native copied-picture Y/UV grids with software decoding of exact IVF."""
import argparse,hashlib,json,struct,subprocess,tempfile
from pathlib import Path

def grid(frame,width,height,gw,gh):
    return bytes(frame[(r*height//gh)*width+c*width//gw] for r in range(gh) for c in range(gw))

def chroma_grid(frame,width,height,gw,gh):
    return bytes(frame[(r*height//gh//2)*(width//2)+c*width//gw//2] for r in range(gh) for c in range(gw))

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('ivf',type=Path);parser.add_argument('samples',type=Path);parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    if args.samples.stat().st_size>32*1024*1024:raise ValueError('Oversized sample capture')
    raw=args.samples.read_bytes()
    if len(raw)<32 or raw[:8] not in (b'PSTAUD01',b'PSTAUD02'):raise ValueError('Invalid sample header')
    planes=3 if raw[:8]==b'PSTAUD02' else 1
    width,height,gw,gh,count=struct.unpack_from('<5I',raw,8);plane_size=gw*gh;record_size=8+planes*plane_size
    if not (0<width<=4096 and 0<height<=2160 and not width%2 and not height%2 and gw==64 and gh==36 and 0<count<=3600 and len(raw)==32+count*record_size):raise ValueError('Invalid sample dimensions/count/length')
    with args.ivf.open('rb') as f:header=f.read(32)
    if len(header)!=32 or header[:4]!=b'DKIF' or header[8:12]!=b'VP90' or struct.unpack_from('<HH',header,12)!=(width,height):raise ValueError('IVF/sample dimension mismatch')
    command=['ffmpeg','-v','error','-i',str(args.ivf),'-map','0:v:0','-fps_mode','passthrough','-pix_fmt','yuv420p','-f','rawvideo','pipe:1']
    error_file=tempfile.TemporaryFile();process=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=error_file)
    native_previous=software_previous=None;rows=[];software_indices={};native_hashes=[]
    try:
        for i in range(count):
            frame=process.stdout.read(width*height*3//2)
            if len(frame)!=width*height*3//2:raise ValueError(f'Software decoder ended at picture {i}')
            ybytes=width*height;software=grid(frame[:ybytes],width,height,gw,gh)
            if planes==3:software+=chroma_grid(frame[ybytes:ybytes+ybytes//4],width,height,gw,gh)+chroma_grid(frame[ybytes+ybytes//4:],width,height,gw,gh)
            off=32+i*record_size;pts=struct.unpack_from('<Q',raw,off)[0];native=raw[off+8:off+record_size]
            native_hashes.append(hashlib.sha256(native).digest());software_indices.setdefault(hashlib.sha256(software).digest(),[]).append(i)
            differences=[abs(a-b) for a,b in zip(native,software)]
            row={'index':i,'pts_us':pts,'mean_absolute_error':sum(differences)/len(differences),'max_error':max(differences),'exact_match':native==software,'native_repeat':native==native_previous,'software_repeat':software==software_previous}
            row['plane_mean_absolute_error']={name:sum(differences[j*plane_size:(j+1)*plane_size])/plane_size for j,name in enumerate('YUV'[:planes])}
            rows.append(row);native_previous=native;software_previous=software
        extra=process.stdout.read(1);rc=process.wait(timeout=30);error_file.seek(0);errors=error_file.read().decode(errors='replace')
        if rc or extra:raise ValueError(f'Software decode failed or extra pictures: rc={rc}, extra={bool(extra)}, {errors}')
    finally:
        if process.poll() is None:process.kill();process.wait()
        process.stdout.close();error_file.close()
    for i,row in enumerate(rows):
        if not row['exact_match']:row['matches_other_software_frames']=software_indices.get(native_hashes[i],[])[:16]
    report={'pictures':count,'width':width,'height':height,'grid':[gw,gh],'planes':'YUV'[:planes],'exact_matches':sum(r['exact_match'] for r in rows),'native_repeats':sum(r['native_repeat'] for r in rows),'software_repeats':sum(r['software_repeat'] for r in rows),'repeat_disagreements':[r['index'] for r in rows if r['native_repeat']!=r['software_repeat']],'other_frame_matches':[{'index':r['index'],'pts_us':r['pts_us'],'matches':r['matches_other_software_frames']} for r in rows if r.get('matches_other_software_frames')],'mean_absolute_error':sum(r['mean_absolute_error'] for r in rows)/count,'frames':rows,'note':'Sparse grids are diagnostic, not full pixel validation. Small hardware rounding differences can be legitimate. Other-frame matches use exact sampled-grid hashes.'}
    args.output.write_text(json.dumps(report,indent=2)+'\n');print(json.dumps({k:v for k,v in report.items() if k!='frames'},indent=2))
if __name__=='__main__':main()
