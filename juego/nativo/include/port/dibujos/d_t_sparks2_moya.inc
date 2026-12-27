// Haze around the camera: a few large soft squares.
void dSparks2Moya_c::drawXlu() {
    namespace efecto = port::efecto;
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    const native::Image *image = efecto::imagen(mpTexture);
    if (!mEnabled || !mInitialized || (env.fn_80024770(3) && !env.fn_800247A0(3)) || image == nullptr || !efecto::escena()) {
        return;
    }
    GXColor color = {0xFF, 0xBD, 0x7C, 0x14};
    if (dScGame_c::isCurrentStage("F000")) {
        color = {0xFF, 0xFF, 0xFF, 0x14};
    }
    const render::Surface *surface =
        efecto::superficie(efecto::kDosColores, efecto::mezcla(render::hand::NoDepth), image, color);
    for (int i = 0; i < NUM_PARTICLES; i++) {
        const mVec3_c &pos = mPos[i];
        if (env.check_BPM9(&pos)) {
            continue;
        }
        if (mType == 1 && (mIsStopped || mAreaPos.distance(pos) > mAreaSize.x || pos.y > mAreaPos.y + mAreaSize.y)) {
            continue;
        }
        const int alpha = (efecto::hondo(pos) - 50.f) / 2.f;
        color.a = alpha < mAlpha[i] ? alpha : mAlpha[i];
        if (alpha > 0 && color.a != 0) {
            efecto::giro(surface, pos, 250.f, 0, color);
        }
    }
}
