# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""make-dng.py FILE: writes a small RAW photo (a 640 x 480 DNG, its top left quarter bright)."""
import struct,sys
W,H=640,480
def cfa(x,y):
    v = 40000 if x<W//2 and y<H//2 else 9000   # bright top left quarter
    return v
data=b''.join(struct.pack('<%dH'%W,*[cfa(x,y) for x in range(W)]) for y in range(H))
tags=[]
def t(tag,typ,vals):
    fmt={1:'B',2:'s',3:'H',4:'I',5:'II',10:'ii'}[typ]
    if typ==2: b=vals; n=len(vals)
    elif typ in(5,10): b=b''.join(struct.pack('<'+fmt,*v) for v in vals); n=len(vals)
    else: b=struct.pack('<%d%s'%(len(vals),fmt),*vals); n=len(vals)
    tags.append((tag,typ,n,b))
t(254,4,[0]);t(256,4,[W]);t(257,4,[H]);t(258,3,[16]);t(259,3,[1]);t(262,3,[32803]);t(271,2,b'Test\0');t(272,2,b'Cam\0');t(273,4,[0]);t(274,3,[1]);t(277,3,[1]);t(278,4,[H]);t(279,4,[len(data)]);t(284,3,[1])
t(33421,3,[2,2]);t(33422,1,[0,1,1,2]);t(50706,1,[1,4,0,0]);t(50707,1,[1,1,0,0]);t(50708,2,b'Test Cam\0');t(50714,3,[0]);t(50717,4,[65535])
t(50721,10,[(1,1),(0,1),(0,1),(0,1),(1,1),(0,1),(0,1),(0,1),(1,1)]);t(50728,5,[(1,1),(1,1),(1,1)]);t(50778,3,[21])
tags.sort(); n=len(tags); off=8+2+12*n+4; ifd=struct.pack('<H',n); extra=b''; pos=None
size=sum(len(b)+(len(b)&1) for *_,b in tags if len(b)>4)
for tag,typ,c,b in tags:
    if tag==273: b=struct.pack('<I',off+size)
    if len(b)<=4: ifd+=struct.pack('<HHI',tag,typ,c)+b.ljust(4,b'\0')
    else:
        ifd+=struct.pack('<HHII',tag,typ,c,off+len(extra)); extra+=b+(b'\0' if len(b)&1 else b'')
open(sys.argv[1],'wb').write(b'II*\0'+struct.pack('<I',8)+ifd+struct.pack('<I',0)+extra+data)
