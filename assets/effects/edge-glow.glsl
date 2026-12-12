// Edge glow: outlines where things stand in front of others glow in a colour.
// Value 1: glow strength. Value 2: hue.
vec3 Hue(float h) { return clamp(abs(fract(h + vec3(0.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0, 0.0, 1.0); }
vec3 Effect(vec2 uv) {
    vec2 px = 1.5 / uResolution;
    float d = Depth(uv);
    float e = abs(Depth(uv + vec2(px.x, 0.0)) - d) + abs(Depth(uv - vec2(px.x, 0.0)) - d) +
              abs(Depth(uv + vec2(0.0, px.y)) - d) + abs(Depth(uv - vec2(0.0, px.y)) - d);
    float edge = smoothstep(0.05, 0.4, e / max(d, 0.5));
    return Screen(uv) + Hue(uParams.y) * edge * uParams.x * 1.5;
}
