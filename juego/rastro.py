#!/usr/bin/env python3
"""rastro.py [líneas]: lee el rastro que dejó juego_t.3dsx en la tarjeta del emulador de este chat y pone nombres."""
import bisect,pathlib,re,subprocess,sys
B=pathlib.Path(__file__).resolve().parent.parent/'build/juego'; K=pathlib.Path.home()/'devkitpro/devkitARM/bin'
f=max((pathlib.Path.home()/'.atlas/azahar').glob('*/*/**/skyward/rastro.txt'),key=lambda p:p.stat().st_mtime)
S=sorted((int(a,16),n) for a,t,n in re.findall(r'^([0-9a-f]+) ([tTwW]) (.*)$',subprocess.run([K/'arm-none-eabi-nm','-C',(B/'en_marcha.elf' if (B/'en_marcha.elf').exists() else B/'juego_t.elf')],capture_output=True,text=True).stdout,re.M)); A=[a for a,_ in S]
def nom(m):
    i=bisect.bisect_right(A,int(m[0],16))-1; return re.sub(r'\(.*','',S[i][1]) if i>=0 else m[0]
T=f.read_text(errors='replace').split('\n'); print(f,len(T))
for l in T[-int(sys.argv[1]) if len(sys.argv)>1 else 0:]: print(re.sub(r'\b[0-9a-f]{6,7}\b',nom,l).replace(' ',' > ') if l.startswith('#') else re.sub(r'\b[0-9a-f]{6,7}\b',nom,l) if l[:1]=='+' or re.match(r'\d+> ',l) else l)
