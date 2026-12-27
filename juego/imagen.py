#!/usr/bin/env python3
"""imagen.py [hondo] [patrón]: llamadas de la última imagen anotada (swImagen), sangradas; hondo = cuántos niveles se enseñan."""
import bisect,pathlib,re,struct,subprocess,sys
B=pathlib.Path(__file__).resolve().parent.parent/'build/juego'; K=pathlib.Path.home()/'devkitpro/devkitARM/bin'
f=max((pathlib.Path.home()/'.atlas/azahar').glob('*/*/**/skyward/imagen.bin'),key=lambda p:p.stat().st_mtime); d=f.read_bytes(); L=struct.unpack('<%dI'%(len(d)//4),d)
S=sorted((int(a,16),n) for a,t,n in re.findall(r'^([0-9a-f]+) ([tTwW]) (.*)$',subprocess.run([K/'arm-none-eabi-nm','-C',B/'juego_t.elf'],capture_output=True,text=True).stdout,re.M)); A=[a for a,_ in S]
h=int(sys.argv[1]) if len(sys.argv)>1 else 6; pat=re.compile(sys.argv[2]) if len(sys.argv)>2 else None
R=[(x>>26,re.sub(r'\(.*','',S[bisect.bisect_right(A,x&0x3FFFFFF)-1][1])) for x in L]; print(len(R),'llamadas')
ant=None; n=0
for q,nom in R:
    if q>h or pat and not pat.search(nom): continue
    if (q,nom)==ant: n+=1; continue
    if n: print('   '+'  '*ant[0]+f'(x{n+1})')
    n=0; ant=(q,nom); print('  '*q+nom)
