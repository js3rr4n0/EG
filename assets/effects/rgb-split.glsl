// RGB split: red and blue slide apart, more toward the edges. Glitches, hits, dizziness.
// Value 1: how far. Value 2: shaking.
vec3 Effect(vec2 uv) {
    vec2 dir = (uv - 0.5) * 0.02 * uParams.x;
    dir += vec2(sin(uTime * 37.0), cos(uTime * 29.0)) * 0.004 * uParams.y;
    return vec3(Screen(uv - dir).r, Screen(uv).g, Screen(uv + dir).b);
}
