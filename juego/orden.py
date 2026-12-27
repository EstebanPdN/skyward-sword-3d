#!/usr/bin/env python3
"""orden.py ELF PERFIL…: escribe orden.ld, el orden de las funciones que más se llaman, a partir de los perfil-*.txt de juego_p y su .elf.
El procesador guarda 16 KB de código y recuerda dónde están 64 páginas de 4 KB. Con las funciones de cada paso repartidas por 11 MB,
casi cada llamada cae en una página que no recuerda; juntas ocupan unos cientos de KB. El emulador no lo nota: solo la consola.
Cada función va detrás de quien más la llama (hasta llenar una página), y los grupos, de más a menos llamados."""
import bisect,collections,os,pathlib,subprocess,sys
PAGINA=4096; MINIMO=0.05 # llamadas por paso
elf,*perfiles=sys.argv[1:]
nm=pathlib.Path(os.environ.get('DEVKITPRO') or pathlib.Path.home()/'devkitpro')/'devkitARM/bin/arm-none-eabi-nm'
S=[]
for l in subprocess.run([str(nm),'-n','-S','--defined-only',elf],capture_output=True,text=True,check=True).stdout.splitlines():
    p=l.split()
    if len(p)==4 and p[2] in 'tTwW': S.append((int(p[0],16),int(p[1],16),p[3]))
D=[s[0] for s in S]
def quien(a): i=bisect.bisect_right(D,a)-1; return S[i][2] if i>=0 else None
TAM={n:t for _,t,n in S}; llamadas=collections.Counter(); arcos=collections.defaultdict(collections.Counter)
for f in perfiles:
    L=[l.split() for l in pathlib.Path(f).read_text().splitlines()]; seg=float(next(x for x in L[0] if x.startswith('seconds='))[8:])
    for p in L[1:]:
        if p[0]=='c': llamadas[quien(int(p[1],16)+8)]+=int(p[2])/(seg*30)/len(perfiles)
        elif p[0]=='e' and p[1]!='0': arcos[quien(int(p[2],16))][quien(int(p[1],16))]+=int(p[3])
F=[f for f,n in llamadas.most_common() if n>=MINIMO and f in TAM]; G={f:[f] for f in F}
for f in F: # de la más llamada a la menos: su grupo, detrás del de quien la llama
    for q,_ in arcos[f].most_common(3):
        if q in G and G[q] is not G[f] and sum(TAM[x] for x in G[q]+G[f])<=PAGINA:
            G[q]+=G[f]
            for x in G[f]: G[x]=G[q]
            break
grupos=list({id(g):g for g in G.values()}.values()); grupos.sort(key=lambda g:-sum(llamadas[x] for x in g)/sum(TAM[x] for x in g))
sal=pathlib.Path(__file__).with_name('orden.ld')
sal.write_text('/* Lo escribe orden.py con lo medido en el juego. La consola empieza por el primer byte: eso tiene que seguir siendo crt0. */\n.text : {\n    KEEP(*(.crt0))\n    KEEP(*(.init))\n'
    +''.join(f'    *(.text.{f})\n' for g in grupos for f in g)+'}\n')
print(sum(map(len,grupos)),'funciones,',sum(TAM[f] for g in grupos for f in g)>>10,'KB,',len(grupos),'grupos')
