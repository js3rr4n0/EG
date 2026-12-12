// Kaleidoscope: the picture mirrored around the centre in slices.
// Value 1: slices. Value 2: turning speed.
vec3 Effect(vec2 uv) {
    vec2 p = uv - 0.5;
    p.x *= uResolution.x / uResolution.y;
    float a = atan(p.y, p.x) + uTime * (uParams.y - 0.5);
    float n = floor(mix(3.0, 12.0, uParams.x));
    float s = 6.28318 / n;
    a = abs(mod(a, s) - s * 0.5);
    vec2 q = vec2(cos(a), sin(a)) * length(p);
    q.x /= uResolution.x / uResolution.y;
    return Screen(clamp(q + 0.5, 0.0, 1.0));
}
