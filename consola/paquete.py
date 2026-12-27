#!/usr/bin/env python3
"""paquete.py programa.elf salida.cia [--final]: hace un CIA. Sin --final lleva el título de pruebas de forge.test
(0xF7E52); con --final, el del juego."""
import os,pathlib,subprocess,sys
P=pathlib.Path(__file__).resolve().parent; D=pathlib.Path(os.environ.get('DEVKITPRO') or pathlib.Path.home()/'devkitpro'); T=D/'tools/bin'
FINAL=('Skyward Sword 3D','The Legend of Zelda: Skyward Sword','CTR-P-SKYW','0xD0521'); PRUEBA=('Skyward (prueba)','Prueba del port de Skyward Sword','CTR-P-SKYT','0xF7E52')
def q(*a): subprocess.run([str(x) for x in a],check=True,stdout=subprocess.DEVNULL)
def paquete(elf,cia,final=False,titulo=None):
    t,l,p,i=FINAL if final else PRUEBA; B=pathlib.Path(cia).with_suffix(''); r=(P/'skyward.rsf.in').read_text()
    for k,v in(('TITULO',titulo or t),('PRODUCTO',p),('ID',i),('COMPRIME','false')): r=r.replace('@'+k+'@',v)
    B.with_suffix('.rsf').write_text(r); b=P.parent/'build/consola/cartel.bnr'
    if not b.exists() or b.stat().st_mtime<(P/'cartel.png').stat().st_mtime: q(T/'bannertool','makebanner','-i',P/'cartel.png','-a',P/'silencio.wav','-o',b)
    q(T/'smdhtool','--create',titulo or t,l,'EstebanPdN',P.parent/'assets/icon-48.png',B.with_suffix('.smdh'))
    q(D/'devkitARM/bin/arm-none-eabi-objcopy','--strip-debug',elf,B.with_suffix('.limpio.elf'))
    q(T/'makerom','-f','ncch','-o',B.with_suffix('.cxi'),'-rsf',B.with_suffix('.rsf'),'-elf',B.with_suffix('.limpio.elf'),'-icon',B.with_suffix('.smdh'),'-banner',b,'-target','t','-exefslogo')
    q(T/'makerom','-f','cia','-o',cia,'-content',str(B.with_suffix('.cxi'))+':0:0','-target','t')
    for s in('.limpio.elf','.cxi','.rsf','.smdh'): B.with_suffix(s).unlink()
if __name__=='__main__':
    a=[x for x in sys.argv[1:] if x[:2]!='--']; paquete(a[0],a[1],'--final' in sys.argv); print(a[1],os.path.getsize(a[1]))
