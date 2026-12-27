#!/usr/bin/env python3
"""datos.py: resuelve lo que le falta a enlaza.py (faltan_real.txt) y escribe build/juego/relleno/:
 datos.s   datos del main.dol del usuario que el código usa por su nombre, ya en el orden de bytes de la 3DS
 alias.txt un mismo símbolo con dos nombres (el que pide el código y el que lo define)
 faltas.s  funciones que aún no están decompiladas: avisan por su nombre y devuelven 0 (1, «hecho», las de borrar, mover y dibujar un actor)
 Imprime la lista de estas últimas: es lo más urgente de la decompilación."""
import collections,pathlib,re,struct,subprocess,sys
P=pathlib.Path(__file__).resolve().parent; S=P.parent.parent/'ss'; B=P.parent/'build/juego'; R=B/'relleno'; R.mkdir(exist_ok=True); K=pathlib.Path.home()/'devkitpro/devkitARM/bin'
sym={}; dire={}
for l in (S/'config/SOUE01/symbols.txt').open():
    m=re.match(r'(\S+) = (\.\w+):0x(\w+); // type:(\w+)(?: size:0x(\w+))?(.*)',l)
    if m: sym[m[1]]=(m[2],int(m[3],16),m[4],int(m[5] or '0',16),m[6]); dire.setdefault(int(m[3],16),m[1])
dol=(S/'orig/SOUE01/sys/main.dol').read_bytes(); H=struct.unpack('>54I',dol[:216])
def lee(a,n):
    for i in range(18):
        if H[18+i]<=a<H[18+i]+H[36+i]: o=H[i]+a-H[18+i]; return dol[o:o+n]
    raise KeyError(hex(a))
def cw(s):
    m=re.match(r'_ZNK?((?:\d+\w+?)+)E$',s)
    if not s.startswith('_ZN'): return s
    i=4 if s[3]=='K' else 3; n=[]
    while s[i:i+1].isdigit(): m=re.match(r'\d+',s[i:]); i+=len(m[0]); n.append(s[i:i+int(m[0])]); i+=int(m[0])
    if s[i:]!='E': return s
    q=n[:-1]; return n[-1]+'__'+('' if len(q)==1 else f'Q{len(q)}')+''.join(f'{len(x)}{x}' for x in q)
# Datos con campos de distinto tamaño: b=1 byte, h=2, w=4 y puntero o entero, 0=ceros (memoria de trabajo)
FORMATO={'lbl_804DBF50':'w'*12,'lbl_804DBF80':'w'*12,'GXNtsc480Int':'whhhhhhww'+'b'*2+'b'*24+'b'*7+'b','OBJECT_NAMES':'s'*(0xAFC//4),
 # las banderas de historia, de objetos y de mazmorra son parejas de bytes {palabra, desplazamiento y tamaño}
 'StoryflagManager__STORYFLAG_DEFINITIONS':'b'*0x964,'ItemflagManager__ITEMFLAG_DEFINITIONS':'b'*0x3FC,'DungeonflagManager__FLAG_DEFINITIONS':'b'*0x28}
faltan=list(dict.fromkeys(l.split()[1] for f in('faltan_real.txt','faltan_relleno.txt') if (B/f).exists() for l in (B/f).read_text().split('\n') if l and 'sw_' not in l))
if '-a' in sys.argv and (B/'faltan_todo.txt').exists(): faltan=list(dict.fromkeys((B/'faltan_todo.txt').read_text().split()+faltan)) # -a: añade a lo ya resuelto (al quitar referencias aparecen otras)
(B/'faltan_todo.txt').write_text('\n'.join(faltan))
D=['.section .rodata','.balign 4']; Z=['.bss']; textos={}
hecho=set()
for s in faltan:
    k=cw(s); t=sym.get(k)
    if not t or t[2]!='object': continue
    sec,a,_,n,ex=t; hecho.add(s)
    if 'bss' in sec: Z+=['.balign 8',f'.global {s}',f'{s}: .space {max(n,8)}']; continue
    d=lee(a,n); f=FORMATO.get(k)
    if k=='LinkEventActionsMaybe': # {delta, virtual, función, opciones} de la Wii -> {función, delta, opciones}
        D+=['.section .rodata','.balign 4',f'.global {s}',f'{s}:']
        for o in range(0,n,16):
            de,vt,fu,op=struct.unpack('>iiII',d[o:o+16]); assert de==0 and vt in(0,-1) or fu==0,(o,de,vt)
            D.append(f' .word {{F{fu:X}}}, 0, 0x{op:X}' if fu else f' .word 0, 0, 0x{op:X}')
        continue
    if not f: f=('h'*(n//2) if '2byte' in ex else 'b'*n if 'data:byte' in ex else 'w'*(n//4))
    D+=['.section .data' if sec in('.data','.sdata') else '.section .rodata','.balign 4',f'.global {s}',f'{s}:']; o=0
    for c in f:
        q={'b':1,'h':2}.get(c,4); v=int.from_bytes(d[o:o+q],'big'); o+=q
        if c=='s':
            if v:
                e=b''
                while not e.endswith(b'\0'): e+=lee(v+len(e),1)
                textos[v]=e
            D.append(f' .word {"sw_texto_%X"%v if v else 0}')
        elif c=='w' and 0x80004000<=v<0x80700000: print('puntero sin tratar en',k,hex(v),dire.get(v)); D.append(' .word 0')
        else: D.append(f' .{dict(b="byte",h="hword").get(c,"word")} 0x{v:X}')
D.append('.section .rodata')
for v,e in textos.items(): D+=[f'sw_texto_{v:X}: .byte '+','.join(map(str,e))]
# Alias: nombre del compilador de la Wii -> función nuestra con la misma clase y nombre
O=[str(o) for o in (B/('obj_t' if '-t' in sys.argv else 'obj')).rglob('*.o')]; defs=set()
for i in range(0,len(O),300):
    for l in subprocess.run([str(K/'arm-none-eabi-nm'),'--defined-only',*O[i:i+300]],capture_output=True,text=True).stdout.split('\n'):
        p=l.split()
        if len(p)==3 and p[1] in 'TWtVvDBRdbr': defs.add((p[2],p[1]))
defs=sorted(defs); dem=subprocess.run([str(K/'arm-none-eabi-c++filt')],input='\n'.join(x for x,_ in defs),capture_output=True,text=True).stdout.split('\n')
porn=collections.defaultdict(set)
for (g,t),d in zip(defs,dem):
    if t in 'tdbr': continue
    porn[re.sub(r'\(.*','',d)].add(g)
def cwdem(k):
    m=re.match(r'(.+?)__(?=[\dQF])(?:Q(\d))?(.*)$',k)
    if not m: return None
    n=[]; r=m[3]
    for _ in range(int(m[2] or 1)):
        q=re.match(r'(\d+)',r)
        if not q: break
        r=r[len(q[1]):]; n.append(r[:int(q[1])]); r=r[int(q[1]):]
    return '::'.join(n+[m[1]]),r
A=[];F=[];PORSITIO=[]
for s in faltan:
    if s in hecho or s=='main': continue
    c=cwdem(s) if not s.startswith('_Z') else None
    g=porn.get(c[0],set()) if c else set()
    if not g and not s.startswith('_Z') and s in porn: g=porn[s]
    if not g:
        z=re.sub(r'\(.*','',subprocess.run([str(K/'arm-none-eabi-c++filt'),s],capture_output=True,text=True).stdout.strip()) if s.startswith('_Z') and not s.startswith('_ZTV') else ''
        if z in porn: g=porn[z]
    g={x for x in g if x!=s}
    d=re.search(r'fn_(8[0-9A-F]{7})',s) if not g else None         # llamada por su dirección a algo que ya tiene nombre
    if d and dire.get(int(d[1],16),s)!=s: k=dire[int(d[1],16)]; q=cwdem(k); g=porn.get(q[0],set()) if q else porn.get(k,set()); PORSITIO.append((s,k,len(g)))
    if len(g)>1 and c: g={x for x in g if x.endswith(c[1].lstrip('C')[1:])} if len({x for x in g if x.endswith(c[1].lstrip('C')[1:])})==1 else {min((x for x in g if x.endswith(c[1].lstrip('C')[1:])),key=len,default=next(iter(g)))}
    if len(g)==1: A.append((s,g.pop()))
    elif len(g)>1: print('varias para',s,sorted(g)[:4]); F.append(s)
    else: F.append(s)
def porDir(m):
    k=dire.get(int(m[1],16),''); c=cwdem(k); g=porn.get(c[0],set()) if c else porn.get(k,set())
    if not g: n='sw_acc_'+m[1]; F.append(n); return n
    return sorted(g)[0]
D=[re.sub(r'\{F(\w+)\}',porDir,x) for x in D]
(R/'datos.s').write_text('\n'.join(D+Z)+'\n')
(R/'alias.txt').write_text('\n'.join(f'{a} {b}' for a,b in A))
# De la consola: no hacen nada ni avisan
cons=re.compile(r'(GX|__GX|AX|AI|DC|IC|LC|OS|__OS|PPC|NAND|SC|THP|HBM|WPAD|KPAD|CX|ARC|LMS_|TPL|VI|WENC|DVD|MEM|_stack|_ZN4nw4r2db|SCR)')
T=['.text','.arm']; X=['.section .rodata']
for i,s in enumerate(F):
    if s.startswith('_ZTV'): T+=['.section .data','.balign 4',f'.global {s}',f'{s}: .word 0,0']+[' .word sw_falta_virtual']*200+['.text']; continue
    if cons.match(s): T+=['.balign 4',f'.global {s}',f'.type {s},%function',f'{s}: mov r0,#0',' bx lr']; continue
    T+=['.balign 4',f'.global {s}',f'.type {s},%function',f'{s}: push {{r3,lr}}',f' ldr r0,=sw_n{i}',' bl sw_falta',f' mov r0,#{int(bool(re.search(r"(doDelete|[dD]raw|xecute|xecuteInEvent|PostCreate)Ev$",s)))}',' vmov s0,r0',' pop {r3,pc}',' .ltorg']; X.append(f'sw_n{i}: .asciz "{s}"')
(R/'faltas.s').write_text('\n'.join(T+X)+'\n')
for f in('datos','faltas'):
    r=subprocess.run([str(K/'arm-none-eabi-gcc'),'-march=armv6k','-mfloat-abi=hard','-mfpu=vfp','-c',str(R/f'{f}.s'),'-o',str(R/f'{f}.o')],capture_output=True,text=True); print(r.stderr[:800],end='')
J=[x for x in F if not cons.match(x)]; (R/'por_decompilar.txt').write_text('\n'.join(J)); (R/'consola.txt').write_text('\n'.join(x for x in F if cons.match(x)))
print(len(PORSITIO),'por su dirección; sin función nuestra:',[a for a,k,n in PORSITIO if not n]); print(len(hecho),'datos,',len(A),'alias,',len(F),'funciones que faltan:',len(J),'del juego y',len(F)-len(J),'de la consola')
