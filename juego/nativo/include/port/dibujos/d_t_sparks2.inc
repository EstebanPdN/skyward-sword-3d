// Embers: squares that look at the eye, the first 90 added to the picture and the others over it.
void dSparks2Hinoko_c::drawXlu() {
    namespace efecto = port::efecto;
    const native::Image *image = efecto::imagen(mpTexture);
    if (!mEnabled || !mInitialized || image == nullptr || !efecto::escena()) {
        return;
    }
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    const f32 fovy = dScGame_c::getCamera()->getScreen()->GetFovy();
    const f32 fovRatio = fovy < 50.f ? fovy / 50.f : 1.f;
    const render::Surface *surfaces[2] = {
        efecto::superficie(efecto::kImagen, efecto::suma(render::hand::DepthTested), image),
        efecto::superficie(efecto::kImagen, efecto::mezcla(render::hand::DepthTested), image)
    };

    for (int i = 0; i < NUM_PARTICLES; i++) {
        const f32 slow = 1.f - mSpeed[i];
        const f32 bright = 1.f - slow * slow;
        const u8 green = 80 + (s32)(100.f * fabs(mAng(mWave[i] * 32).sin()));
        const mVec3_c pos = mBasePos[i] + mOffset[i];
        const f32 depth = efecto::hondo(pos);
        const s32 alpha = (depth - 100.f) / 2.f;
        if (env.check_BPM9(&pos)) {
            continue;
        }
        if (dAcPy_c::GetLinkM() != nullptr) {
            dAcPy_c::GetLinkM()->onForceOrPreventActionFlags(0x40000000);
        }
        if (alpha < 0) {
            continue;
        }
        f32 size = depth / (mType == 1 ? 8000.f : 2800.f);
        size = (5.f + 5.f * slow + 15.f * (size > 1.f ? 1.f : size)) * fovRatio;
        const GXColor color = {
            u8(255.f * bright), u8(green * bright), 0, u8((alpha < mAlpha[i] ? alpha : mAlpha[i]) * mAlphaScale)
        };
        if (color.a == 0) {
            continue;
        }
        const render::Surface *surface = surfaces[i >= 90];
        efecto::giro(surface, pos, size, 0, color);
        if (mType == 1) { // A large area: each one stands for two or four
            const mVec3_c &b = mBasePos[i], &o = mOffset[i];
            efecto::giro(surface, mVec3_c(b.x - 0.75f * o.x, b.y + 0.75f * o.y, b.z - 0.75f * o.z), size, 0, color);
            if (mAreaSize.x > 2000.f) {
                efecto::giro(surface, mVec3_c(b.x + 0.5f * o.x, b.y + 0.6f * o.y, b.z - 0.8f * o.z), size, 0, color);
                efecto::giro(surface, mVec3_c(b.x - 0.8f * o.x, b.y + 1.2f * o.y, b.z + 0.7f * o.z), size, 0, color);
            }
        }
    }
}
