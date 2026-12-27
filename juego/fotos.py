#!/usr/bin/env python3
"""fotos.py salida.png [desde] [hasta] [cada]: junta en una lámina las fotos de la pantalla que dejó juego_t (swFoto)."""
import pathlib,struct,sys,zlib
D=max((pathlib.Path.home()/'.atlas/azahar').glob('*/*/**/skyward/fotos'),key=lambda p:p.stat().st_mtime)
a,b,c=[int(x) for x in (sys.argv[2:]+['0','999999','1'][len(sys.argv)-2:])[:3]]
F=[f for f in sorted(D.glob('*.raw')) if a<=int(f.stem)<=b][::c]; W=min(5,len(F)); H=(len(F)+W-1)//W; w,h=404,244; L=[bytearray(b'\x40\x40\x60'*(w*W)) for _ in range(h*H)]
for i,f in enumerate(F):
    d=f.read_bytes()
    for y in range(240):
        r=d[(239-y)*1200:(240-y)*1200]; q=bytearray(1200); q[0::3]=r[2::3]; q[1::3]=r[1::3]; q[2::3]=r[0::3]
        x=(i%W)*w*3; L[(i//W)*h+y][x:x+1200]=q
t=lambda n,d: struct.pack('>I',len(d))+n+d+struct.pack('>I',zlib.crc32(n+d))
pathlib.Path(sys.argv[1]).write_bytes(b'\x89PNG\r\n\x1a\n'+t(b'IHDR',struct.pack('>IIBBBBB',w*W,h*H,8,2,0,0,0))+t(b'IDAT',zlib.compress(b''.join(b'\0'+bytes(l) for l in L),6))+t(b'IEND',b''))
print(D,[f.stem for f in F])
