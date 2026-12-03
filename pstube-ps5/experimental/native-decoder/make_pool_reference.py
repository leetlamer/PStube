#!/usr/bin/env python3
"""Create a bounded 190-packet native-probe reference from a captured VP9 IVF."""
import argparse,struct,subprocess,tempfile,zlib
from pathlib import Path

def fnv(data):
    value=1469598103934665603
    for byte in data:value=((value^byte)*1099511628211)&0xffffffffffffffff
    return value

def make(source,output,frames=190):
    packets=[];coded=0
    with source.open('rb') as f:
        header=f.read(32)
        if len(header)!=32 or header[:12]!=b'DKIF\0\0 \0VP90':raise ValueError('Invalid IVF header')
        w,h,den,num,count=struct.unpack_from('<HHIII',header,12)
        if not (16<=w<=3840 and 16<=h<=2160 and not w%2 and not h%2 and den==1000000 and num==1 and count>=frames):raise ValueError('Unsupported IVF')
        for _ in range(frames):
            raw=f.read(12)
            if len(raw)!=12:raise ValueError('Truncated IVF')
            size,pts=struct.unpack('<IQ',raw)
            if not 0<size<=8*1024*1024:raise ValueError('Packet bound exceeded')
            packet=f.read(size)
            if len(packet)!=size:raise ValueError('Truncated packet')
            units=1;m=packet[-1]
            if m&0xe0==0xc0:
                units=(m&7)+1;mag=((m>>3)&3)+1;index=2+units*mag
                if len(packet)<index or packet[-index]!=m:raise ValueError('Bad superframe index')
                sizes=[int.from_bytes(packet[len(packet)-index+1+i*mag:len(packet)-index+1+(i+1)*mag],'little') for i in range(units)]
                if not all(sizes) or sum(sizes)!=len(packet)-index:raise ValueError('Bad superframe sizes')
            coded+=units;packets.append((pts,packet))
    if sum(len(p) for _,p in packets)>64*1024*1024:raise ValueError('Prefix exceeds native staging bound')
    with tempfile.TemporaryDirectory(prefix='pstube-pool-') as temp:
        prefix=Path(temp)/'prefix.ivf';head=bytearray(header);struct.pack_into('<I',head,24,frames)
        with prefix.open('wb') as f:
            f.write(head)
            for pts,p in packets:f.write(struct.pack('<IQ',len(p),pts));f.write(p)
        errors=tempfile.TemporaryFile();process=subprocess.Popen(['ffmpeg','-v','error','-i',str(prefix),'-fps_mode','passthrough','-pix_fmt','yuv420p','-f','rawvideo','pipe:1'],stdout=subprocess.PIPE,stderr=errors)
        result=bytearray(b'PSTREF01'+struct.pack('<6I',w,h,frames,coded,1000000,1))
        try:
            for pts,p in packets:
                frame=process.stdout.read(w*h*3//2)
                if len(frame)!=w*h*3//2:raise ValueError('Missing software picture')
                ysize=w*h;y=frame[:ysize];u=frame[ysize:ysize+ysize//4];v=frame[ysize+ysize//4:];uv=bytearray(ysize//2);uv[0::2]=u;uv[1::2]=v
                grid=bytes(y[(r*h//36)*w+c*w//64] for r in range(36) for c in range(64))
                for plane in (u,v):grid+=bytes(plane[(r*h//36//2)*(w//2)+c*w//64//2] for r in range(36) for c in range(64))
                result+=struct.pack('<QQQIIII',pts,fnv(p),fnv(grid),len(p),zlib.crc32(y),zlib.crc32(uv),0)
            if process.stdout.read(1) or process.wait(timeout=30):raise ValueError('Extra pictures or software failure')
        finally:
            if process.poll() is None:process.kill();process.wait()
            process.stdout.close();errors.close()
    output.write_bytes(result);print(f'PASS: {len(packets)} packets/{coded} coded units, reference {len(result)} bytes')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('source',type=Path);p.add_argument('output',type=Path);p.add_argument('--frames',type=int,default=190,choices=range(190,3601));a=p.parse_args();make(a.source,a.output,a.frames)
