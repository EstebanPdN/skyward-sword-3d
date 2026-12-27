void dSporeProc_c::drawXlu() {
    namespace efecto = port::efecto;
    const native::Image *image = efecto::imagen(mpTexture);
    if (image == nullptr || !efecto::escena()) {
        return;
    }
    GXColor color = {0x78, 0xB4, 0xFF, 0};
    if (dTgSiren_c::isOutOfTime()) {
        color = {0xFF, 0xDB, 0xA5, 0};
    }
    const render::Surface *surface = efecto::superficie(
        efecto::kDosColores, efecto::suma(render::hand::DepthTested), image, {0x2D, 0x50, 0x41, 0xFF}
    );
    for (int i = 0; i < 400; i++) {
        color.a = field_0x1F58[i] * 255.0f;
        if (color.a != 0) {
            efecto::giro(surface, mSporesPos[i], field_0x1918[i] * 12.0f * field_0x1F58[i], s16(field_0x3A02 + 10 * i), color);
        }
    }
}
