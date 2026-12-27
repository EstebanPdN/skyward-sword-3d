#!/usr/bin/env python3
"""original.py: pictures of the original game, taken by itself in Dolphin, for the scenes of a list.

  original.py lista.txt [ids or parts...] [-r] [-j N] [-c K] [-t N]   build/referencia/original/<id>_<step>.png (400x240) and nativo/ (570x456),
                                                              build/referencia/donde.txt: Link, the event and the camera in each,
                                                              and actores.txt: profile x how many

An id may have * in it; a part is what follows a line "# == name" of the list (corta, secuencias, todas). A few calls of the game go through recorrido.cpp, which lives in memory the game leaves free; the disc (sw.iso) is only read.
Scenes that already have their pictures, taken with the same line, are skipped (-r takes them again); -j N runs N copies of Dolphin at once, numbered from K
(two runs at the same time need different numbers); -t N tells also where everything is in each of the first N steps (build/referencia/traza/<id>.txt).
"""
import fcntl, json, os, pathlib, re, shutil, signal, struct, subprocess, sys, threading, time
try:
    import numpy as np
    from PIL import Image
except ImportError:
    for p in sorted((pathlib.Path.home() / '.cache/codex-runtimes').glob('*/dependencies/python/bin/python3')):
        if sys.executable != str(p): os.execv(str(p), [str(p), *sys.argv])
    raise SystemExit('hace falta un Python con numpy y Pillow')

AQUI = pathlib.Path(__file__).resolve().parent
RAMA = AQUI.parent
RAIZ = next(p for p in AQUI.parents if (p / 'sw.iso').exists())
SS, OBRA = RAIZ / 'ss', RAMA / 'build/referencia'
SALIDA = OBRA / 'original'
HECHAS = SALIDA / 'hechas.json'                        # id: the line its pictures were taken with
DOLPHIN = '/Applications/Dolphin.app/Contents/MacOS/Dolphin'
CODIGO, LISTA, CABE = 0x8068C000, 0x80698000, 0x8000   # recorrido.cpp and its list
SEMILLA, TOPE = 100, 3600
ANCHO, ALTO, LADO = 608, 456, 19                       # 19 columns less at each side: 16:9 -> 5:3
BYTES = ANCHO * ALTO * 4
DONDE = '>3f3i32s32s6f2f2if4i3f3f2I12x'                         # what recorrido.cpp leaves after each picture (Donde)


def simbolos():
    d = (SS / 'build/SOUE01/main.elf').read_bytes()
    sh, = struct.unpack('>I', d[32:36]); n, = struct.unpack('>H', d[48:50])
    S = [struct.unpack('>10I', d[sh + 40 * i:sh + 40 * i + 40]) for i in range(n)]
    r = {}
    for s in S:
        if s[1] != 2: continue
        t = d[S[s[6]][4]:S[s[6]][4] + S[s[6]][5]]
        for k in range(s[4], s[4] + s[5], 16):
            a, v, _, i, _, x = struct.unpack('>IIIBBH', d[k:k + 16])
            if x and a:
                q = t[a:t.index(b'\0', a)].decode('latin1')
                if q not in r or i >> 4: r[q] = v
    return r


def enlaza(objeto, sim):
    """The object placed at CODIGO: its bytes and the address of each of its functions."""
    d = objeto.read_bytes()
    sh, = struct.unpack('>I', d[32:36]); n, nn = struct.unpack('>HH', d[48:52])
    S = [struct.unpack('>10I', d[sh + 40 * i:sh + 40 * i + 40]) for i in range(n)]
    donde, fin = {}, CODIGO
    for orden in ((1, 6), (1, 2), (1, 3), (8, 3)):     # code, constants, data, zeros
        for i, s in enumerate(S):
            if (s[1], s[2] & 7) == orden and s[5]:
                fin = (fin + max(s[8], 8) - 1) & -max(s[8], 8); donde[i] = fin; fin += s[5]
    m = bytearray(fin - CODIGO)
    for i, a in donde.items():
        if S[i][1] == 1: m[a - CODIGO:a - CODIGO + S[i][5]] = d[S[i][4]:S[i][4] + S[i][5]]
    tabla = next(s for s in S if s[1] == 2); t = d[S[tabla[6]][4]:][:S[tabla[6]][5]]
    V, mio, faltan = [], {}, set()
    for k in range(tabla[4], tabla[4] + tabla[5], 16):
        a, v, _, i, _, x = struct.unpack('>IIIBBH', d[k:k + 16]); q = t[a:t.index(b'\0', a)].decode('latin1')
        if x in donde: v += donde[x]; mio[q] = v
        elif x == 0 and q: v = sim.get(q); 
        V.append((v, q))
    for s in S:
        if s[1] != 4 or s[7] not in donde: continue
        for k in range(s[4], s[4] + s[5], 12):
            o, info, mas = struct.unpack('>IIi', d[k:k + 12]); v, q = V[info >> 8]
            if v is None: faltan.add(q); continue
            v += mas; aqui = donde[s[7]] + o; j = aqui - CODIGO; tipo = info & 255
            if tipo == 1: m[j:j + 4] = struct.pack('>I', v)
            elif tipo == 4: m[j:j + 2] = struct.pack('>H', v & 0xFFFF)
            elif tipo == 5: m[j:j + 2] = struct.pack('>H', v >> 16)
            elif tipo == 6: m[j:j + 2] = struct.pack('>H', (v + 0x8000) >> 16 & 0xFFFF)
            elif tipo == 10: m[j:j + 4] = struct.pack('>I', struct.unpack('>I', m[j:j + 4])[0] & 0xFC000003 | (v - aqui) & 0x3FFFFFC)
            else: raise SystemExit(f'relocación {tipo} en {q}')
    if faltan: raise SystemExit('sin dirección: ' + ' '.join(sorted(faltan)))
    if fin > LISTA: raise SystemExit('el añadido no cabe')
    return bytes(m), mio


def compila():
    o = OBRA / 'recorrido.o'
    if o.exists() and o.stat().st_mtime > (AQUI / 'recorrido.cpp').stat().st_mtime: return o
    msl = 'src/PowerPC_EABI_Support/'
    r = subprocess.run(['build/tools/wibo', 'build/tools/sjiswrap.exe', 'build/compilers/Wii/1.5/mwcceppc.exe', '-nodefaults', '-proc', 'gekko', '-align', 'powerpc',
        '-enum', 'int', '-fp', 'hardware', '-Cpp_exceptions', 'off', '-O4,p', '-inline', 'auto', '-pragma', 'cats off', '-pragma', 'warn_notinlined off', '-maxerrors', '20',
        '-nosyspath', '-RTTI', 'off', '-fp_contract', 'off', '-str', 'reuse', '-enc', 'SJIS', '-sdata', '0', '-sdata2', '0', '-DBUILD_VERSION=0', '-DVERSION_SOUE01',
        '-DPLATFORM_WII', '-DNDEBUG=1', '-lang=c++', *[x for i in ('include', 'build/SOUE01/include', 'src', msl + 'MSL/MSL_C/MSL_Common/Include',
        msl + 'MSL/MSL_C/MSL_Common_Embedded/Math/Include', msl + 'MSL/MSL_C/PPC_EABI/Include', msl + 'MSL/MSL_C++/MSL_Common/Include', msl + 'Runtime/Inc',
        msl + 'MetroTRK') for x in ('-i', i)], '-c', os.path.relpath(AQUI / 'recorrido.cpp', SS), '-o', os.path.relpath(o, SS)], cwd=SS, capture_output=True, text=True)
    if r.returncode or not o.exists(): raise SystemExit(r.stdout + r.stderr)
    return o


CAMBIA = {'KPADReadEx': 'swMando', 'KPADRead': 'swMando3', 'KPADGetUnifiedWpadStatus': 'swUnificado', 'KPADSetConnectCallback': 'swConecta', 'KPADGetMplsWorkSize': 'sw32',
          'KPADGetMplsStatus': 'swMpls', 'KPADIsEnableMplsDpdRevise': 'swMenosUno', 'KPADWorkMplsCalibration': 'swCero', 'WPADProbe': 'swTipo', 'WPADGetWorkMemorySize': 'sw32',
          'WPADGetInfoAsync': 'swInfo', 'WPADControlSpeaker': 'swAltavoz', 'loadTitleScreen__10dScTitle_cFUl': 'swTitulo'}
NADA = '''KPADInitEx KPADSetControlMplsCallback KPADSetPosParam KPADSetHoriParam KPADSetDistParam KPADSetAccParam KPADSetBtnRepeat KPADSetReviseMode KPADEnableMpls
KPADDisableMpls KPADResetMpls KPADStartMplsCalibration KPADStopMplsCalibration KPADSetMplsWorkarea KPADDisableMplsZeroPlay KPADSetMplsZeroPlayParam KPADSetMplsZeroDriftMode
KPADEnableMplsDirRevise KPADDisableMplsDirRevise KPADSetMplsDirReviseParam KPADSetMplsDirReviseBase KPADEnableMplsAccRevise KPADDisableMplsAccRevise KPADSetMplsAccReviseParam
KPADEnableMplsDpdRevise KPADDisableMplsDpdRevise KPADSetMplsDpdReviseParam WPADControlMotor WPADRegisterAllocator WPADDisconnect WPADSetAutoSleepTime
WPADResetAutoSleepTimeCount WPADSetAcceptConnection'''.split()
FIJO = {'getPadStatus__13dPadManager_cFv': 6, 'isOutOfBattery__13dPadManager_cFv': 0, 'WPADGetRadioSensitivity': 100, 'WPADGetSpeakerVolume': 0, 'WPADCanSendStreamData': 0,
        'WPADSendStreamData': 0xFFFF}
LLAMADAS = [('OSInit', 'ClearArena', 'swLimpia'), ('execute__6dSys_cFv', 'endRender__6dSys_cFv', 'swFinDibujo'), ('execute__6dSys_cFv', 'staticExecute__8dScene_cFv', 'swEscena')]


def dol():
    """The game's program with recorrido.cpp inside, without its list."""
    sim = simbolos(); codigo, mio = enlaza(compila(), sim)
    d = bytearray((SS / 'build/SOUE01/main.dol').read_bytes())
    o, a, n = (list(struct.unpack('>18I', d[k:k + 72])) for k in (0, 72, 144))
    def sitio(v):
        for i in range(18):
            if n[i] and a[i] <= v < a[i] + n[i]: return o[i] + v - a[i]
        raise SystemExit(hex(v))
    def pon(v, *w): d[sitio(v):sitio(v) + 4 * len(w)] = struct.pack(f'>{len(w)}I', *(x & 0xFFFFFFFF for x in w))
    salto = lambda de, a, liga=0: 0x48000000 | (a - de) & 0x3FFFFFC | liga
    sin = [q for q in [*CAMBIA, *NADA, *FIJO] if q not in sim]
    if sin: print('no están en symbols.txt:', *sin)
    for q, f in CAMBIA.items():
        if q in sim: pon(sim[q], salto(sim[q], mio[f]))
    for q in NADA:
        if q in sim: pon(sim[q], 0x4E800020)
    for q, v in FIJO.items():
        if q in sim: pon(sim[q], 0x38600000 | v, 0x4E800020)
    for dentro, de, f in LLAMADAS:
        v = sim[dentro]
        while struct.unpack('>I', d[sitio(v):sitio(v) + 4])[0] != salto(v, sim[de], 1): v += 4
        pon(v, salto(v, mio[f], 1))
    v = sim['__vt__8dStage_c']
    while struct.unpack('>I', d[sitio(v):sitio(v) + 4])[0] != sim['execute__8dStage_cFv']: v += 4
    pon(v, mio['swPasoEscena'])
    codigo += bytes(-len(codigo) & 31)
    libre = [i for i in range(7) if not n[i]][0], [i for i in range(7, 18) if not n[i]][0]
    for i, donde, trozo in ((libre[0], CODIGO, codigo), (libre[1], LISTA, bytes(CABE))):
        d += bytes(-len(d) & 31); o[i], a[i], n[i] = len(d), donde, len(trozo); d += trozo
    d[0:72], d[72:144], d[144:216] = (struct.pack('>18I', *x) for x in (o, a, n))
    return d, o[libre[1]]


def lee(ruta):
    """The common format: id stage room layer entrance night pictures [step:buttons:steps[:x:y[:roll]] ...] [@x,y,z,turn] [+hN[=v] | +oN[=v] | +eN[=v] ...]

    Stage TITLE: the title screen (room: loadTitleScreen's number; layer 28 and entrance 48, or 26 and 55 when nothing is saved).
    +h36: story flag 36 set before starting; +o11: item 11; +e10: flag 10 of the scene, set at step 0."""
    r, parte = [], ''
    for l in open(ruta, encoding='utf-8'):
        if l.startswith('# == '): parte = l[5:].split()[0]
        p = l.split('#')[0].split()
        if len(p) < 7: continue
        t = [x.split(':') for x in p[7:] if x[0].isdigit()]; s = [x[1:].split(',') for x in p[7:] if x[0] == '@']
        b = [(int(x[2:].split('=')[0]) | {'o': 0x8000, 'e': 0x4000}.get(x[1], 0), int((x + '=1').split('=')[1])) for x in p[7:] if x[0] == '+']
        r.append(dict(id=p[0], nombre=p[1], sala=int(p[2]), capa=int(p[3]), entrada=int(p[4]), noche=int(p[5]), fotos=sorted(map(int, p[6].split(','))),
                      teclas=[(int(x[0]), int(x[2]), int(x[1], 16), *(int(v) for v in (x[3:] + ['0'])[:3])) if len(x) > 4 else (int(x[0]), int(x[2]), int(x[1], 16), 999, 0, 0) for x in t],
                      sitio=[float(v) for v in s[0]] if s else None, banderas=b, linea=l.strip(), parte=parte,
                      como=' '.join(p[1:6] + p[7:])))
    return r


def elige(E, quiero):
    return [e for e in E if not quiero or any(x == e['parte'] or re.fullmatch(x.replace('*', '.*'), e['id']) for x in quiero)]


def paquete(E, traza=0):
    b = struct.pack('>4s4i12x', b'RECO', len(E), SEMILLA, TOPE, traza)
    for e in E:
        b += struct.pack('>12s4BHH', e['nombre'].encode(), e['sala'] & 255, e['capa'], e['entrada'], e['noche'], len(e['fotos']), len(e['teclas']))
        b += struct.pack('>60H', *(e['fotos'] + [0] * 60)[:60])
        for t in (e['teclas'] + [(0, 0, 0, 999, 0, 0)] * 40)[:40]: b += struct.pack('>HHIhhhxx', *t)
        x, y, z, g = e['sitio'] or (0, 0, 0, 0); b += struct.pack('>3fhBB', x, y, z, (int(g) + 0x8000) % 0x10000 - 0x8000, bool(e['sitio']), min(len(e['banderas']), 12))
        for f in (e['banderas'] + [(0, 0)] * 12)[:12]: b += struct.pack('>HH', *f)
    return b


TANDA = (CABE - 32) // (20 + 120 + 40 * 16 + 16 + 12 * 4)


def ajustes(u):
    c = u / 'Config'; c.mkdir(parents=True, exist_ok=True)
    (c / 'Dolphin.ini').write_text('''[Core]
EmulationSpeed = 0.0
CPUThread = True
FastDiscSpeed = True
SkipIPL = True
EnableCheats = False
GFXBackend = Metal
WiiSDCard = False
WiimoteContinuousScanning = False
WiimoteEnableSpeaker = False
[Interface]
ConfirmStop = False
PauseOnFocusLost = False
UsePanicHandlers = False
OnScreenDisplayMessages = False
[Display]
Fullscreen = False
RenderToMain = False
RenderWindowWidth = 320
RenderWindowHeight = 180
RenderWindowAutoSize = False
KeepWindowOnTop = False
DisableScreenSaver = False
[DSP]
Backend = No Audio Output
Volume = 0
MuteOnDisabledSpeedLimit = True
[Analytics]
Enabled = False
PermissionAsked = True
[AutoUpdate]
UpdateTrack =
[Input]
BackgroundInput = False
''')
    (c / 'GFX.ini').write_text('''[Settings]
InternalResolution = 1
MSAA = 0
ShowFPS = False
[Hardware]
VSync = False
[Enhancements]
ForceTrueColor = True
[Hacks]
EFBToTextureEnable = False
DeferEFBCopies = False
XFBToTextureEnable = True
SkipDuplicateXFBs = True
[Settings]
SafeTextureCacheColorSamples = 0
''')


def imagen(d):
    """Three RGBA8 strips of the frame buffer (4x4 blocks: alpha and red, then green and blue) as rows of RGB."""
    b = np.frombuffer(d, np.uint8).reshape(ALTO // 4, ANCHO // 4, 2, 4, 4, 2)
    rgb = np.stack([b[:, :, 0, :, :, 1], b[:, :, 1, :, :, 0], b[:, :, 1, :, :, 1]], -1)
    return rgb.transpose(0, 2, 1, 3, 4).reshape(ALTO, ANCHO, 3)


def guarda(rgb, nombre):
    n = Image.fromarray(rgb[:, LADO:ANCHO - LADO])
    n.save(SALIDA / 'nativo' / f'{nombre}.png'); n.resize((400, 240), Image.BOX).save(SALIDA / f'{nombre}.png')


def donde(b):
    """Two lines: Link, the event and the camera, told as the port tells them (donde() of its recorrido.cpp), and some more; and the actors,
    as profile number x how many."""
    lx, ly, lz, sala, accion, estado, evento, escena, *r = struct.unpack(DONDE, b[:struct.calcsize(DONDE)])
    c, (campo, vuelco, actores, giro, marcha, tendencia, modo, estilo, choque, lejos, subida, vuelta, tx, ty, tz, azar, azarP) = r[:6], r[6:]
    evento, escena = (x.split(b'\0')[0].decode('cp932', 'replace') for x in (evento, escena))
    P = struct.unpack_from(f'>{actores}H', b, struct.calcsize(DONDE)); P = ' '.join(f'{p}x{P.count(p)}' for p in sorted(set(P)))
    return (f'Link en {lx:.0f} {ly:.0f} {lz:.0f}, sala {sala}, accion {accion}; ' if sala != -1 or accion else 'sin Link; ') + (f"evento '{evento}' ({escena or '-'}), estado {estado}" if evento else
        'sin evento') + '; camara %.0f %.0f %.0f mira %.0f %.0f %.0f' % tuple(c) + f'; campo {campo:.1f}, vuelco {vuelco:.1f}, giro {giro}, marcha {marcha:.1f}, actores {actores}; juego: tendencia {tendencia}, modo {modo}, estilo {estilo}, lejos {lejos:.0f} {subida:.1f} {vuelta:.1f}, choque {choque} en {tx:.0f} {ty:.0f} {tz:.0f}; azar {azar:08x} {azarP:08x}', P


def entero(b):
    n = struct.calcsize(DONDE); return len(b) >= n and len(b) >= n + 2 * struct.unpack_from('>i', b, 24 + 64 + 24 + 8)[0]


def apunta(e, bien, dondes):
    with open(SALIDA / 'hechas.cerrojo', 'w') as f:    # two runs may be writing
        fcntl.flock(f, fcntl.LOCK_EX)
        if bien:
            h = json.loads(HECHAS.read_text()) if HECHAS.exists() else {}
            h[e['id']] = e['como']; p = HECHAS.with_suffix('.nuevo'); p.write_text(json.dumps(h, indent=0)); p.replace(HECHAS)
        if dondes:
            for n, a in enumerate((OBRA / 'donde.txt', OBRA / 'actores.txt')):
                d = dict(l.split(': ', 1) for l in a.read_text().splitlines() if ': ' in l) if a.exists() else {}
                d.update({f"{e['id']}_{k}": v[n] for k, v in dondes.items()}); p = a.with_suffix('.nuevo')
                p.write_text(''.join(f'{k}: {v}\n' for k, v in sorted(d.items(), key=lambda x: (x[0].rsplit('_', 1)[0], int(x[0].rsplit('_', 1)[1]))))); p.replace(a)


class Copia:
    """One Dolphin with its own folder: goes through its scenes, and starts again after one that stops it."""
    def __init__(self, n, base, hueco):
        self.u, self.base, self.hueco, self.p = RAMA / f'build/dolphin{n or ""}', base, hueco, None
        self.u.mkdir(parents=True, exist_ok=True); self.cerrojo = open(self.u / 'en_uso', 'w')
        try: fcntl.flock(self.cerrojo, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError: raise SystemExit(f'la copia {n} ya está en marcha: usa -c con otro número')
        ajustes(self.u); self.nand = self.u / 'Wii/title/00010000/534f5545/data'; self.obra = OBRA / f'copia{n}'; self.obra.mkdir(parents=True, exist_ok=True)

    fin = False                                        # the program is ending: no more launches
    dondes, trazas, traza = {}, {}, 0                  # id: {step: where everything was}; how many steps to tell

    def cierra(self):
        if self.p and self.p.poll() is None:
            self.p.terminate()
            try: self.p.wait(5)
            except subprocess.TimeoutExpired: self.p.kill(); self.p.wait()
        self.p = None

    def recoge(self, E):
        """Takes what the game has left. Returns (scene, event) pairs."""
        r = []
        for f in sorted(self.nand.glob('[abdfpqxz][0-9]*'), key=lambda f: (f.name[1:5], f.name[0])):
            que, i, k = f.name[0], int(f.name[1:5]), int(f.name[6:10])
            if que == 'f':
                b = f.read_bytes()
                if not entero(b[BYTES:]): continue
                guarda(imagen(b[:BYTES]), f"{E[i]['id']}_{k}"); self.dondes.setdefault(E[i]['id'], {})[k] = donde(b[BYTES:])
            elif que == 'd':
                b = f.read_bytes()
                if not entero(b): continue
                self.trazas.setdefault(E[i]['id'], {})[k] = donde(b)[0]
            f.unlink(); r.append((i, que, k))
        return r

    def pasa(self, E, dice):
        """Goes through E; returns the scenes left to do after one that stops the game."""
        d = bytearray(self.base); b = paquete(E, self.traza); d[self.hueco:self.hueco + len(b)] = b
        (self.obra / 'main.dol').write_bytes(d)
        (self.obra / 'cambia.xml').write_text('<wiidisc version="1"><id game="SOUE"/><options><section name="s"><option name="o" id="o"><choice name="c"><patch id="p"/></choice>'
            '</option></section></options><patch id="p"><file disc="main.dol" external="main.dol"/></patch></wiidisc>')
        (self.obra / 'juego.json').write_text('{"type":"dolphin-game-mod-descriptor","version":1,"base-file":"%s","display-name":"referencia","riivolution":{"patches":[{"xml":"%s",'
            '"root":"%s","options":[{"section-name":"s","option-id":"o","option-name":"o","choice":1}]}]}}' % (RAIZ / 'sw.iso', self.obra / 'cambia.xml', self.obra))
        if Copia.fin: return []
        for f in self.nand.glob('[abdfpqxz][0-9]*'): f.unlink()
        self.p = subprocess.Popen(['nice', '-n', '10', DOLPHIN, '-b', '-e', str(self.obra / 'juego.json'), '-u', str(self.u)], stdout=open(self.obra / 'dolphin.txt', 'w'), stderr=subprocess.STDOUT)
        va, hechas, visto = -1, set(), time.time()
        while True:
            time.sleep(0.2)
            for i, que, k in self.recoge(E):
                visto = time.time()
                if que in 'ab': va = i
                if que == 'b' and os.environ.get('P2_ESPERA'): print(f"      {E[i]['id']}: {k} imágenes cargando")
                if que == 'f': hechas.add((i, k))
                if que in 'xq': dice(E[i], 'no empieza' if que == 'x' else f'se para en el paso {k}'); va = i
                if que == 'z': self.cierra(); return []
                if que == 'f' and k >= E[i]['fotos'][-1]: dice(E[i], '')
            if Copia.fin: self.cierra(); return []
            murio = self.p.poll() is not None
            if murio or time.time() - visto > (60 if va < 0 else 40):
                self.cierra()
                if va < 0: raise SystemExit('Dolphin no arranca: mira ' + str(self.obra / 'dolphin.txt'))
                dice(E[va], 'se cierra' if murio else 'se queda parado'); return E[va + 1:]


def main():
    a = sys.argv[1:]; otra = '-r' in a; a = [x for x in a if x != '-r']; o = {'-j': 1, '-c': 0, '-t': 0}
    for k in o:
        if k in a: i = a.index(k); o[k] = int(a[i + 1]); del a[i:i + 2]
    j, Copia.traza = o['-j'], o['-t']
    if not a: raise SystemExit(__doc__)
    E = elige(lee(a[0]), a[1:])
    (SALIDA / 'nativo').mkdir(parents=True, exist_ok=True)
    hechas = json.loads(HECHAS.read_text()) if HECHAS.exists() else {}
    D = {l.split(': ')[0] for l in (OBRA / 'donde.txt').read_text().splitlines()} if (OBRA / 'donde.txt').exists() else set()
    if not otra: E = [e for e in E if hechas.get(e['id']) != e['como'] or not all(f"{e['id']}_{f}" in D and (SALIDA / f"{e['id']}_{f}.png").exists() for f in e['fotos'])]
    if not E: print('ya están todas'); return
    base, hueco = dol(); cerrojo, t0, n, mal = threading.Lock(), time.time(), [0], []
    def dice(e, que):
        with cerrojo:
            n[0] += 1
            if que: mal.append((e, que))
            apunta(e, not que, Copia.dondes.pop(e['id'], {}))
            if e['id'] in Copia.trazas:
                (OBRA / 'traza').mkdir(exist_ok=True)
                (OBRA / f"traza/{e['id']}.txt").write_text(''.join(f"{e['id']}_{k}: {v}\n" for k, v in sorted(Copia.trazas.pop(e['id']).items())))
            print(f"{time.time() - t0:6.0f} s  {n[0]}/{len(E)}  {e['id']}  {que or 'bien'}", flush=True)
    copias = [Copia(o['-c'] + i, base, hueco) for i in range(j)]
    def hilo(c, mias):
        while mias:
            mias = c.pasa(mias[:TANDA], dice) + mias[TANDA:]
    H = [threading.Thread(target=hilo, args=(c, E[i::j])) for i, c in enumerate(copias)]
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))
    try:
        for h in H: h.daemon = True; h.start()
        while any(h.is_alive() for h in H): time.sleep(0.2)
    finally:
        Copia.fin = True
        for h in H: h.join(8)
        for c in copias: c.cierra()
    with open(SALIDA / 'fallos.txt', 'a') as f:
        for e, que in mal: f.write(f"{que}: {e['linea']}\n")
    print(f'{n[0] - len(mal)} escenas bien, {len(mal)} mal, {time.time() - t0:.0f} s')


if __name__ == '__main__': main()
