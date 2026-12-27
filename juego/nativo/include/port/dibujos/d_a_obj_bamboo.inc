// Un tronco: el costado, con su corteza y la marca brillante, y la madera de las tapas y del corte a lo largo. La luz va en los
// vértices, y los costados de varios troncos seguidos salen en una sola orden.
namespace {
namespace efecto = port::efecto;
namespace mano = port::efecto::mano;

struct Punto { // render::Vertex, con otro sitio en la segunda imagen
    static constexpr std::uint16_t kFlags = render::Vertex::kFlags | native::ShapeTexture1 | native::ShapeTexture1Float;
    float x, y, z, s, t, s1, t1;
    GXColor color;
};
struct Columna { // Lo de arriba y lo de abajo
    mVec3_c sitio[2];
    GXColor color[2];
    float s, t[2], t1[2];
};

const render::Surface *superficie(const native::Look &aspecto, const EGG::ResTIMG *imagen, const EGG::ResTIMG *marca, GXColor color) {
    static constexpr native::PixelState kFirme = mano::pixels(mano::Opaque, mano::DepthWritten, native::Cull::Back);
    static constexpr native::PixelState kVelado = mano::pixels(mano::Over, mano::DepthTested, native::Cull::Back, efecto::kAlgo);
    render::Surface s = port::conNiebla(mano::surface(aspecto, color.a == 255 ? kFirme : kVelado));
    s.image[0] = efecto::imagen(imagen);
    s.image[1] = efecto::imagen(marca);
    s.colors.color[0][0] = color.r, s.colors.color[0][1] = color.g, s.colors.color[0][2] = color.b;
    return render::keepSurface(s);
}
} // namespace

void dBambooPole_c::drawOpa() {
    static constexpr auto kLuz = mano::doubled(mano::times(mano::Raster, mano::Image0));
    static constexpr native::Look kMadera = mano::fogged(mano::look({{kLuz, mano::keep(mano::Raster)}}));
    static constexpr native::Look kCorteza = mano::fogged(mano::from(
        mano::look({{kLuz, mano::keep(mano::Raster)}, {mano::timesAdd(mano::Image1, mano::Fixed, mano::Before), mano::keep(mano::Before), mano::C0}}),
        1, native::Generator::Texture1
    ));
    static unsigned sOjos = ~0u; // Con los mismos no hace falta volver a poner la cámara: eso separaría un tronco de otro
    if (sOjos != render::eyes()) {
        if (!efecto::escena()) {
            return;
        }
        sOjos = render::eyes();
    }
    const GXColor color = mTevColor;
    const efecto::Luz luz(1);
    mMtx_c mtx, giro;
    getLocalMtx(mtx);
    mtx.inverseTransposeTo(giro);
    const auto bola = [&](const mVec3_c &normal) {
        GXColor c = efecto::esfera("LmBGMulti", normal);
        c.a = color.a;
        return c;
    };

    // La madera: tapas en abanico, de dos en dos lados, y las dos mitades del corte a lo largo
    const bool entero = mDrawNum > mNum;
    if (!mIsTopHidden || mIsBottomShown || !entero) {
        const render::Surface *const madera = superficie(kMadera, mpCutTex, nullptr, {0, 0, 0, color.a});
        const auto cara = [&](const mVec3_c &normal, const mVec3_c (&p)[4], const mVec2_c (&t)[4]) {
            const mVec3_c n = giro.multVecSR(normal);
            const GXColor c = bola(n);
            render::Vertex *const v = render::quads<render::Vertex>(madera, render::world());
            for (s32 k = 0; k < 4; k++) {
                const mVec3_c q = mtx.multVec(p[k]);
                efecto::vertice(v[k], q, t[k].x, t[k].y, luz.en(q, n, c));
            }
        };
        const auto tapa = [&](const mVec3_c &normal, const Vtx_c *vtx, f32 y) {
            const bool baja = normal.y < 0.f;
            const s32 paso = baja ? mNum - 1 : 1;
            const f32 angulo = (baja ? -65536.f : 65536.f) / mNum;
            const auto borde = [&](s32 i, mVec3_c &p, mVec2_c &t) {
                const mAng a(angulo * i);
                p = vtx[((baja ? mLast : mFirst) + i * paso) % mNum].mPos;
                t = mVec2_c(0.5f + 0.5f * a.cos(), 0.5f + 0.5f * a.sin());
            };
            mVec3_c p[4] = {mVec3_c(0.f, y, 0.f)};
            mVec2_c t[4] = {mVec2_c(0.5f, 0.5f)};
            for (s32 i = 0; i + 1 < mDrawNum; i += 2) {
                for (s32 k = 0; k < 3; k++) {
                    borde(i + k < mDrawNum ? i + k : mDrawNum - 1, p[k + 1], t[k + 1]);
                }
                cara(normal, p, t);
            }
        };
        if (!mIsTopHidden) {
            tapa(mTopNormal, mpTop, mHeight);
        }
        if (mIsBottomShown) {
            tapa(mBottomNormal, mpBottom, 0.f);
        }
        if (!entero) {
            const mVec3_c arriba(0.f, mHeight, 0.f), abajo(0.f, 0.f, 0.f);
            const mVec2_c izquierda(0.f, 0.5f), medio(0.5f, 0.5f), derecha(1.f, 0.5f);
            cara(mFirstNormal, {mpTop[mFirst].mPos, arriba, abajo, mpBottom[mFirst].mPos}, {izquierda, medio, medio, izquierda});
            cara(mLastNormal, {arriba, mpTop[mLast].mPos, mpBottom[mLast].mPos, abajo}, {medio, derecha, derecha, medio});
        }
    }

    // El costado
    const float(&o)[3] = render::origin();
    const auto pon = [&](Punto &v, const Columna &c, s32 k) {
        const mVec3_c &p = c.sitio[k];
        v = {p.x - o[0], p.y - o[1], p.z - o[2], c.s, c.t[k], c.s, c.t1[k], c.color[k]};
    };
    Punto *v = render::quads<Punto>(superficie(kCorteza, mpSideTex, mpMaskTex, color), render::world(), mDrawNum - 1);
    Columna antes;
    for (s32 i = 0; i < mDrawNum; i++) {
        const s32 cual = (mFirst + i) % mNum;
        const mVec3_c n = giro.multVecSR(mVec3_c(mpTop[cual].mNrmX, 0.f, mpTop[cual].mNrmZ));
        const GXColor c = bola(n);
        Columna esta;
        esta.s = f32(i) / mNum;
        for (s32 k = 0; k < 2; k++) {
            const Vtx_c &vtx = (k == 0 ? mpTop : mpBottom)[cual];
            esta.sitio[k] = mtx.multVec(vtx.mPos);
            esta.color[k] = luz.en(esta.sitio[k], n, c);
            esta.t[k] = vtx.mTexV;
            esta.t1[k] = vtx.mMaskV;
        }
        if (i != 0) {
            pon(v[0], antes, 0), pon(v[1], antes, 1), pon(v[2], esta, 1), pon(v[3], esta, 0);
            v += 4;
        }
        antes = esta;
    }
}
