// Fireflies: squares that look at the eye and turn.
void dMistProc_c::drawXlu() {
    namespace efecto = port::efecto;
    static s16 sRotation;
    sRotation += 2000;
    const native::Image *image = efecto::imagen(mpTexture);
    if (image == nullptr || !efecto::escena()) {
        return;
    }
    const render::Surface *surface =
        efecto::superficie(efecto::kImagen, efecto::mezcla(render::hand::DepthTested), image);
    for (int i = 0; i < NUM_PARTICLES; i++) {
        const u8 alpha = 255.0f * mAlpha[i];
        if (alpha != 0) {
            efecto::giro(surface, mBasePos[i] + mOffset[i], 80.0f * mSize[i], s16(i * 10 - sRotation), {0xFF, 0xFF, 0xFF, alpha});
        }
    }
}
