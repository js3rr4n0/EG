// Scan lines: dark lines across the screen, like an old monitor.
// Value 1: strength. Value 2: line size.
vec3 Effect(vec2 uv) {
    vec3 c = Screen(uv);
    float size = mix(1.5, 6.0, uParams.y);
    float line = 0.5 + 0.5 * sin(uv.y * uResolution.y / size * 3.14159);
    return c * mix(1.0, 0.55 + 0.45 * line, uParams.x);
}
