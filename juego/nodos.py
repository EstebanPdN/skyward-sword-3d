#!/usr/bin/env python3
"""nodos.py: comprueba con el compilador de la 3DS dónde queda cada enlace de lista que el juego da con un número fijo.
CodeWarrior pone la tabla virtual detrás de los datos declarados antes; GCC la pone siempre delante, y esos números cambian."""
import pathlib,re,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
P=pathlib.Path(__file__).resolve().parent; S=P.parent.parent/'ss'; GEN=P.parent/'build/juego/gen'; K=pathlib.Path.home()/'devkitpro/devkitARM/bin'
F=[x for x in re.search(r"^F='(.*)'\.split",(P/'sondeo.py').read_text(),re.M)[1].split() if x!='-fsyntax-only']
# cabecera | clase | miembro | número en el código
T='''m/m2d.h|m2d::Base_c|mLink|0
egg/core/eggDisposer.h|EGG::Disposer|mList|8
egg/core/eggThread.h|EGG::Thread|mLink|0x44
egg/core/eggHeap.h|EGG::Heap|mNode|0x1c
m/m3d/m_shadow.h|m3d::mShadowChild_c|mNode|0
m/m3d/m_bline.h|m3d::bline_c|field_0x00|0
toBeSorted/sword_proj_effect_list.h|dSwordProjEffect_c|mNode|0
toBeSorted/time_area_mgr.h|dTimeAreaShape_c|mNode|4
toBeSorted/sound_info.h|SoundInfo|mLink|12
d/d_light_env.h|ActorLighting|mNode|0
d/t/d_t_mass_obj.h|dTgMassObjInstance|mLink|0
d/col/bg/d_bg_s.h|MapLineSegment|mLink|8
nw4r/lyt/lyt_pane.h|nw4r::lyt::detail::PaneBase|mLink|4
nw4r/lyt/lyt_animation.h|nw4r::lyt::AnimTransform|mLink|4
nw4r/lyt/lyt_group.h|nw4r::lyt::Group|mLink|4
nw4r/lyt/lyt_group.h|nw4r::lyt::detail::PaneLink|mLink|0
nw4r/lyt/lyt_types.h|nw4r::lyt::AnimationLink|mLink|0
nw4r/lyt/lyt_arcResourceAccessor.h|nw4r::lyt::FontRefLink|mNode|0
nw4r/lyt/lyt_arcResourceAccessor.h|nw4r::lyt::ArcResourceLink|mLink|0
nw4r/snd/snd_Sound3DListener.h|nw4r::snd::Sound3DListener|mNode|0x64
d/snd/d_snd_sound.h|dSndControl_c|mNode|0x24
d/snd/d_snd_sound.h|dSndSound_c|mBgmMgrNode|8
d/snd/d_snd_source.h|dSoundSource_c|mMgrLink|0xE8
d/snd/d_snd_source.h|dSoundSource_c|mGroupLink|0x138
d/snd/d_snd_source.h|dSoundSource_c|mSubSourceLink|0x14C
d/snd/d_snd_source_group.h|dSndSourceGroup_c|mNode1|0
d/snd/d_snd_source_group.h|dSndSourceGroup_c|mNode2|8
d/snd/d_snd_se_sound.h|dSndSeSound_c|mSourceLink|4
d/snd/d_snd_se_sound.h|dSndSeSound_c|mPoolLink|0xC
d/snd/d_snd_bgm_sound.h|dSndBgmSound_c|mBgmMgrNode|0xF0
d/snd/d_snd_distant_sound_actor.h|dSndDistantSoundActor_c|mPoolLink|0xE4
d/snd/d_snd_distant_sound_actor.h|dSndDistantSoundActor_c|mSourceLink|0xEC
d/snd/d_snd_source_enemy.h|dSndSourceEnemy_c|mMgrEnemyLink|0x15C
d/snd/d_snd_source_harp_related.h|dSndSourceHarpRelated_c|mMgrHarpLink|0x160'''
T+='''
nw4r/snd/snd_AxVoice.h|nw4r::snd::detail::AxVoice|node|0x40
nw4r/snd/snd_AxManager.h|nw4r::snd::detail::AxManager::CallbackListNode|node|0
nw4r/snd/snd_BasicSound.h|nw4r::snd::detail::BasicSound|mPriorityLink|0xf0
nw4r/snd/snd_BasicSound.h|nw4r::snd::detail::BasicSound|mSoundPlayerPlayLink|0xf8
nw4r/snd/snd_BasicSound.h|nw4r::snd::detail::BasicSound|mSoundPlayerPriorityLink|0x100
nw4r/snd/snd_BasicSound.h|nw4r::snd::detail::BasicSound|mExtSoundPlayerPlayLink|0x108
nw4r/snd/snd_Channel.h|nw4r::snd::detail::Channel|mLink|0xd8
nw4r/snd/snd_DisposeCallbackManager.h|nw4r::snd::detail::DisposeCallback|mDisposeLink|0
nw4r/snd/snd_FxBase.h|nw4r::snd::FxBase|mFxLink|4
nw4r/snd/snd_PlayerHeap.h|nw4r::snd::detail::PlayerHeap|mLink|0x18
nw4r/snd/snd_SoundThread.h|nw4r::snd::detail::SoundThread::SoundFrameCallback|mLink|0
nw4r/snd/snd_SoundThread.h|nw4r::snd::detail::SoundThread::PlayerCallback|mLink|0
nw4r/snd/snd_StrmPlayer.h|nw4r::snd::detail::StrmPlayer::StrmDataLoadTask|link|0x2c
nw4r/snd/snd_Task.h|nw4r::snd::detail::Task|mTaskLink|4
nw4r/snd/snd_Voice.h|nw4r::snd::detail::Voice|mLinkNode|0xfc
JSystem/JStudio/JStudio/stb.h|JStudio::stb::TObject|ocObject_|12
JSystem/JStudio/JStudio/fvb.h|JStudio::fvb::TObject|mNode|12
JSystem/JStudio/JStudio/ctb.h|JStudio::ctb::TObject|ocObject_|12
JSystem/JStudio/JStudio/jstudio-control.h|JStudio::TCreateObject|mNode|4'''
PARCHADO={'m2d::Base_c':4,'m3d::mShadowChild_c':4,'m3d::bline_c':4,'SoundInfo':16,'ActorLighting':4,'mDisposeLink':4,'nw4r::snd::detail::SoundThread::SoundFrameCallback':4,'nw4r::snd::detail::SoundThread::PlayerCallback':4} # lo que ya pone gekko.py
mal=0
def uno(l):
    h,c,m,n=l.split('|')
    t=f'#include "d/a/d_a_base.h"\n#include "{h}"\nvoid f(){{ __asm__("@@ %c0" : : "i"(__builtin_offsetof({c},{m}))); }}\n'
    r=subprocess.run([str(K/'arm-none-eabi-g++'),*F,'-O1','-Dprivate=public','-Dprotected=public','-S','-x','c++','-include',str(P/'compat.h'),*sum((['-I',str(x)] for x in(P/'include',GEN/'include',S/'include',S/'src',S/'build/SOUE01/include')),[]),'-','-o','-'],cwd=S,input=t,capture_output=True,text=True)
    return l,r,re.search(r'@@ #?(\d+)',r.stdout)
for l,r,q in ThreadPoolExecutor(8).map(uno,T.split('\n')):
    h,c,m,n=l.split('|')
    if not q: print('NO COMPILA',l,r.stderr.strip().splitlines()[-1:] and [x for x in r.stderr.splitlines() if 'error' in x][:1]); mal+=1; continue
    n=str(PARCHADO.get(c,PARCHADO.get(m,n)))
    if int(q[1])!=int(n,0): print(f'{c}::{m}: el código dice {n}, aquí es {int(q[1]):#x}'); mal+=1
print(mal,'por arreglar')
