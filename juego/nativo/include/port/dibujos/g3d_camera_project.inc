// La interfaz y los actores necesitan las coordenadas del visor lógico.
// El giro de la LCD y el recorte de la pantalla física solo se hacen al dibujar.
void Camera::Project(math::VEC3 *pSrcPos, const math::VEC3 &worldPos) const {
    if (!pSrcPos || !IsValid()) return;
    math::MTX34 view;
    math::MTX44 p;
    GetCameraMtx(&view);
    GetProjectionMtx(&p);
    const CameraData &v = ref();
    const f32 x = worldPos.x, y = worldPos.y, z = worldPos.z;
    const f32 ex = view._00 * x + view._01 * y + view._02 * z + view._03;
    const f32 ey = view._10 * x + view._11 * y + view._12 * z + view._13;
    const f32 ez = view._20 * x + view._21 * y + view._22 * z + view._23;
    const bool perspective = GetProjectionType() == GX_PERSPECTIVE;
    const f32 w = perspective ? 1.f / -ez : 1.f;
    const f32 px = ex * p._00 + (perspective ? ez * p._02 : p._03);
    const f32 py = ey * p._11 + (perspective ? ez * p._12 : p._13);
    const f32 pz = p._23 + ez * p._22;
    pSrcPos->x = v.viewportSize.x * .5f + v.viewportOrigin.x + w * (px * v.viewportSize.x * .5f);
    pSrcPos->y = v.viewportSize.y * .5f + v.viewportOrigin.y + w * (-py * v.viewportSize.y * .5f);
    pSrcPos->z = v.viewportFar + w * (pz * (v.viewportFar - v.viewportNear));
}
