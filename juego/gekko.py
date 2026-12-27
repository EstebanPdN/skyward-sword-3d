#!/usr/bin/env python3
"""gekko.py <ss> <salida>: copia de ss/{include,src} solo los archivos con ensamblador de la Wii, ya traducido a C.
Cada registro de pares se vuelve dos floats (x_0, x_1); el compilador quita los que sobran. Las ramas con #else en C no se tocan."""
import ast,pathlib,re,sys
FUERA=re.compile(r'PowerPC_EABI|TRK|/revolution/|common\.h$')
FP2={'fmuls':'*','fadds':'+','fsubs':'-','fdivs':'/','ps_mul':'*','ps_add':'+','ps_sub':'-','fmul':'*','fadd':'+','fsub':'-'}
class Mal(Exception): pass
# Cosas sueltas que solo acepta el compilador de la Wii: archivo -> (texto, cambio)
PARCHES={
 # El dragón solo destruye la animación del agua. La base libera las dos
 # animaciones compartidas y borra sus punteros, incluso si repite doDelete.
 'src/REL/d/a/npc/d_a_npc_aqua_dragon.cpp':[
  ('int dAcNpcAdr_c::doDelete() {\n    delete mpAnmPlayer;\n    delete mpAnmTexPat;\n',
   'int dAcNpcAdr_c::doDelete() {\n')],
 # La catapulta devuelve enteros temporales. Referenciarlos después del
 # return hace que GCC emita una lectura de la dirección cero en F406.
 'include/d/a/obj/d_a_obj_ballista.h':[
  ('const s32 &getLoadState() const;', 's32 getLoadState() const;'),
  ('const s32 &getMoveDir() const;', 's32 getMoveDir() const;')],
 'src/REL/d/a/obj/d_a_obj_ballista.cpp':[
  ('const s32 &dAcOBallista_c::getLoadState() const', 's32 dAcOBallista_c::getLoadState() const'),
  ('const s32 &dAcOBallista_c::getMoveDir() const', 's32 dAcOBallista_c::getMoveDir() const')],
 # los triángulos del mapa se guardan la primera vez que se dibujan (port/mapa.hpp)
 'src/d/col/bg/d_bg_w_kcol.cpp':[('#include "d/col/bg/d_bg_w_kcol.h"\n','#include "d/col/bg/d_bg_w_kcol.h"\n#include "port/mapa.hpp"\n'),('GXBegin(GX_TRIANGLES, GX_VTXFMT0, ','port::mapa::triangulos('),('GXPosition3f32(','port::mapa::punto('),
  ('void dBgWKCol::DrawOnMap(int idx, bool param2) {\n','void dBgWKCol::DrawOnMap(int idx, bool param2) {\n    if (!GetIsDraw(idx)) return;\n    const port::mapa::Malla malla(this, idx, param2);\n    if (malla.sabida) return;\n')],
 'src/d/col/bg/d_bg_w.cpp':[('#include "d/col/bg/d_bg_w.h"\n','#include "d/col/bg/d_bg_w.h"\n#include "port/malla.hpp"\n#include "port/mapa.hpp"\n'),('GXBegin(GX_TRIANGLES, GX_VTXFMT0, ','port::mapa::triangulos('),('GXPosition3f32(','port::mapa::punto('),
  ('void dBgW::DrawOnMap(int idx, bool param2) {\n','void dBgW::DrawOnMap(int idx, bool param2) {\n    if (!GetIsDraw(idx)) return;\n    const port::mapa::Malla malla(this, idx, param2);\n    if (malla.sabida) return;\n'),
  # de una malla que mueve el juego (la arena) solo se rehace lo que ha cambiado (port/malla.hpp)
  ('    // PORT: recalcula todos los planos y cajas del modelo cada vez que se mueve\n    CopyOldMtx();\n','    CopyOldMtx();\n    if (ChkNoCalcVtx()) {\n        port::malla::mueve(*this); // PORT\n        return;\n    }\n'),
  ('        int startIdx = mpBgd->mBlkTbl[i].field_0x0;\n','        if (port::malla::quieto(i)) {\n            i++;\n            continue;\n        }\n        int startIdx = mpBgd->mBlkTbl[i].field_0x0;\n'),
  ('void cBgW::MakeBlckBnd(int blkIdx, mVec3_c *pMin, mVec3_c *pMax) {\n','void cBgW::MakeBlckBnd(int blkIdx, mVec3_c *pMin, mVec3_c *pMax) {\n    if (port::malla::quieto(blkIdx)) {\n        return;\n    }\n'),
  ('void cBgW::FreeArea() {\n','void cBgW::FreeArea() {\n    port::malla::olvida(this);\n'),
  ('    mFlags = GLOBAL_e;\n    mpVtxTbl = nullptr;\n\n    if (pbgd == nullptr) {','    port::malla::olvida(this);\n    mFlags = GLOBAL_e;\n    mpVtxTbl = nullptr;\n\n    if (pbgd == nullptr) {')],
 'src/REL/d/a/obj/d_a_obj_desert.cpp':[('#include "nw4r/g3d/g3d_scnmdl.h"\n','#include "nw4r/g3d/g3d_scnmdl.h"\n#include "port/malla.hpp"\n'),('    mBgW.Move();\n    updateVertices();\n','    mBgW.Move();\n    updateVertices();\n    calcNormals();\n'),
  ('    executeEntries();\n    smooth();\n\n','    executeEntries();\n    smooth();\n    if (port::malla::iguales(mBgW.GetBackVtx(), mBgW.GetVtxTbl(), mBgW.GetVtxNum())) {\n        return; // PORT: nada se ha movido y las normales son las de antes\n    }\n\n')],
 # dos mil veces por paso (¿es este el escenario tal?), y casi siempre difieren en las primeras letras
 'src/toBeSorted/d_lib.cpp':[('    size_t lhs_len = strlen(lhs);\n    size_t rhs_len = strlen(rhs);\n\n    return (lhs_len == rhs_len) && strncmp(lhs, rhs, lhs_len) == 0;\n','    while (*lhs == *rhs) {\n        if (*lhs == 0) {\n            return true;\n        }\n        lhs++, rhs++;\n    }\n    return false;\n')],
 # raíces cuadradas y vectores: tan cortos que van dentro de quien los usa (nativo/include/rvl/MTX/vec.h), con las mismas cuentas
 'include/nw4r/math/math_arithmetic.h':[('f32 FrSqrt(f32 x);\n','inline f32 FrSqrt(f32 x) {\n    const f32 r = 1.0f / __builtin_sqrtf(x), medio = r * 0.5f;\n    return -(r * r * x - 3.0f) * medio;\n}\n')],
 'src/nw4r/math/math_arithmetic.cpp':[('f32 FrSqrt(register f32 x) {','static f32 FrSqrtOriginal(register f32 x) {')],
 'include/egg/math/eggMath.h':[('#include "common.h"\n','#include "common.h"\n#include "nw4r/math/math_arithmetic.h"\n'),('    static T lcm(T, T);\n};\n','    static T lcm(T, T);\n};\ntemplate <>\ninline f32 Math<f32>::sqrt(f32 x) {\n    return nw4r::math::FSqrt(x);\n}\n')],
 'src/egg/math/eggMath.cpp':[('template <>\nf32 Math<f32>::sqrt(f32 x) {\n    return nw4r::math::FSqrt(x);\n}\n','')],
 'src/d/col/bg/d_bg_s.cpp':[('    GXSetTexCoordScaleManually(GX_TEXCOORD0, FALSE, 0x1F, 0x1F);\n    GXSetTexCoordBias(GX_TEXCOORD0, FALSE, FALSE);\n','')],
 'src/egg/core/eggHeap.cpp':[('void *operator new(size_t, void *p) {\n    return p;\n}\n','#include <new> // el de C++20 ya esta en la biblioteca\n')],
 # pruebas: empezar partida sin la pantalla de selección y en otro escenario (escena.txt, solo en la versión con rastro)
 'src/toBeSorted/d_event_director.cpp':[('            dLytMeterSuiryuScoreComp_c *score = dLytMeter','            dLytMeterSuiryuScoreComp_c *score; score = dLytMeter')],
 # fallo del original: al acabar una película el puntero sigue en el reproductor ya borrado, y al salir lo vuelve a usar
 'src/REL/d/d_lyt_seeker_stone.cpp':[('            mpThpPlayer->destroy();\n            mpThpPlayer->deleteRequest();\n        }\n        dStage_c::GetInstance()->fadeIn(1, 15);','            mpThpPlayer->destroy();\n            mpThpPlayer->deleteRequest();\n            mpThpPlayer = nullptr;\n        }\n        dStage_c::GetInstance()->fadeIn(1, 15);')],
 'src/REL/d/d_title_manager.cpp':[('void dTitleMgr_c::executeState_FileSelect() {\n','extern "C" bool swEmpieza();\nvoid dTitleMgr_c::executeState_FileSelect() {\n    if (swEmpieza()) { dScGame_c::startNewGameFile(); return; }\n'),
  # el teclado en pantalla de la Wii se cambia por el de la consola: devuelve el nombre, o nada si se cancela
  ('void dTitleMgr_c::executeState_Input() {\n    FileManager *fileMgr = FileManager::GetInstance();\n','extern "C" bool swNombre(u16 *a, int cabe);\nvoid dTitleMgr_c::executeState_Input() {\n    FileManager *fileMgr = FileManager::GetInstance();\n    if (mStep == 0) {\n        wchar_t nombre[9] = {0};\n        if (!swNombre((u16 *)nombre, 9)) { mStateMgr.changeState(StateID_FileSelect); return; }\n        fileMgr->mAntiCommitFlag = 1;\n        fileMgr->setHeroname(nombre);\n        fileMgr->mAntiCommitFlag = 0;\n        dScGame_c::startNewGameFile();\n        mStep = 6;\n    }\n')],
 'src/d/d_sc_game.cpp':[('void dScGame_c::startNewGameFile() {','extern "C" const char *swEscena(const char *, int);\nvoid dScGame_c::startNewGameFile() {'),('actuallyTriggerEntrance("F405", 0, 0, 0,','actuallyTriggerEntrance(swEscena("F405", 0), swEscena("", 1)[0], swEscena("", 2)[0], swEscena("", 3)[0],'),
  # las franjas al fijar un enemigo
  ('#include "toBeSorted/unk_save_time.h"\n','#include "toBeSorted/unk_save_time.h"\n#include "port/lapiz.hpp"\n'),
  ('void dScGame_c::ScGameScreenTargeting::drawLetterbox(f32 amount) {\n','void dScGame_c::ScGameScreenTargeting::drawLetterbox(f32 amount) { // PORT\n    using namespace port::lapiz;\n    static const u8 negro[4] = {0, 0, 0, 255};\n    if (amount <= 0.0f) {\n        return;\n    }\n    empieza();\n    lienzo(kDelJuego);\n    sinMatriz();\n    rectangulo(kDelJuego.izquierda, kDelJuego.derecha, kDelJuego.arriba, kDelJuego.arriba - amount, negro);\n    rectangulo(kDelJuego.izquierda, kDelJuego.derecha, kDelJuego.abajo + amount, kDelJuego.abajo, negro);\n}\n#if 0\n{\n'),
  ('void dScGame_c::ScGameScreenTargeting::draw() {','#endif\nvoid dScGame_c::ScGameScreenTargeting::draw() {')],
 # orden de bytes: nombres de cuatro letras leídos de golpe, listas de dibujo (siguen como en la Wii) y campos de bits
 'src/d/d_rawarchive.cpp':[('    memcpy(&mgr->mPrefix, name, len);\n','    memcpy(&mgr->mPrefix, name, len);\n    mgr->mPrefix = __builtin_bswap32(mgr->mPrefix);\n')],
 'src/egg/gfx/eggAnalizeDL.cpp':[('*reinterpret_cast<const u16 *>(pCommand + 1)','u16(pCommand[1] << 8 | pCommand[2])'),('*reinterpret_cast<const u16 *>(pCommand);','u16(pCommand[0] << 8 | pCommand[1]);')],
 'include/d/a/obj/d_a_obj_stage_crack.h':[('            u32 _unused : 20;\n            u32 stage : 4;\n            u32 frameTime : 8;\n','            u32 frameTime : 8;\n            u32 stage : 4;\n            u32 _unused : 20;\n')],
 'src/d/d_heap.cpp':[('    sAssert::assert();','    OSReport("SIN SITIO en %s: pide %u, mayor hueco %u\\n", arg->heap->mName, arg->size, arg->heap->getAllocatableSize(4));\n    sAssert::assert();'),('#include "s/s_Assert.h"','#include "s/s_Assert.h"\n#include "rvl/OS.h"\n#include "rvl/MEM.h"\nextern "C" { bool swEsJuego(bool, bool); void *malloc(unsigned); void free(void *); }\n#define APARTE(n) if (!swEsJuego(false, false)) return malloc(n)\nextern "C" u32 __ctru_heap, __ctru_heap_size;\n#define AJENO(p) if (u32(p) - __ctru_heap < __ctru_heap_size) return free(p) // lo de un monton ya deshecho no es de nadie: se deja, como en la Wii'),
  ('operator new(size_t size) {','operator new(size_t size) {\n    APARTE(size);'),('operator new[](size_t size) {','operator new[](size_t size) {\n    APARTE(size);'),('operator delete(void *ptr) {','operator delete(void *ptr) {\n    AJENO(ptr);'),('operator delete[](void *ptr) {','operator delete[](void *ptr) {\n    AJENO(ptr);')],
 'include/d/d_pad_manager.h':[('return mCalibrationFinished;','return true; // nada que calibrar en la 3DS')],
 'src/d/d_pad_manager.cpp':[('    PadStatus_e ret = PAD_NORMAL;\n','    PadStatus_e ret = PAD_NORMAL;\n    return ret; // el mando es la propia consola: siempre esta\n'),('bool dPadManager_c::isOutOfBattery() {','bool dPadManager_c::isOutOfBattery() {\n    return false;')],
 # la tubería de la GPU: una cola en memoria, en el orden de bytes de la Wii (la lee gpu/gpu.cpp)
 'include/rvl/GX/GXHardware.h':[('extern volatile union {','extern u8 *sw_cola;\nstruct SwTubo {\n    struct B { void operator=(int v) { *sw_cola++ = u8(v); } } c, uc;\n    struct M { void operator=(int v) { u16 x = __builtin_bswap16(u16(v)); __builtin_memcpy(sw_cola, &x, 2); sw_cola += 2; } } s, us;\n    struct W { void operator=(u32 v) { v = __builtin_bswap32(v); __builtin_memcpy(sw_cola, &v, 4); sw_cola += 4; } void operator=(int v) { *this = u32(v); } void operator=(unsigned v) { *this = u32(v); } } i, ui;\n    struct P { void operator=(const void *v) { u32 x = __builtin_bswap32(u32(v)); __builtin_memcpy(sw_cola, &x, 4); sw_cola += 4; } } p;\n    struct F { void operator=(float v) { u32 x; __builtin_memcpy(&x, &v, 4); x = __builtin_bswap32(x); __builtin_memcpy(sw_cola, &x, 4); sw_cola += 4; } } f;\n};\nextern SwTubo sw_tubo;\n#define WGPIPE sw_tubo\nextern volatile union {'),('} WGPIPE AT_ADDRESS(0xCC008000);','} sw_nada;')],
 # la pantalla es 5:3: con 456 de alto le tocan 760 de ancho. El juego reparte cámara y pantallas con este número, como hace con 4:3 y 16:9
 'src/egg/gfx/eggGfxEngine.cpp':[('field_0x16(812)','field_0x16(760)')],
 'src/egg/gfx/eggScreen.cpp':[('     812, 456,\n     nw4r::math::VEC2(0.7881773, 1.0f),','     760, 456,\n     nw4r::math::VEC2(0.84210527f, 1.0f),')],
 # ---- Modelos nativos (P4) ----
 # la hierba: un material para todas y, de cada una, su sitio y su color
 'src/d/tg/d_t_mass_object.cpp':[('#include "nw4r/g3d/g3d_draw1mat1shp.h"\n','#include "nw4r/g3d/g3d_draw1mat1shp.h"\n#include "port/dibujo.hpp"\n'),
  ('    nw4r::g3d::detail::LoadMaterial(mResMat, 0, nullptr, nullptr, false);\n    nw4r::g3d::G3DState::LoadResShpPrePrimitive(mResShp);\n    const static u32 fifoMtx[8] = {\n        GX_IDENTITY, GX_IDENTITY, GX_IDENTITY, GX_IDENTITY, GX_IDENTITY, GX_IDENTITY, GX_IDENTITY, GX_IDENTITY,\n    };\n    nw4r::g3d::fifo::GDSetCurrentMtx(fifoMtx);\n    GXSetCurrentMtx(0);\n','    const port::dibujo::Tinte tinte = {nullptr, nullptr, -1, nullptr};\n    port::dibujo::carga(mResMat, mResShp, tinte);\n'),
  ('                GXLoadPosMtxImm(local160, 0);\n                GXLoadNrmMtxImm(local160, 0);\n                GXSetTevColorS10(GX_TEVREG1, lst.mTevColor);\n                mResShp.CallPrimitiveDisplayList(false);\n','                port::dibujo::otra(mResShp, local160, lst.mTevColor);\n')],
 # ---- Pantallas nativas (P5): los materiales vienen resueltos del Mac y los cuadros van a render:: con port/lapiz.hpp ----
 'include/nw4r/lyt/lyt_resources.h':[('    MaterialResourceNum resNum; // at 0x3C\n','    MaterialResourceNum resNum; // at 0x3C\n    s32 aspecto;                // PORT: port::pantalla::Aspecto, desde aquí\n')],
 'src/nw4r/lyt/lyt_layout.cpp':[('#include "nw4r/lyt/lyt_animation.h"\n','#include "nw4r/lyt/lyt_animation.h"\n#include "rvl/OS.h"\n'),("            case 'mat1': // Material\n","            case 'mat1': OSPanic(__FILE__, __LINE__, \"un BRLYT sin convertir (datos/pantallas.py)\");\n            case 'mat2': // Material, ya del port\n")],
 'src/nw4r/lyt/lyt_pane.cpp':[('#include "nw4r/ut/ut_Color.h"\n','#include "nw4r/ut/ut_Color.h"\n#include "port/lapiz.hpp"\n'),('    GXLoadPosMtxImm(*mtxPtr, GX_PNMTX0);\n    GXSetCurrentMtx(GX_PNMTX0);\n','    port::lapiz::matriz(mtxPtr->m);\n')],
 'src/nw4r/lyt/lyt_common.cpp':[('void detail::SetVertexFormat(bool bModulate, u8 textCoordNum) {\n','#if 0 // PORT: los cuadros los dibuja Material::Draw\nvoid detail::SetVertexFormat(bool bModulate, u8 textCoordNum) {\n'),('// DrawLine__Q34','#endif\n// DrawLine__Q34')],
 'src/nw4r/lyt/lyt_picture.cpp':[('void Picture::Append(const TexMap &texMap) {\n','void Picture::Append(const TexMap &) {} // PORT: nadie la llama\n#if 0\n{\n'),('// ReserveTexCoord__Q34nw4r3lyt7PictureFUc\n','#endif\n'),
  ('        bool bUseVtxCol = mpMaterial->SetupGX(detail::IsModulateVertexColor(mVtxColors, mGlbAlpha), mGlbAlpha);\n        detail::SetVertexFormat(bUseVtxCol, mTexCoordAry.GetSize());\n        detail::DrawQuad(\n            GetVtxPos(), mSize, mTexCoordAry.GetSize(), mTexCoordAry.GetArray(), bUseVtxCol ? mVtxColors : nullptr,\n            mGlbAlpha\n        );\n','        const Material::Cuadro quad = {GetVtxPos(), mSize, mTexCoordAry.GetSize() ? mTexCoordAry.GetArray()[0] : nullptr};\n        mpMaterial->Draw(&quad, 1, mVtxColors, mGlbAlpha);\n')],
 'src/nw4r/lyt/lyt_textBox.cpp':[('#include "nw4r/ut.h" // IWYU pragma: export\n','#include "nw4r/ut.h" // IWYU pragma: export\n#include "port/lapiz.hpp"\n'),('    GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);\n',''),('    GXLoadPosMtxImm(mtx, GX_PNMTX0);\n    GXSetCurrentMtx(GX_PNMTX0);\n','    port::lapiz::matriz(mtx.m);\n')],
 'src/nw4r/ut/ut_ResFontBase.cpp':[('#include "nw4r/ut.h"\n','#include "nw4r/ut.h"\n#include "port/pantalla.hpp"\n'),
  ('    u32 cellsInASheet = texGlyph->sheetRow * texGlyph->sheetLine;\n','    out->sheets = reinterpret_cast<const port::pantalla::Hojas *>(texGlyph->sheetImage); // PORT: PrintGlyph elige el tamaño y busca la celda\n    out->sheetNum = texGlyph->sheetNum;\n    out->index = index;\n    out->widths = GetCharWidthsFromIndex(index);\n    out->height = texGlyph->cellHeight;\n#if 0\n    u32 cellsInASheet = texGlyph->sheetRow * texGlyph->sheetLine;\n'),('    out->cellY = pixelY + 1;\n','    out->cellY = pixelY + 1;\n#endif\n')],
 'src/nw4r/ut/ut_ResFont.cpp':[('#include "nw4r/ut.h"\n','#include "nw4r/ut.h"\n#include "port/lapiz.hpp"\n'),('    header->signature = MAGIC_UNPACKED;\n','    port::lapiz::escrita(header, header->fileSize); // PORT: la GPU lee las hojas donde están\n    header->signature = MAGIC_UNPACKED;\n')],
 'src/nw4r/ut/ut_RomFont.cpp':[('    out->texture = texture;\n','    out->texture = texture;\n    out->sheets = NULL; // PORT: sin letras de la consola\n')],
 'src/d/lyt/d_textbox.cpp':[('void dTextBox_c::setupGX() const {\n','void dTextBox_c::setupGX() const { // PORT: las fuentes 0 y 2 son solo el relleno; la 1 y la 3 llevan borde\n    const bool borde = mFontIdx == 1 || mFontIdx == 3;\n    nw4r::ut::CharWriter::SetupNative(borde ? nw4r::ut::CharWriter::INK_OUTLINE : nw4r::ut::CharWriter::INK_INSIDE, GetColor(mpMaterial->GetTevColor(0)), GetColor(mpMaterial->GetTevColor(1)));\n}\n#if 0\n{\n'),('void dTextBox_c::MySetFontSize(','#endif\nvoid dTextBox_c::MySetFontSize('),('    GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);\n','')],
 'src/d/d_tag_processor.cpp':[('#define READ_U8(src, off) (*((const u8 *)((const u8 *)src + off)))\n','// PORT: los textos se vuelven de 16 en 16 bits en el Mac: dentro de cada pareja los bytes van al revés, y en un número de 32 la mitad alta va primero\n#define READ_U8(src, off) (((const u8 *)(src))[(off) ^ 1])\n'),('#define READ_S8(src, off) (*((const s8 *)((const u8 *)src + off)))\n','#define READ_S8(src, off) ((s8)READ_U8(src, off))\n'),('#define READ_U16(src, off) (*((const u16 *)((const u8 *)src + off)))\n','#define READ_U16(src, off) ((u16)(READ_U8(src, off) << 8 | READ_U8(src, (off) + 1)))\n'),('#define READ_S16(src, off) (*((const s16 *)((const u8 *)src + off)))\n','#define READ_S16(src, off) ((s16)READ_U16(src, off))\n'),('#define READ_U32(src, off) (*((const u32 *)((const u8 *)src + off)))\n','#define READ_U32(src, off) ((u32)READ_U16(src, off) << 16 | READ_U16(src, (off) + 2))\n'),('// Copied exactly from nw4r::ut::CharWriter\nvoid dTagProcessor_c::SetupGXCommon() {\n','// PORT: solo la sombra de un dibujo entre las letras: su forma en negro\nvoid dTagProcessor_c::SetupGXCommon() {}\nvoid dTagProcessor_c::SetupVertexFormat() {}\nvoid dTagProcessor_c::SetupGXWithColorMapping(nw4r::ut::Color min, nw4r::ut::Color max) {\n    nw4r::ut::CharWriter::SetupNative(nw4r::ut::CharWriter::INK_SHADE, min, max);\n}\n#if 0\nvoid dTagProcessor_c::SetupGXCommon() {\n'),('f32 dTagProcessor_c::getMarginForCenteredLine(','#endif\nf32 dTagProcessor_c::getMarginForCenteredLine(')],
 'src/m/m2d.cpp':[('List_Init(&l_list, 0)','List_Init(&l_list, 4)'), # GCC pone la tabla virtual delante (véase abajo)
  ('#include "nw4r/lyt/lyt_init.h"\n','#include "nw4r/lyt/lyt_init.h"\n#include "port/lapiz.hpp"\n'),('    f32 near = 0.0f;\n    f32 far = 500.0f;\n    EGG::Screen s;\n    bool needsAdjust = EGG::Screen::GetTVMode() == EGG::Screen::TV_MODE_16_9;\n    f32 f1 = EGG::Screen::GetSizeXMax(EGG::Screen::TV_MODE_16_9);\n    f32 f2 = EGG::Screen::GetSizeXMax(EGG::Screen::TV_MODE_4_3);\n\n    f32 left = needsAdjust ? f1 * r.left / f2 : r.left;\n    f32 right = needsAdjust ? f1 * r.right / f2 : r.right;\n    s.SetProjectionType(EGG::Frustum::PROJ_ORTHO);\n    s.ResetOrthographic(r.top, r.bottom, left, right, near, far);\n    if (needsAdjust) {\n        s.SetScale(nw4r::math::VEC3(f2 / f1, 1.0f, 1.0f));\n    }\n    s.SetProjectionGX();\n','    port::lapiz::lienzo({r.left, r.right, r.top, r.bottom}); // PORT: el lienzo entero cubre la pantalla, como allí\n')],
 'src/d/lyt/d2d.cpp':[('#include "nw4r/lyt/lyt_utils.h"\n','#include "nw4r/lyt/lyt_utils.h"\n#include "port/lapiz.hpp"\n#include "rvl/OS.h"\n'),("            case 'mat1': // Material\n","            case 'mat1': OSPanic(__FILE__, __LINE__, \"un BRLYT sin convertir (datos/pantallas.py)\");\n            case 'mat2': // Material, ya del port\n"),('    f32 near = 0.0f;\n    f32 far = 500.0f;\n    EGG::Screen s;\n    bool needsAdjust = dGfx_c::isTvModeWidescreen();\n    f32 f1 = EGG::Screen::GetSizeXMax(EGG::Screen::TV_MODE_16_9);\n    f32 f2 = EGG::Screen::GetSizeXMax(EGG::Screen::TV_MODE_4_3);\n\n    f32 left = needsAdjust ? f1 * r.left / f2 : r.left;\n    f32 right = needsAdjust ? f1 * r.right / f2 : r.right;\n    s.SetProjectionType(EGG::Frustum::PROJ_ORTHO);\n    s.ResetOrthographic(r.top, r.bottom, left, right, near, far);\n    if (needsAdjust) {\n        s.SetScale(nw4r::math::VEC3(f2 / f1, 1.0f, 1.0f));\n    }\n    s.SetProjectionGX();\n','    port::lapiz::lienzo({r.left, r.right, r.top, r.bottom}); // PORT: el lienzo entero cubre la pantalla, como allí\n')],
 # fundidos y cuadros de un color
 'src/m/m_color_fader.cpp':[('#include "rvl/VI.h" // IWYU pragma: export\n','#include "rvl/VI.h" // IWYU pragma: export\n#include "port/lapiz.hpp"\n'),('void mColorFader_c::draw() {\n','void mColorFader_c::draw() { // PORT: toda la pantalla\n    if (mFaderColor.a != 0) {\n        port::lapiz::pantalla(&mFaderColor.r);\n    }\n}\n#if 0\n{\n'),('    GXPosition3f32(-h, VI_VIRTUAL_HALF_HEIGHT, 0);\n\n    // GXEnd();\n}\n','}\n#endif\n')],
 'src/egg/core/eggColorFader.cpp':[('#include "egg/core/eggColorFader.h"\n','#include "egg/core/eggColorFader.h"\n#include "port/lapiz.hpp"\n'),('void EGG::ColorFader::draw() {\n','void EGG::ColorFader::draw() { // PORT: solo lo usa el reinicio (d_reset.cpp), y siempre entero\n    if (mColor.a != 0) {\n        port::lapiz::pantalla(&mColor.r);\n    }\n}\n#if 0\n{\n'),('    GXPosition3f32(mStartX, mEndY, 0.0f);\n\n    // GXEnd();\n}\n','}\n#endif\n')],
 'src/d/lyt/d_screen_fader.cpp':[('#include "nw4r/ut/ut_algorithm.h"\n','#include "nw4r/ut/ut_algorithm.h"\n#include "port/lapiz.hpp"\n'),('void dScreenFader_c::draw() {\n','void dScreenFader_c::draw() { // PORT: dos bandas negras, una desde arriba y otra desde abajo\n    namespace lapiz = port::lapiz;\n    const lapiz::Lienzo &l = lapiz::kDelJuego;\n    static const u8 kNegro[4] = {0, 0, 0, 255};\n    lapiz::empieza();\n    lapiz::lienzo(l);\n    lapiz::sinMatriz();\n    lapiz::rectangulo(l.izquierda, l.derecha, l.arriba, l.arriba - mProgress, kNegro);\n    lapiz::rectangulo(l.izquierda, l.derecha, l.abajo + mProgress, l.abajo, kNegro);\n}\n#if 0\n{\n'),('bool dScreenFader_c::fadeIn() {\n','#endif\nbool dScreenFader_c::fadeIn() {\n')],
 'src/toBeSorted/d_d2d.cpp':[('#include "nw4r/lyt/lyt_layout.h"\n','#include "nw4r/lyt/lyt_layout.h"\n#include "port/lapiz.hpp"\n'),
  # cada pasada de lo plano empieza con el lienzo del juego
  ('    EGG::Screen screen;\n    screen.SetProjectionType(EGG::Frustum::PROJ_ORTHO);\n    screen.SetNearFar(0.0f, 500.0f);\n    if (dGfx_c::isTvMode4To3() && dGfx_c::GetInstance()->isLetterboxEnabled()) {\n        screen.Reset(\n            0.0f, dGfx_c::getEFBHeightDifferenceF(), dGfx_c::getCurrentScreenWidthF(),\n            dGfx_c::getHeightScaledF(), EGG::Frustum::CANVASMODE_0\n        );\n        screen.SetScale(nw4r::math::VEC3(\n            1.0f, dGfx_c::getCurrentScreenHeightF() / dGfx_c::getHeightScaledF(), 1.0f\n        ));\n    } else {\n        screen.SetCanvasMode(EGG::Frustum::CANVASMODE_0);\n        screen.SetScale(nw4r::math::VEC3(dGfx_c::getWidth4x3F() / dGfx_c::getCurrentScreenWidthF(), 1.0f, 1.0f));\n    }\n    screen.SetProjectionGX();\n','    port::lapiz::lienzo(port::lapiz::kDelJuego); // PORT: LytBase_c::draw no lo dice, y una pelicula o un layout de otro tamano deja el suyo\n'),('// PORT: GX\nvoid ColorRect_c::draw() {\n','void ColorRect_c::draw() { // PORT\n    port::lapiz::empieza();\n    port::lapiz::lienzo(port::lapiz::kDelJuego);\n    port::lapiz::sinMatriz();\n    port::lapiz::rectangulo(mLeft, mRight, mTop, mBottom, &mColor.r);\n}\n#if 0\n{\n'),('void ColorRect_c::entry() {\n','#endif\nvoid ColorRect_c::entry() {\n')],
 'src/d/d_dvd_drive_error.cpp':[('void dDvdDriveError_c::draw() {\n','void dDvdDriveError_c::draw() {} // PORT: aquí no hay disco que falle\n#if 0\n{\n'),('void dDvdDriveError_c::execute() {\n','#endif\nvoid dDvdDriveError_c::execute() {\n')],
 # la imagen parada del juego detrás de un menú: la saca y la enseña el motor
 'src/d/d_stage_mgr.cpp':[('#include "rvl/GX.h"\n','#include "rvl/GX.h"\n#include "port/lapiz.hpp"\n'),('            field_0x8898->capture(0, dGfx_c::getLetterboxAmount(), true, -1);\n','            port::lapiz::retrata(); // PORT\n')],
 'src/d/d_gfx.cpp':[('#include "toBeSorted/d_d3d.h"\n','#include "toBeSorted/d_d3d.h"\n#include "port/lapiz.hpp"\n'),('void dGfx_c::drawCapTexture(EGG::TextureBuffer *buf, nw4r::ut::Color *clr) {\n','void dGfx_c::drawCapTexture(EGG::TextureBuffer *buf, nw4r::ut::Color *clr) { // PORT\n    if (buf != nullptr) {\n        port::lapiz::retrato(&clr->r);\n    }\n}\n#if 0\n{\n'),('    GXPosition2u8(0, 1);\n\n    GXEnd();\n}','}\n#endif')],
 # a 5:3 las flechas de pasar página se meten 13 píxeles hacia el centro y pisan los paneles: se dejan donde a 16:9
 'src/d/lyt/d_lyt_common_arrow.cpp':[('    mType = state;\n','    mType = state;\n    mLytBase.getLayout()->GetRootPane()->SetScale(nw4r::math::VEC2(state == 0 ? 16.0f / 15.0f : 1.0f, 1.0f));\n')],
 'src/d/lyt/d_lyt_util_items.cpp':[('static u8 getLytItemIdForItem(','u8 getLytItemIdForItem(')], # también la pide el juego de los insectos
 'src/d/lyt/d_lyt_pause.cpp':[('        mpBgTexture->capture(0, dGfx_c::getLetterboxAmount(), true, -1);\n','        port::lapiz::retrata(); // PORT\n'),('#include "d/lyt/d_lyt_pause.h"\n','#include "d/lyt/d_lyt_pause.h"\n#include "port/lapiz.hpp"\n')],
 'src/d/lyt/d_lyt_pause_back.cpp':[('STATE_DEFINE(dLytPauseBack_c, None);\n','#include "port/lapiz.hpp"\n// PORT: la imagen parada del juego, justo del tamaño de la pantalla (5:3)\nstatic void ponRetrato(d2d::LytBase_c &lyt) {\n    GXTexObj foto;\n    port::lapiz::retrato(port::imagen::de(foto));\n    static const char *const kDonde[] = {"P_capture_00", "P_capture_01"};\n    for (const char *n : kDonde) {\n        nw4r::lyt::Picture *pic = lyt.findPicture(n);\n        pic->SetSize(nw4r::lyt::Size(760.0f, 456.0f));\n        pic->GetMaterial()->GetTexMapAry()->ReplaceImage(foto);\n    }\n}\n\nSTATE_DEFINE(dLytPauseBack_c, None);\n'),
  ('        GXTexObj texObj;\n        dStageMgr_c::GetInstance()->getField_0x8898()->getTexObj(&texObj);\n        mLyt.findPicture("P_capture_00")->GetMaterial()->GetTexMapAry()->ReplaceImage(texObj);\n        mLyt.findPicture("P_capture_01")->GetMaterial()->GetTexMapAry()->ReplaceImage(texObj);\n','        ponRetrato(mLyt);\n'),
  ('        GXTexObj texObj;\n        dLytPauseMgr_c::GetInstance()->getBgTexture()->getTexObj(&texObj);\n        mLyt.findPicture("P_capture_00")->GetMaterial()->GetTexMapAry()->ReplaceImage(texObj);\n        mLyt.findPicture("P_capture_01")->GetMaterial()->GetTexMapAry()->ReplaceImage(texObj);\n','        ponRetrato(mLyt);\n')],
 'src/d/d_hbm.cpp':[('bool Manage_c::Load() {','bool Manage_c::Load() {\n    return true; // el menu HOME es el de la consola'),('void Manage_c::DrawIcon() {\n','void Manage_c::DrawIcon() {} // PORT: ni su aviso\n#if 0\n{\n'),('void Manage_c::InitDataInfo() {','#endif\nvoid Manage_c::InitDataInfo() {')],
 # enlaces de lista que el juego da con un número fijo: GCC pone la tabla virtual delante y el número cambia (nodos.py los comprueba)
 'src/m/m3d/m_shadow.cpp':[('List_Init(&mList, 0)','List_Init(&mList, 4)')],
 'include/m/m3d/m_shadow.h':[('List_Init(&mList, 0)','List_Init(&mList, 4)')],
 'src/m/m3d/m_bline.cpp':[('List_Init(&mLines, 0)','List_Init(&mLines, 4)')],
 'include/d/d_light_env.h':[('TList<ActorLighting, 0>','TList<ActorLighting, 4>')],
 'include/d/a/d_a_base.h':[('TList<SoundInfo, 12>','TList<SoundInfo, 16>')],
 'include/nw4r/snd/snd_DisposeCallbackManager.h':[('LinkList<DisposeCallback, 0x00>','LinkList<DisposeCallback, 0x04>')],
 'include/nw4r/snd/snd_SoundThread.h':[('LinkList<SoundFrameCallback, 0x00>','LinkList<SoundFrameCallback, 0x04>'),('LinkList<PlayerCallback, 0x00>','LinkList<PlayerCallback, 0x04>')],
 # con constructor de copia propio, GCC lo pasa por '...' como puntero, igual que CodeWarrior: sprintf("%s", str)
 'include/sized_string.h':[('    char mChars[Size];\n','    SizedString(const SizedString &o) { memcpy(mChars, o.mChars, Size); }\n    char mChars[Size];\n')],
 'include/common.h':[('#define AT_ADDRESS(xyz)\n','#define AT_ADDRESS(xyz) __attribute__((weak)) /* registros de la Wii: una sola copia */\n')],
 'include/nw4r/snd/snd_global.h':[('for (decltype((list_).GetBeginIter()) (it_) =','for (__typeof__((list_).GetBeginIter()) it_ =')],
 'src/nw4r/math/math_geometry.cpp':[('DECOMP_FORCELITERAL(math_geometry_cpp, 0.5f, 0.0f);','')],
 # el mando no tiene altavoz: lo que sonaría en él suena en la consola o, si es una copia, no suena
 # el azar de los sonidos empieza con el reloj; en una prueba, siempre igual, como en el original (referencia/recorrido.cpp)
 # las dos telas que empiezan con una forma escrita en el código de su módulo: se lee del disco del usuario (datos/telas.py)
 'src/REL/d/a/obj/d_a_obj_sail.cpp':[('bool dAcOSail_c::createHeap() {\n','extern "C" void swTelas(void *, unsigned, unsigned);\nbool dAcOSail_c::createHeap() {\n    swTelas(sRestVertices, 0, VTX_NUM * 3);\n')],
 'src/REL/d/a/obj/d_a_obj_flag.cpp':[('bool dAcOFlag_c::createHeap() {\n','extern "C" void swTelas(void *, unsigned, unsigned);\nbool dAcOFlag_c::createHeap() {\n    swTelas(sSailAgoPositions, 216, SAIL_VTX_NUM * 3), swTelas(sSailAgoVelocities, 216 + SAIL_VTX_NUM * 3, SAIL_VTX_NUM * 3);\n')],
 'src/d/snd/d_snd_rng.cpp':[('#include "rvl/OS/OSTime.h"\n','#include "rvl/OS/OSTime.h"\nextern "C" bool swHayPrueba();\n'),('u32 tick = OSGetTick();','u32 tick = swHayPrueba() ? 100 : OSGetTick();')],
 'src/egg/audio/eggAudioRmtSpeakerMgr.cpp':[('sAudioRmtSpeakerWpadVolume = 0x58;','sAudioRmtSpeakerWpadVolume = 0;')],
 # quien pide un archivo entre que la cola se ve vacía y el hilo se duerme no lo despertaría
 'src/m/m_dvd.cpp':[('void mDvd_param_c::waitForKick() {\n    OSSleepThread(&mThreadQueue1);\n','void mDvd_param_c::waitForKick() {\n    const BOOL s = OSDisableInterrupts();\n    if (!mFirstRequest) OSSleepThread(&mThreadQueue1);\n    OSRestoreInterrupts(s);\n')],
 'src/egg/core/eggAsyncDisplay.cpp':[('extern "C" static EGG','static EGG')],
 # con 64 MB o mas en MEM2 el juego cree estar en una consola de desarrollo y aparta 64 MB para depurar
 'src/egg/core/eggSystem.cpp':[('#define RETAIL_MEM2_SIZE MB_TO_BYTES(64)','#define RETAIL_MEM2_SIZE MB_TO_BYTES(1024)')],
 'src/d/d_main.cpp':[('void main(int argc','extern "C" void sw_main(int argc')],
 'src/d/col/bg/d_bg_s_spl_grp_chk.cpp':[('d\\col\\bg\\d_bg','d/col/bg/d_bg')],
 'src/d/d_player_mdl.cpp':[('allocFrmHeap(&mSwordAllocator, 0xE000, "LinkSword");','allocFrmHeap(&mSwordAllocator, 0x1E400, "LinkSword"); // convertidos ocupan mas'),('allocFrmHeap(&mShieldAllocator, 0x1C100, "LinkShield");','allocFrmHeap(&mShieldAllocator, 0x41000, "LinkShield");'),],
 # una textura que es la pantalla copiada por la PICA (render::copyPicture)
 'include/egg/gfx/eggCpuTexture.h':[('        NEEDS_BUFFER_FREE = 0x4,\n','        NEEDS_BUFFER_FREE = 0x4,\n        PANTALLA = 0x40,\n')],
 'src/REL/d/a/obj/d_a_obj_vacu_dust.cpp':[('#include "d/a/obj/d_a_obj_vacu_dust.h"', '#include "d/a/obj/d_a_obj_vacu_dust.h"\n#include "port/imagen.hpp"\n#include "port/texels.hpp"'), ('    const u8 *initialMask = static_cast<u8 *>(mpInitialMask->getBuffer());', '    const u8 *initialMask = static_cast<u8 *>(mpInitialMask->getBuffer());\n    const bool nativeMask = port::imagen::es(*texObj);\n    const auto *grid = nativeMask ? texels::small(port::imagen::de(*texObj)) : nullptr;\n    if (nativeMask && (!grid || grid->widthLog2 != 4 || grid->heightLog2 != 4)) {\n        OSReport("Mascara de polvo no compatible en F016r\\n");\n        return false;\n    }\n    if (!initialMask) return false;'), ('            setDust(x, z, x % 2 == 0 ? (initialMask[offset] >> 4) & 0xF : initialMask[offset] & 0xF);', '            // El origen PICA tiene el eje vertical invertido y los texeles en orden Morton.\n            if (grid) setDust(x, z, (int(grid->value[z * GRID_SIZE + x][1]) + 128) >> 4);\n            else setDust(x, z, x % 2 == 0 ? (initialMask[offset] >> 4) & 0xF : initialMask[offset] & 0xF);')],
 'src/egg/gfx/eggCpuTexture.cpp':[('dataPtr = (char *)GXGetTexObjData(pObj) - 0x80000000;', 'dataPtr = port::imagen::es(*pObj) ? const_cast<void *>(port::imagen::pixeles(port::imagen::de(*pObj))) : GXGetTexObjData(pObj);'),('#include "rvl/OS/OSCache.h"\n','#include "rvl/OS/OSCache.h"\n#include "port/imagen.hpp"\n'),
  ('void CpuTexture::getTexObj(GXTexObj *pObj) const {\n','void CpuTexture::getTexObj(GXTexObj *pObj) const {\n    if (mFlags & PANTALLA) {\n        port::imagen::cuadro(port::imagen::de(*pObj), render::Copy::Sharp, mWidth, mHeight);\n        return;\n    }\n')],
 'src/d/a/d_a_player.cpp':[('allocFrmHeap(&mAllocator_0x15AC, 0x1D000, "LinkItem");','allocFrmHeap(&mAllocator_0x15AC, 0x33000, "LinkItem"); // convertidos ocupan mas'),
  ('void dAcPy_c::fn_801E3C80(mAng &angle, f32 &length, mAng onLimit, mAng offLimit) {\n','extern "C" void swRueda(); // sistema/manos.cpp: hay una rueda de objetos abierta y se elige inclinando el mando\nvoid dAcPy_c::fn_801E3C80(mAng &angle, f32 &length, mAng onLimit, mAng offLimit) {\n    swRueda();\n')],
 # el menú HOME de la Wii no está: lo que reservaba (1,4 MB) es para las pantallas, que en el formato de la PICA ocupan algo más
 'include/rvl/HBM/HBM.h':[('#define HBM_MEM_SIZE 0x80000','#define HBM_MEM_SIZE 0x20'),('#define HBM_SOUND_MEM_SIZE 0x18700','#define HBM_SOUND_MEM_SIZE 0x20')],
 'src/d/d_sys.cpp':[('void dSystem::fixHeaps() {','void dSystem::fixHeaps() {\n    return; // direcciones de la Wii'),('createLayoutResHeap(0x4e7000,','createLayoutResHeap(0x647000,'),('createHBMHeap(0x180000,','createHBMHeap(0x20000,'),
  ('createWorkExHeap(0x480000,','createWorkExHeap(0x5E0000,'),('createLayoutExHeap(0xc8000,','createLayoutExHeap(0x108000,'), # las imágenes de las partículas comunes viven aquí y convertidas ocupan 330 KB más
   ('dHeap::createWork2Heap(0xb08000, heapMem2);','dHeap::createWork2Heap(0x1108000, heapMem2); // los modelos y las imagenes de la PICA ocupan algo mas'),('mHeap::createArchiveHeap(0xb85000, heapMem2);','mHeap::createArchiveHeap(0xf45000, heapMem2);'),('dHeap::createWork1Heap(0x4c8000, heapMem1);','dHeap::createWork1Heap(0x528000, heapMem1);'),
  # el recorrido de pruebas y la terminal: fotos, cambio de escena (sistema/recorrido.cpp)
  ('void dSys_c::execute() {\n    beginFrame();\n','extern "C" { void swPasoNuevo(); void swDibujado(); void swCreaEscena(); }\nvoid dSys_c::execute() {\n    beginFrame();\n    swPasoNuevo();\n'),
  ('    endRender();\n\n    dState::fn_80062EB0();','    endRender();\n    swDibujado();\n\n    dState::fn_80062EB0();'),('                dScene_c::staticExecute();','                swCreaEscena();')],
 'src/c/c_rand.cpp':[('static Random_c s_rnd(100);','static Random_c s_rnd(100);\nextern "C" u32 swAzar() { return s_rnd.mSeed; } // sistema/recorrido.cpp'),
  ('#include "common.h"\n','#include "common.h"\n#include "port/huella.hpp"\n'),('f32 Random_c::rnd() {\n','f32 Random_c::rnd() {\n    SW_AZAR();\n'),
  *((f'{_q} {{\n',f'__attribute__((flatten)) {_q} {{\n') for _q in ('f32 rnd()','int rndInt(int max)','f32 rndF(f32 max)','f32 rndFX(f32 amp)'))],
 # lo que pide cada actor, para compararlo con el original (port/huella.hpp)
 'src/s/s_StateMethod.cpp':[('#include "common.h"\n','#include "common.h"\n#include "port/huella.hpp"\n'),('    if (!newID.isNull()) {\n        mpNewStateID = &newID;\n','    if (!newID.isNull()) {\n        if (swHuellaSi) port::huella(port::ESTADO, port::resumen(newID.name()));\n        mpNewStateID = &newID;\n')],
 'src/f/f_base.cpp':[('    MAIN_STATE_e state;\n\n    // Pre Function to setup\n','    MAIN_STATE_e state;\n    const unsigned era = swHuellaDe; // quién está en marcha\n    swHuellaDe = mProfileName & 1023;\n\n    // Pre Function to setup\n'),
  ('    (this->*postFunc)(state);\n','    (this->*postFunc)(state);\n    swHuellaDe = era;\n'),('fBase_c::fBase_c()','#include "port/huella.hpp"\nextern "C" void swSinCrear(int perfil, const char *porque); // sistema/recorrido.cpp: el juego los quita sin decir nada\nfBase_c::fBase_c()'),
  ('    } else if (state == ERROR) {\n        deleteRequest();','    } else if (state == ERROR) {\n        swSinCrear(mProfileName, "no se puede crear");\n        deleteRequest();'),
  ('    if ((*fProfile::sProfileList)[profile_name] == nullptr) {\n','    if ((*fProfile::sProfileList)[profile_name] == nullptr) {\n        swSinCrear(profile_name, "no tiene perfil");\n')],
 'src/d/d_scene.cpp':[('static u16 RootActorID','u16 RootActorID'),('static bool gameStateIsActive','bool gameStateIsActive')],
 'src/d/d_stage.cpp':[('int dStage_c::execute() {\n','extern "C" void swPasoEscena();\nint dStage_c::execute() {\n    swPasoEscena();\n')],
 # El suelo del pasado, antes que las cosas del pasado: entre medias se pinta el borde de la zona de tiempo (time_area_mgr.cpp)
 'src/REL/d/a/obj/d_a_obj_bg.cpp':[('{0x1C, 0x09, 0x0E}','{0x1C, 0x09, 0x0D}')],
 'src/REL/d/a/obj/d_a_obj_door_boss.cpp':[('setPriorityDraw(0xE, 0)','setPriorityDraw(0xF, 0)')],
 'src/d/tg/d_t_vr_box.cpp':[('private:\n    /* 0x0FC */','public:\n    /* 0x0FC */'),('mMdl.setPriorityDraw(4, 0);','mMdl.setPriorityDraw(3, 0); // antes de que las zonas de tiempo partan la escena (time_area_mgr.cpp)'),('int dTagVrbox_c::doDelete() {', # the sky as when the console starts: a test's pictures do not depend on the scene before
  'unsigned swCieloEdad; // d_t_weather.cpp\nextern "C" void swCieloDeCero() { ++swCieloEdad; sRotation0 = sRotation1 = 0.f; for (fBase_c *v = 0; (v = fManager_c::searchBaseByProfName(fProfile::VRBOX_TAG, v)) != 0;) { dTagVrbox_c *c = static_cast<dTagVrbox_c *>(v); if (c->mpAnm) c->mpAnm->setFrame(0.f, 0); } }\n\nint dTagVrbox_c::doDelete() {'),('#include "f/f_profile.h"\n','#include "f/f_manager.h"\n#include "f/f_profile.h"\n')],
 'src/d/tg/d_t_weather.cpp':[('static f32 sStarRot;','static f32 sStarRot;\n    { extern unsigned swCieloEdad; static unsigned edad; if (edad != swCieloEdad) edad = swCieloEdad, sStarRot = 0.0f; } // the same: stars, moon and clouds'),
  ('static f32 sPrevAngle;','static f32 sPrevAngle;\n    { extern unsigned swCieloEdad; static unsigned edad; if (edad != swCieloEdad) edad = swCieloEdad, sRot = 0, sPrevAngle = 0.0f; }')],
 'src/d/d_sc_title.cpp':[('void dScTitle_c::loadTitleScreen(u32 params) {\n','extern "C" bool swSinTitulo();\nvoid dScTitle_c::loadTitleScreen(u32 params) {\n    if (swSinTitulo()) return;\n')],
 # nombres repetidos en modulos distintos: en la Wii cada uno vive en el suyo; aqui, en un solo programa, el enlazador se quedaba con el primero (choques.py los busca)
 'include/d/a/obj/d_a_obj_into_hole.h':[('dAcArrow_c','dAcIntoHole_c')],
 'src/REL/d/a/obj/d_a_obj_into_hole.cpp':[('dAcArrow_c','dAcIntoHole_c')],
 # En la Wii `door` comparte registro con `parent`; aqui valdria 0 y la puerta sellada no se creaba.
 'src/REL/d/a/obj/d_a_obj_F400_gate_seal.cpp':[('mDoor.link(door);','mDoor.link(parent);')],
 'src/REL/d/a/npc/d_a_npc_mole_normal2.cpp':[('NPC_MOLE_NML_CLASS','dAcNpcMoleNormal2_c'),('#include "d/a/npc/d_a_npc_mole_normal.inc"','#define NPC_MOLE_NML_CLASS dAcNpcMoleNormal2_c\n#include "d/a/npc/d_a_npc_mole_normal.inc"')],
 'include/d/a/b/d_a_b_bigboss2.h':[('hitPartToToe','hitPartToToeB')],
 'src/REL/d/a/b/d_a_b_bigboss2.cpp':[('hitPartToToe','hitPartToToeB'),('getStompRumble','getStompRumbleB')],
 **{f:[('\n%s sHio;'%c,'\nstatic %s sHio;'%c)] for f,c in (('src/d/lyt/d_lyt_control_game.cpp','dLytControlGame_HIO_c'),('src/d/lyt/d_lyt_map.cpp','dLytMap_HIO_c'),('src/d/lyt/msg_window/d_lyt_msg_window.cpp','dLytMsgWindow_HIO_c'),('src/toBeSorted/attention.cpp','dAttention_HIO_c'))},
 'src/toBeSorted/d_camera_game.cpp':[('u32 otherId = *(u32 *)sStyles[i].id;','u32 otherId = __builtin_bswap32(*(u32 *)sStyles[i].id); // PORT: cuatro letras leidas de golpe')],
 'src/d/d_zev.cpp':[('split2.right == candidate->mSomeStr','split2.right == (const char *)candidate->mSomeStr'),('split1.right == ret->mSomeStr','split1.right == (const char *)ret->mSomeStr'),
  # los nombres «@player», «@starter»… se comparan leyendo cuatro letras de golpe: en la 3DS el numero sale al reves y ningun evento encontraba a Link
  ('    const int &value() const {\n        return *(int *)buf;','    int value() const {\n        return (int)__builtin_bswap32(*(const u32 *)buf);'),
  # el fichero de eventos de reserva va dentro del programa: se pasa al orden de la 3DS al arrancar, como hace datos/otros.py con los del disco
  ('    Hack() {\n','''    static void m(u8 *p, int n) { u16 *q = (u16 *)p; while (n--) { *q = __builtin_bswap16(*q); q++; } }
    static void w(u8 *p, int n) { u32 *q = (u32 *)p; while (n--) { *q = __builtin_bswap32(*q); q++; } }
    Hack() {
        ZevHeader *h = (ZevHeader *)DEFAULT_ZEV_DAT;
        m(DEFAULT_ZEV_DAT + 2, 5), m(DEFAULT_ZEV_DAT + 14, 3);
        u8 *p = DEFAULT_ZEV_DAT + 0x14;
        for (int i = h->numScene + h->numActor; i > 0; i--, p += 0x28) m(p + 0x20, 1), m(p + 0x24, 2);
        for (int i = h->numCuts; i > 0; i--, p += 0x1C) m(p + 0x10, 3), m(p + 0x18, 2);
        for (int i = h->numCutData; i > 0; i--, p += 12) w(p, 1), m(p + 4, 4);
        for (int i = h->numData; i > 0; i--, p += 12) w(p, 1), m(p + 6, 3);
        w(p, h->numInt + h->numFloat);
''')],
 'src/egg/prim/eggAssert.cpp':[('va_copy(args, list)','__builtin_va_copy(args, list)'),('DirectPrint_printfsub(2, 0xe, msg, args)','DirectPrint_printfsub(2, 0xe, msg, &args)')],
 'src/REL/d/d_profile.cpp':[('extern "C" void ModuleProlog','extern "C" void sw_perfiles'),('sProfileList = &profileList','sProfileList = (const fProfile::fBaseProfile_c *(*)[fProfile::PROFILE_MAX])&profileList'),('extern "C" void ModuleEpilog','extern "C" void sw_sinPerfiles')],
 'include/JSystem/JGadget/search.h':[('struct TExpandStride_<s32> {','struct TExpandStride_<int> {\n    static int get(int n) { return n << 3; }\n};\n\ntemplate <>\nstruct TExpandStride_<s32> {')],
 # vértices que un actor copia para moverlos: el conversor solo los deja en los modelos de SUELTOS (datos/brres.py); en los demás la ficha acaba
 # donde empezarían. Si un actor pide uno de esos se le da el sitio del original, a cero, para que no escriba fuera, y el registro dice cuál es
 'src/nw4r/g3d/g3d_scnmdl.cpp':[('#include "nw4r/g3d.h" // IWYU pragma: export\n','#include "nw4r/g3d.h" // IWYU pragma: export\n#include <cstring>\n'
   '''
namespace {
using namespace nw4r::g3d;
u32 faltan(const ResVtxPosData &r) { return r.size == u32(r.toVtxPosArray) ? r.numPos * r.stride : 0; }
u32 faltan(const ResVtxNrmData &r) { return r.size == u32(r.toVtxNrmArray) ? r.numNrm * r.stride : 0; }
u32 faltan(const ResVtxClrData &r) { return r.size == u32(r.toVtxClrArray) ? r.numClr * r.stride : 0; }
template <class R> u32 bytesDe(const R &r) { return r.GetSize() + faltan(r.ref()); }
template <class R> void copia(const R &r, void *a, const ResMdl &modelo) {
    r.CopyTo(a);
    const u32 n = faltan(r.ref());
    if (n == 0) return;
    std::memset(static_cast<u8 *>(a) + r.GetSize(), 0, n);
    OSReport("VERTICES: un actor mueve los de %s, que no esta en SUELTOS (datos/brres.py)\\n", modelo.GetName());
}
} // namespace
'''),
  ('align32(pos.GetSize())','align32(bytesDe(pos))'),('pos.CopyTo(replacement.vtxPosTable[i]);','copia(pos, replacement.vtxPosTable[i], mdl);'),
  ('align32(nrm.GetSize())','align32(bytesDe(nrm))'),('nrm.CopyTo(replacement.vtxNrmTable[i]);','copia(nrm, replacement.vtxNrmTable[i], mdl);'),
  ('align32(clr.GetSize())','align32(bytesDe(clr))'),('clr.CopyTo(replacement.vtxClrTable[i]);','copia(clr, replacement.vtxClrTable[i], mdl);')],
 'src/nw4r/g3d/res/g3d_resnode.cpp':[('static_cast<math::VEC3 &>(r.scale)','math::VEC3(r.scale)')],
 'src/nw4r/g3d/res/g3d_resanmchr.cpp':[('const TTraits::TFrame quantized','const typename TTraits::TFrame quantized')],
 'src/nw4r/db/db_directPrint.cpp':[('vsnprintf(string, 0x100, format, args)','vsnprintf(string, 0x100, format, *args)')],
 'src/nw4r/ut/ut_TextWriterBase.cpp':[('_va_list_struct args','va_list args'),('&args)','args)'),('args[0]','args')],
 'include/nw4r/ut/ut_CharStrmReader.h':[('static_cast<const T *>(mCharStrm) += offset','mCharStrm = static_cast<const T *>(mCharStrm) + offset')],
 'include/nw4r/snd/snd_McsSoundArchive.h':[('"SoundArchive.h"','"nw4r/snd/snd_SoundArchive.h"')],
 'include/nw4r/snd/snd_MidiSeqTrack.h':[('"SeqTrack.h"','"nw4r/snd/snd_SeqTrack.h"')],
 'include/nw4r/snd/snd_MidiSeqTrackAllocator.h':[('"SeqTrackAllocator.h"','"nw4r/snd/snd_SeqTrackAllocator.h"')],
 'src/nw4r/snd/snd_SoundSystem.cpp':[('#define BUILDSTAMP_CW_MAJOR_REV\t\tSTR(__CWCC__)','#define BUILDSTAMP_CW_MAJOR_REV "0"'),('#define BUILDSTAMP_CW_MINOR_REV\t\tSTR(__CWBUILD__)','#define BUILDSTAMP_CW_MINOR_REV "0"')],
 # Los números de los archivos ya vienen girados; en un color, el rojo sigue siendo el primer byte
 'include/nw4r/ut/ut_Color.h':[('ToU32ref() = color;','ToU32ref() = __builtin_bswap32(color);'),('*this = *reinterpret_cast<const u32 *>(&c);','ToU32ref() = *reinterpret_cast<const u32 *>(&c);'),('ToU32() const {\n        return ToU32ref();','ToU32() const {\n        return __builtin_bswap32(ToU32ref());'),('operator u32() const {\n        return ToU32ref();','operator u32() const {\n        return __builtin_bswap32(ToU32ref());')],
 'include/nw4r/g3d/platform/g3d_gpu.h':[('LoadXFCmd(GX_XF_REG_AMBIENT0 + (chan & 1), *reinterpret_cast<u32 *>(&color));','LoadXFCmd(GX_XF_REG_AMBIENT0 + (chan & 1), __builtin_bswap32(*reinterpret_cast<u32 *>(&color)));'),('LoadXFCmd(GX_XF_REG_MATERIAL0 + (chan & 1), *reinterpret_cast<u32 *>(&color));','LoadXFCmd(GX_XF_REG_MATERIAL0 + (chan & 1), __builtin_bswap32(*reinterpret_cast<u32 *>(&color)));')],
 'include/nw4r/g3d/res/g3d_resanmchr.h':[('            u8 frame; // at 0x0\n            u8 vs[3]; // at 0x1\n','            u8 vs[3];\n            u8 frame;\n')],
 'src/d/d_light_env.cpp':[('mColor(*(u32 *)&start.field_0x1BC.field_0x19), mColor(*(u32 *)&end.field_0x1BC.field_0x19)','mColor(__builtin_bswap32(*(u32 *)&start.field_0x1BC.field_0x19)), mColor(__builtin_bswap32(*(u32 *)&end.field_0x1BC.field_0x19))'),
  # la Wii devolvía una referencia a un color de la pila; GCC la convierte en nula
  ('        return mColor(0, 0, 0, 0);\n','        static const mColor nada(0, 0, 0, 0);\n        return nada;\n'),
  # cientos de chispas contra veinte zonas en cada imagen: la raíz, solo si puede estar dentro
  ('            if (pos->distance(field_0x371C[i].mPos) <= field_0x371C[i].mRadius) {\n                ret = true;','            const f32 r = field_0x371C[i].mRadius;\n            if (pos->squareDistance(field_0x371C[i].mPos) <= r * r * 1.001f + 1.0f && pos->distance(field_0x371C[i].mPos) <= r) {\n                ret = true;')],
 # la memoria caché reservada de la Wii no existe aquí: sin activarla el juego usa por sí mismo la memoria normal
 'src/nw4r/ut/ut_LockedCache.cpp':[('            mIsEnabled = true;','            mIsEnabled = false;')],
 # esferas de luz de los personajes: las hace el procesador (include/luces_cpu.inc), sin pintar ni copiar imágenes
 'src/egg/gfx/eggLightTexture.cpp':[('} // namespace\nnamespace EGG {\n\nvoid LightTexture::initialize','} // namespace\n#include "luces_cpu.inc"\nnamespace EGG {\n\nvoid LightTexture::initialize'),
  ('DrawGX::BLACK, DrawGX::WHITE, true, true);\n','DrawGX::BLACK, DrawGX::WHITE, true, true);\n        sLeidos[i] = false, sVersion[i]++;\n'),('    pTex->flush();\n','    pTex->flush();\n    sLeidos[index] = false, sVersion[index]++;\n'),
  ('void LightTexture::fn_804AC0E0(int i,','#if 0\nvoid LightTexture::fn_804AC0E0(int i,'),('void LightTexture::beginDebugDraw() {','#endif\nvoid LightTexture::beginDebugDraw() {')],
 'src/egg/gfx/eggLightTextureMgr.cpp':[('    StateGX::resetGXCache();\n    if ((mFlags & 0x40) != 0) {','    field_0x10 |= mask1;\n    for (int i = 0; i < mTextureCount; i++) mpTextures[i]->fn_804AC0E0(i, DrawGX::BLACK, false);\n    for (int i = 0; i < mTextureCount; i++) mpTextures[i]->draw(i);\n    return;\n    StateGX::resetGXCache();\n    if ((mFlags & 0x40) != 0) {')],
 # funciones que en la Wii acaban sin devolver nada: con GCC la ejecución seguiría en la función de al lado
 'src/d/a/d_a_item.cpp':[('    mCyl.SetTgSrcField_0x0C(8);\n}','    mCyl.SetTgSrcField_0x0C(8);\n    return true;\n}'),('bool dAcItem_c::fn_80255C40() {\n    mCyl.OnTgType(0x80);\n','bool dAcItem_c::fn_80255C40() {\n    mCyl.OnTgType(0x80);\n    return true;\n')],
 'src/REL/d/a/obj/d_a_obj_sw_sword_beam.cpp':[('    mAnmTexSrt.create(mdl, anmTexSrt, &mAllocator, nullptr, 1);\n}','    return mAnmTexSrt.create(mdl, anmTexSrt, &mAllocator, nullptr, 1);\n}')],
 'src/REL/d/a/obj/d_a_obj_grave.cpp':[('->fn_580_480(link, label);\n','->fn_580_480(link, label);\n    return grave;\n')],
 # la 3DS no tiene direcciones físicas aparte: lo que apunta el sonido es la dirección de siempre
 'include/rvl/OS/OSAddress.h':[('((void*)((u32)(paddr) + 0x80000000))','((void*)(u32)(paddr))'),('return (char *)ofs - 0x80000000;','return (void *)ofs;')],
 'src/REL/d/a/b/d_a_b_bigboss.cpp':[('                f32 rate = sConst119;','                f32 rate; rate = sConst119;')],
 # un ángulo que sale de un número con decimales y negativo: la Wii da la vuelta al guardarlo en 16 bits sin signo y la consola lo dejaría en 0
 'src/JSystem/JParticle/JPAParticle.cpp':[('mRotateAngle = esp->getRotateInitAngle() + esp->getRotateRndmAngle() * emtr->get_r_zh();','mRotateAngle = (s32)(esp->getRotateInitAngle() + esp->getRotateRndmAngle() * emtr->get_r_zh());')],
 'src/REL/d/a/e/d_a_e_eye.cpp':[('mFlashCounter = cM::rndFX(32768.f);','mFlashCounter = (s32)cM::rndFX(32768.f);')],
 'src/REL/d/a/e/d_a_e_geko.cpp':[('mBobCounter = cM::rndFX(10000.f);','mBobCounter = (s32)cM::rndFX(10000.f);'),('mRedCounter = cM::rndFX(10000.f);','mRedCounter = (s32)cM::rndFX(10000.f);')],
 'src/REL/d/a/e/d_a_e_hidokari.cpp':[('            s32 _t176 = mRotation.y - angle;','            s32 _t176; _t176 = mRotation.y - angle;')],
 'src/REL/d/a/obj/d_a_obj_propeller_lift.cpp':[('fabs(mPropellerSpeed)','fabs(double(s16(mPropellerSpeed)))')],
 'src/nw4r/g3d/g3d_workmem.cpp':[('static_cast<math::','reinterpret_cast<math::')],
}
# dos ramas que añaden el mismo archivo dejan dos entradas y Python se queda con la última sin avisar
for _d in ast.walk(ast.parse(pathlib.Path(__file__).read_text())):
    if isinstance(_d,ast.Dict) and (_r:=[k.value for i,k in enumerate(_d.keys) if isinstance(k,ast.Constant) and k.value in [q.value for q in _d.keys[:i] if isinstance(q,ast.Constant)]]): sys.exit(f'gekko.py: PARCHES repite {_r}: júntalos')

for _m in 'a_btn cross_btn dowsing nun_stk nunchaku_bg plus_btn z_btn'.split(): # el juego escribe 13 letras en un hueco de 11: en la Wii cae en relleno, aqui pisaba lo de al lado
    PARCHES.setdefault(f'src/d/lyt/meter/d_lyt_meter_{_m}.cpp',[]).append(('    char buf[11];','    char buf[24];'))
# Sonido: el juego lleva sus voces cada 6 ms (kVeces de ax.cpp), no cada 3, y en el tercer nucleo: con sesenta voces no dejaba andar al juego
for _f,_l in {'snd_SoundArchivePlayer.cpp':[('#include "common.h"\n','#include "common.h"\n#include "port/huella.hpp"\n'),('\tNW4RAssertPointerNonnull_Line(1108, handle);\n','\tNW4RAssertPointerNonnull_Line(1108, handle);\n\tport::huella(port::SONIDO, soundId);\n')],
              'snd_SeqPlayer.cpp':[('UpdateTick(3);','UpdateTick(6);')],'snd_Channel.cpp':[('UpdateSweep(3);','UpdateSweep(6);'),('mLfo.Update(3);','mLfo.Update(6);'),('mEnvelope.Update(3);','mEnvelope.Update(6);')],
              'snd_SeqTrack.cpp':[('(fadeTimes + 2) / 3','(fadeTimes + 5) / 6')],'snd_AxManager.cpp':[('(frame + 2) / 3','(frame + 5) / 6'),('(frames + 2) / 3','(frames + 5) / 6'),('SetTarget(0.0f, 3)','SetTarget(0.0f, 2)')],
              'snd_SoundThread.cpp':[('bool SoundThread::Create(s32 priority','extern "C" void swNucleo(OSThread *, int);\nbool SoundThread::Create(s32 priority'),('\tif (result)\n\t\tOSResumeThread(&mThread);','\tif (result) {\n\t\tswNucleo(&mThread, 2);\n\t\tOSResumeThread(&mThread);\n\t}')]}.items():
    PARCHES.setdefault('src/nw4r/snd/'+_f,[]).extend(_l)
# Dos números al azar unidos por un operador, en el orden del original (los que son argumentos los cambia solos al_reves)
PARCHES['src/d/a/d_a_player.cpp']+=[(f'f32 add = 1000.0f + cM::rndF(500.0f) + power * ({_a}.0f + cM::rndF({_b}.0f));',f'f32 add = power * ({_a}.0f + cM::rndF({_b}.0f)); add = 1000.0f + cM::rndF(500.0f) + add;') for _a,_b in ((5000,1500),(3000,1000))]
PARCHES.setdefault('src/REL/d/a/obj/d_a_obj_bb_bridge.cpp',[]).append(('900.f * cM::rndInt(5) - 1500.f + cM::rndFX(300.f), 0.f,','({ const f32 x = cM::rndFX(300.f); 900.f * cM::rndInt(5) - 1500.f + x; }), 0.f,'))
# Dibujos hechos de nuevo con render:: (P6): la función entera se cambia por nativo/include/port/dibujos/<nombre>.inc, o se quita ('')
# Una misma instancia usa varios buffers de vista. Su dirección identifica
# el esqueleto entre los pasos, tanto en opacos como en translúcidos.
for _mdl in ('g3d_scnmdl', 'g3d_scnmdlsmpl'):
    PARCHES.setdefault(f'src/nw4r/g3d/{_mdl}.cpp', []).extend([
        ('#include "nw4r/g3d.h" // IWYU pragma: export', '#include "nw4r/g3d.h" // IWYU pragma: export\n#include "port/instancia.hpp"'),
        ('    DrawResMdlDirectly(', '    port::dibujo::Instancia instancia(this, GetViewPosMtxArray());\n    DrawResMdlDirectly('),
    ])

# Al entrar en un evento ajeno, la rutina de reposo de Fay también se
# ejecuta. Solo cambia de interlocutor en su propio corte o si la invocan.
PARCHES.setdefault('src/toBeSorted/d_a_npc_ken_talk.cpp', []).append((
    '            EventManager::setEventSpeaker(this);\n            if (cM::isZero(mScale.getSquareMag())) {',
    '            if (field_0xC34 || mEventRelated.getCutIndex() >= 0) EventManager::setEventSpeaker(this);\n            if (cM::isZero(mScale.getSquareMag())) {'))

CUERPOS={
 'src/nw4r/g3d/g3d_camera.cpp':{'void Camera::Project(math::VEC3 *pSrcPos, const math::VEC3 &worldPos) const':'g3d_camera_project'},
 # el suelo bajo una sombra: cada hoja del árbol, una vez
 'src/d/col/bg/d_bg_w_kcol.cpp':{'void dBgWKCol::ShdwDraw(cBgS_ShdwDraw *pShdw)':'d_bg_w_kcol_sombra'},
 # el suelo de la pantalla del mapa (port/mapa.hpp)
 'src/d/d_stage.cpp':{'bool MapRelated::createTexture()':'d_stage_mapa',**dict.fromkeys(('void MapRelated::removeTexture()','void MapRelated::preDrawStage()','bool MapRelated::fn_801B5970(GXTexObj *tex) const','void MapRelated::drawMap(mMtx_c *mtx, int param)','static inline void setupMapView(f32 width, f32 height, Mtx44 projection)'),'')},
 'src/d/col/bg/d_bg_s.cpp':{'void dBgS::SetupMapGX(mMtx_c *pMtx)':'d_bg_s_mapa',**dict.fromkeys(('static inline void setMapShadeColor(GXColor &color, u8 alpha)','bool dBgS::SetupMapMaterial(int matIdx, bool bColor, s32 roomId)','void dBgS::SetupScrollGX()','bool dBgS::SetupScrollMaterial(int matIdx, s32 roomId, bool bColor)','bool dBgS::ConfigureMapTexture(EGG::Heap *pHeap)'),'')},
 'src/REL/d/t/d_t_mist.cpp':{'void dMistProc_c::drawXlu()':'d_t_mist'},
 'src/REL/d/t/d_t_spore.cpp':{'void dSporeProc_c::drawXlu()':'d_t_spore'},
 'src/REL/d/t/d_t_sparks2.cpp':{'void dSparks2Hinoko_c::drawXlu()':'d_t_sparks2','void dSparks2Moya_c::drawXlu()':'d_t_sparks2_moya'},
 'src/d/tg/d_t_truck_rails.cpp':{'void dTruckRailProc_c::drawOpa()':'d_t_truck_rails','void dTruckRailProc_c::Draw(int roomId, mMtx_c *pMtx, bool, int)':'d_t_truck_rails_mapa',**dict.fromkeys(('void dTruckRailProc_c::drawRail()','void dTruckRailProc_c::drawBoard()','void dTruckRailProc_c::drawBase()','void dTruckRailProc_c::drawSleepers()'),'')},
 'src/REL/d/a/obj/d_a_obj_mushroom.cpp':{'void dAcOMushRoom_c::proc_c::drawOpa()':'d_a_obj_mushroom','void dAcOMushRoom_c::proc_c::draw()':''},
 'src/REL/d/a/e/d_a_e_gumarm.cpp':{'void dAcGumarm_c::cutProcBase_c::drawOpa()':'d_a_e_gumarm','void dAcGumarm_c::cutProcBase_c::draw()':''},
 'src/REL/d/a/obj/d_a_obj_teni_rail.cpp':{'void dTeniRailProc_c::draw()':'d_a_obj_teni_rail','void dTeniRailProc_c::Draw(int roomId, mMtx_c *pMtx, bool, int)':'d_a_obj_teni_rail_mapa'},
 'src/REL/d/a/obj/d_a_obj_bamboo.cpp':{'void dBambooPole_c::drawOpa()':'d_a_obj_bamboo',**dict.fromkeys(('void dBambooPole_c::drawCap(const mVec3_c &normal, const Vtx_c *pVtx, f32 y) const','void dBambooPole_c::drawCutFace() const','void dBambooPole_c::drawSide() const'),'')},
 'src/toBeSorted/unk_screen_effect.cpp':{'void dScreenEffectFog_c::internalDraw(u16 idx)':'unk_screen_effect',**dict.fromkeys(('void dPostEffectKernel_c::draw(f32 width, f32 height)','void dScreenEffectFog_c::calcDepthTexture()','static inline void drawDL13(const nw4r::math::MTX34 &mtx, GXColor color)'),'')},
 'src/egg/gfx/eggDrawPathDOF.cpp':{'void DrawPathDOF::internalDraw(u16 idx)':'eggDrawPathDOF',**dict.fromkeys(('DrawPathDOF::DrawPathDOF()','DrawPathDOF::~DrawPathDOF()','void DrawPathDOF::internalResetForDraw()','void DrawPathDOF::internalDrawStandard(u16 idx)',
  'void DrawPathDOF::internalDrawLite(u16 idx)','void DrawPathDOF::setTevShimmer()','void DrawPathDOF::allocAndCaptureBlurBuffer(u16 x, u16 y, u16 width, u16 height)'),'')},
}
def cierre(s,i,a='{',b='}'):
    d=1
    while d: d+=(s[i]==a)-(s[i]==b); i+=1
    return i
def trozos(s,i):
    """los argumentos de la llamada cuyo paréntesis se abre en s[i], y dónde acaba"""
    v=[];d=0;a=j=i+1;q=''
    while True:
        c=s[j]
        if q: j+=c=='\\'; q='' if c==q else q
        elif c in '"\'': q=c
        elif c in '([{': d+=1
        elif c in ')]}':
            if not d: return v+[s[a:j]],j
            d-=1
        elif c==',' and not d: v.append(s[a:j]); a=j+1
        j+=1
AZAR=re.compile(r'\b(?:rnd|get_r_|addRandom|getRandom)\w*(?:<\w+>)?\(')
def fuera(s,i):
    """el paréntesis que encierra s[i], sin salir de la frase"""
    d=0
    while (i:=i-1)>=0 and (d or s[i]!=';'):
        d+=(s[i] in ')]}')-(s[i] in '([{')
        if d<0:
            if s[i]!='[': return i if s[i]=='(' else -1
            d=0
    return -1
def al_reves(s):
    """CodeWarrior calcula los argumentos de derecha a izquierda (antes que ellos los mVec3_c y mColor, en su orden) y GCC, de izquierda a derecha: cuando dos
    piden un número al azar, sale otra cosa. Aquí pasan a variables en el orden de CodeWarrior."""
    t=limpia(s); n=0; c=set()
    for m in AZAR.finditer(t):
        i=m.start()
        while (i:=fuera(t,i))>=0: c.add(i)
    for i in sorted(c,reverse=True):
        v,f=trozos(t,i); k=[x for x in range(len(v)) if AZAR.search(v[x])]
        if len(k)<2: continue
        w=t[max(0,i-400):i]
        while (u:=re.sub(r'\([^()]*\)|\[[^\[\]]*\]',lambda m:'\1'*len(m[0]),w))!=w: w=u
        m=re.search(r'(?:const\s+)?\b(?!(?:return|else|new|case|do)\b)[\w:]+\s+(\w+)$|(?:new\s+)?(?:[\w:.\1]|->)+$',w); a=i-len(m[0]); q=m[1] or 'a'
        nl=''.join(re.findall(r'\\?\n',t[a:f])); v=[' '.join(x.replace('\\\n','\n').split()) for x in v]
        k.sort(key=lambda x:(0,x) if re.match('mVec3_c|mColor',v[x]) else (1,-x))
        r=''.join(f'const auto {q}{x}_ = {v[x]}; ' for x in k)+t[a:i+1]+', '.join(f'{q}{x}_' if x in k else v[x] for x in range(len(v)))+')'
        t=t[:a]+(r if m[1] else '({ '+r+'; })')+nl+t[f+1:]; n+=1
    return (t if n else s),n
def unidos(s):
    """los números al azar unidos por un operador: ahí el orden de CodeWarrior depende de la frase, así que se mira en el original y se cambia en PARCHES"""
    t=limpia(s); M=[*AZAR.finditer(t)]
    for a,b in zip(M,M[1:]):
        x=t[trozos(t,a.end()-1)[1]+1:b.start()]; d=e=coma=0
        if not x or re.search(r'[;{}?]|&&|\|\||(?<!:):(?!:)',x): continue
        for c in x:
            d+=(c in '([')-(c in ')]')
            if d<e: e=d; coma=0
            coma|=c==',' and d==e
        if not coma: yield ' '.join(t[a.start():b.end()].split())
def limpia(s): return re.sub(r'//[^\n]*|/\*.*?\*/',lambda m:'\n'*m[0].count('\n'),s,flags=re.S)
REFS=set()
def dir_(o):
    """0(r3) | VEC3.x(a) | 0x8(p) -> expresión de dirección"""
    m=re.fullmatch(r'(.*?)\((\w+)\)',o)
    if not m: raise Mal('dirección '+o)
    off,base=m[1].strip() or '0',m[2]; q=re.fullmatch(r'(\w+)\.([\w.\[\]]+)',off)
    if q: off=f'__builtin_offsetof({q[1]}, {q[2]})'
    return f'((char *)({"&" if base in REFS else ""}{base}) + ({off}))'

def traduce(txt,funcion=False,ret='void'):
    """Líneas de C, registros flotantes usados, los que se escriben, registros enteros propios (r12…)"""
    out=[];usa=[];esc=set();ent=set();etq=set()
    def F(x,w=False):
        if not re.fullmatch(r'[A-Za-z_]\w*',x): raise Mal('registro '+x)
        if x not in usa: usa.append(x)
        if w: esc.add(x)
        return x
    def E(x):
        if re.fullmatch(r'r\d+',x): ent.add(x)
        return x
    def par(d,a,b): F(d,1); out.append(f'{{ const float a_ = {a}, b_ = {b}; {d}_0 = a_; {d}_1 = b_; }}')
    def uno(d,a): F(d,1); out.append(f'{d}_0 = {d}_1 = {a};')
    for l in re.split(r'[\n;]',limpia(txt)):
        l=l.strip()
        while True:
            m=re.match(r'(@?\w+):\s*',l)
            if not m: break
            out.append(m[1].replace('@','L_')+':;'); l=l[m.end():]
        if not l or l=='nofralloc': continue
        op,_,r=l.partition(' '); A=[x.strip() for x in r.split(',')] if r.strip() else []
        if op in FP2:
            d,a,b=A; F(a);F(b); s=FP2[op]
            par(d,f'{a}_0 {s} {b}_0',f'{a}_1 {s} {b}_1') if op[0]=='p' else uno(d,f'{a}_0 {s} {b}_0')
        elif op in('ps_madd','ps_msub','ps_nmadd','ps_nmsub','fmadds','fmsubs','fnmadds','fnmsubs','ps_madds0','ps_madds1'):
            d,a,c,b=A; [F(x) for x in(a,c,b)]; n='nm' in op; s='-' if 'msub' in op else '+'
            c0,c1=(c+'_0',c+'_1') if op[-1] not in '01' else (c+'_'+op[-1],)*2
            f=lambda i,cc:('-(%s)' if n else '%s')%f'{a}_{i} * {cc} {s} {b}_{i}'
            par(d,f(0,c0),f(1,c1)) if op[0]=='p' else uno(d,f(0,c0))
        elif op in('ps_muls0','ps_muls1'): d,a,c=A; F(a);F(c); par(d,f'{a}_0 * {c}_{op[-1]}',f'{a}_1 * {c}_{op[-1]}')
        elif op=='ps_sum0': d,a,c,b=A; F(a);F(c);F(b); par(d,f'{a}_0 + {b}_1',f'{c}_1')
        elif op=='ps_sum1': d,a,c,b=A; F(a);F(c);F(b); par(d,f'{c}_0',f'{a}_0 + {b}_1')
        elif op.startswith('ps_merge'): d,a,b=A; F(a);F(b); par(d,f'{a}_{op[-2]}',f'{b}_{op[-1]}')
        elif op in('ps_neg','ps_abs','ps_mr'):
            d,a=A; F(a); g={'ps_neg':'-%s','ps_abs':'__builtin_fabsf(%s)','ps_mr':'%s'}[op]; par(d,g%f'{a}_0',g%f'{a}_1')
        elif op in('fneg','fabs','fmr'): d,a=A; F(a);F(d,1); out.append(f'{d}_0 = '+{'fneg':'-%s','fabs':'__builtin_fabsf(%s)','fmr':'%s'}[op]%f'{a}_0'+';')
        elif op=='fres': d,a=A; F(a); uno(d,f'1.0f / {a}_0')
        elif op=='frsqrte': d,a=A; F(a); uno(d,f'1.0f / __builtin_sqrtf({a}_0)')
        elif op=='fsel': d,a,c,b=A; F(a);F(c);F(b); uno(d,f'{a}_0 >= 0.0f ? {c}_0 : {b}_0')
        elif op in('fcmpu','fcmpo','ps_cmpo0','ps_cmpu0','ps_cmpo1','ps_cmpu1'):
            _,a,b=A; F(a);F(b); i=op[-1] if op[-1] in '01' else '0'; out.append(f'cr_ = {a}_{i} < {b}_{i} ? -1 : {a}_{i} > {b}_{i} ? 1 : 0;'); ent.add('cr_')
        elif op in('cmplw','cmpw'): a,b=A[-2:]; out.append(f'cr_ = (u32)({a}) < (u32)({b}) ? -1 : (u32)({a}) > (u32)({b}) ? 1 : 0;'); ent.add('cr_')
        elif op in('bge','ble','bgt','blt','beq','bne'): out.append(f'if (cr_ {dict(bge=">=",ble="<=",bgt=">",blt="<",beq="==",bne="!=")[op]} 0) goto {A[-1].replace("@","L_")};'); ent.add('cr_')
        elif op=='b': out.append(f'goto {A[0].replace("@","L_")};')
        elif op=='blr': out.append('return;' if ret=='void' else f'return ({ret}){E("r3")};')
        elif op in('lfs','lfd'):
            d,p=A; F(d,1); out.append(f'{d}_0 = {d}_1 = *(const float *){dir_(p)};' if op=='lfs' else f'{{ const float *p_ = (const float *){dir_(p)}; {d}_0 = p_[0]; {d}_1 = p_[1]; }}')
        elif op in('stfs','stfd'): d,p=A; F(d); out.append(f'*(float *){dir_(p)} = {d}_0;' if op=='stfs' else f'{{ float *p_ = (float *){dir_(p)}; p_[0] = {d}_0; p_[1] = {d}_1; }}')
        elif op in('psq_l','psq_st'):
            d,p,w,q=A; F(d,op=='psq_l'); w=int(w,0); q=int(q,0); a=dir_(p); T={0:'float',2:'u8',3:'u16',4:'s8',5:'s16',6:'s16',7:'s16'}[q]; esc_={6:32.0,7:256.0}.get(q)
            if op=='psq_l':
                k=f' * {1/esc_}f' if esc_ else ''
                out.append(f'{{ const {T} *p_ = (const {T} *){a}; {d}_0 = p_[0]{k}; {d}_1 = '+('1.0f' if w else f'p_[1]{k}')+'; }')
            else:
                g=lambda x:x if q==0 else f'sw_cuantiza<{T}>({x}'+(f' * {esc_}f' if esc_ else '')+')'
                out.append(f'{{ {T} *p_ = ({T} *){a}; p_[0] = {g(d+"_0")};'+('' if w else f' p_[1] = {g(d+"_1")};')+' }')
        elif op=='li': E(A[0]); out.append(f'{A[0]} = {A[1]};')
        elif op=='lis' and '@ha' in A[1]: E(A[0]); out.append(f'{A[0]} = (u32)&{A[1].split("@")[0]};')
        elif op=='addi' and '@l' in A[2]: pass
        elif op=='lhz': out.append(f'{E(A[0])} = *(const u16 *){dir_(A[1])};')
        elif op=='rlwinm':
            d,a,sh,mb,me=A; E(d);E(a); sh,mb,me=int(sh),int(mb),int(me); m=0
            for i in range(mb,me+1): m|=1<<(31-i)
            out.append(f'{d} = ((u32){a} << {sh} | (u32){a} >> {(32-sh)%32}) & 0x{m:X}u;' if sh else f'{d} = (u32){a} & 0x{m:X}u;')
        elif op=='add': d,a,b=A; out.append(f'{d} = (__typeof__({d}))((u32){a} + (u32){b});')
        elif op in('mtspr','oris'): pass
        else: raise Mal('instrucción '+l)
    return out,usa,esc,ent

def bloque(txt,sangria,pares=()):
    o,u,e,ent=traduce(txt)
    c=['{']
    if u: c.append('    float '+', '.join(f'{x}_0 = {x}, {x}_1 = '+(f'{x} == {x}_s0 ? {x}_s1 : {x}' if x in pares else x) for x in u)+';')
    if ent: c.append('    '+' '.join(f'{"int" if x=="cr_" else "u32"} {x} = 0;' for x in sorted(ent)))
    c+=['    '+x for x in o]; c+=[f'    {x} = {x}_0;'+(f' {x}_s0 = {x}_0; {x}_s1 = {x}_1;' if x in pares else '') for x in u if x in e]+['}']
    return ('\n'+sangria).join(c)

# Una variable «register f32» es en la Gekko una pareja de números, y su segundo número pasa de un bloque de ensamblador
# al siguiente aunque C no lo vea (CalcSkinning suma así las matrices de los huesos). Las que un bloque escribe y otro usa
# llevan al lado de su declaración la pareja que dejó el último bloque (X_s0, X_s1).
BLOQUE=re.compile(r'\basm\s*(?:volatile\s*)?\{')
def declarada(s,x,hasta):
    d=None
    for d in re.finditer(r'\b(?:f32|float)\s+(?:\w+(?:\s*=[^;,()]*)?\s*,\s*)*%s\b(?!\s*\()'%x,s[:hasta]): pass
    return d
def parejas(s):
    v=[]; q=0
    while (m:=BLOQUE.search(s,q)):
        q=cierre(s,m.end())
        try: _,u,e,_=traduce(s[m.end():q-1])
        except Mal: continue
        for x in u:
            d=declarada(s,x,m.start())
            if d: v.append((d.end(),x,m.start(),x in e))
    sitios=set()
    for (fin,x) in {(a,b) for a,b,_,_ in v}:
        w=[(p,esc) for a,b,p,esc in v if (a,b)==(fin,x)]
        if any(esc and any(p2>p for p2,_ in w) for p,esc in w):
            i=s.index(';',fin); j=s.find('{',fin)
            sitios.add(((j if 0<=j<i else i)+1,x))
    for p,x in sorted(sitios,reverse=True): s=s[:p]+f' float {x}_s0 = 0, {x}_s1 = 0;'+s[p:]
    return s
def con_pareja(s,x,p):
    d=declarada(s,x,p); return bool(d) and s.find(f' float {x}_s0 = 0, {x}_s1 = 0;',d.start(),p)>=0

def archivo(s):
    s=parejas(s); n=0
    # Funciones enteras
    while True:
        m=re.search(r'^(\s*(?:static\s+)?)asm\s+([\w:]+)\s+(\w+)\s*\(([^{;]*?)\)\s*\{',s,re.M)
        if not m: break
        f=cierre(s,m.end()); o,u,e,ent=traduce(s[m.end():f-1],True,m[2])
        cu=['    float '+', '.join(f'{x}_0 = 0, {x}_1 = 0' for x in u)+';'] if u else []
        if ent: cu.append('    '+' '.join(f'{"int" if x=="cr_" else "u32"} {x} = 0;' for x in sorted(ent)))
        s=s[:m.start()]+f'{m[1]}{m[2]} {m[3]}({m[4]}) {{\n'+'\n'.join(cu+['    '+x for x in o])+'\n}'+s[f:]; n+=1
    # Bloques; los que ya tienen versión en C con #else se dejan
    pos=0
    while True:
        m=re.compile(r'\basm\s*(?:volatile\s*)?\{').search(s,pos)
        if not m: break
        f=cierre(s,m.end()); antes=s[:m.start()]; i=antes.rfind('#ifdef __MWERKS__')
        if i>=0 and '#endif' not in antes[i:]:
            fin=s.index('#endif',f)
            if re.search(r'^\s*#\s*else',s[i:fin],re.M): pos=f; continue
            if '#else' not in antes[i:]: s=s[:i]+'#if 1 /* MWERKS */'+s[i+17:]; d=len('#if 1 /* MWERKS */')-17; m=re.compile(r'\basm\s*(?:volatile\s*)?\{').search(s,m.start()+d); f=cierre(s,m.end())
        lin=s.rfind('\n',0,m.start())+1; sang=re.match(r'\s*',s[lin:])[0]; macro=s[s.rfind('\n',0,m.start())+1:m.start()].strip()=='' and s[:lin-1].endswith('\\')
        REFS.clear(); REFS.update(re.findall(r'register const [\w:]+ &(\w+)',s[max(0,m.start()-1500):m.start()]))
        b=bloque(s[m.end():f-1],sang,{x for x in set(re.findall(r'\w+',s[m.end():f-1])) if con_pareja(s,x,m.start())})
        if macro: b=b.replace('\n',' ')
        s=s[:m.start()]+b+s[f:]; pos=m.start()+len(b); n+=1
    return s,n

def nodos_durmiente(s):
    # Las tres variantes entregan palabras de Wii a una rutina que lee cuatro
    # u8 por nodo. Expresar los cuatro campos evita depender del orden del ARM.
    m=re.search(r'static const u32 sSubMdlTable0\[(\d+)\] = \{([^}]*)\};',s)
    if not m: raise Mal('falta la tabla de articulaciones del Durmiente')
    nodos=[]
    for palabra in m[2].split(','):
        if not palabra.strip(): continue
        campos=int(palabra,0).to_bytes(4,'big')
        if campos[0]>2 or campos[1]>2 or max(campos[2:])>5:
            raise Mal('modo o eje de articulación del Durmiente fuera de rango')
        nodos.append('    {' + ', '.join(map(str,campos)) + '},')
    if len(nodos)!=int(m[1]): raise Mal('tabla de articulaciones del Durmiente incompleta')
    tabla='static const dBigBossSubMdlNodeDef_c sSubMdlTable0[] = {\n'+'\n'.join(nodos)+'\n};'
    return s[:m.start()]+tabla+s[m.end():]

def main():
    S,O=pathlib.Path(sys.argv[1]),pathlib.Path(sys.argv[2]); tot=0; mal=0; vivos=set()
    for f in sorted([*(S/'include').rglob('*.h*'),*(S/'src').rglob('*.cpp')]):
        if FUERA.search(str(f)) and str(f.relative_to(S)) not in PARCHES: continue
        s=f.read_text(errors='surrogateescape')
        p=PARCHES.get(str(f.relative_to(S)),[])
        for a,b in p:
            if a not in s: print('PARCHE SIN SITIO',f.relative_to(S),a)
            s=s.replace(a,b)
        durmiente=f.name in ('d_a_b_bigboss.cpp','d_a_b_bigboss2.cpp','d_a_b_bigboss3.cpp')
        if durmiente: s=nodos_durmiente(s)
        if len(AZAR.findall(s))>1:
            s,n=al_reves(s); p=p or [0]*n
            for x in unidos(s): print('AZAR SIN MIRAR',f.relative_to(S),x)
        nuevas=CUERPOS.get(str(f.relative_to(S)),{}); p=p or [*nuevas]
        for firma,nombre in nuevas.items():
            i=s.find('\n'+firma)+1; j=s.find('{',i)
            if not i or ';' in s[i:j]: print('DIBUJO SIN SITIO',f.relative_to(S),firma); continue
            s=s[:i]+(f'#include "port/dibujos/{nombre}.inc"\n' if nombre else '')+s[cierre(s,j+1):]
        if nuevas: s='#include "port/efecto.hpp"\n#include "port/imagen.hpp"\n#include "port/riel.hpp"\n'+s
        if not p and not durmiente and not re.search(r'\basm\b',s): continue
        try: t,n=(s,0) if FUERA.search(str(f)) else archivo(s)
        except Mal as e: print('SIN TRADUCIR',f.relative_to(S),e); mal+=1; continue
        if not n and not p and not durmiente: continue
        d=O/f.relative_to(S); vivos.add(d); d.parent.mkdir(parents=True,exist_ok=True); t='#line 1 "%s"\n'%f.relative_to(S)+t
        if not d.exists() or d.read_text(errors='surrogateescape')!=t: d.write_text(t,errors='surrogateescape')
        tot+=n; print(f'{n:3} {f.relative_to(S)}')
    for d in [*O.rglob('*.h*'),*O.rglob('*.cpp')]:
        if d not in vivos: d.unlink() # ya no hace falta: vale el original
    print(tot,'bloques traducidos,',mal,'archivos sin traducir')
if __name__=='__main__': main()
