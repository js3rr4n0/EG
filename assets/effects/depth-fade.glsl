// Depth fade: far things fade into a colour (thick fog, dreams, old cartoons).
// Value 1: where the fade starts. Value 2: brightness of the colour.
vec3 Effect(vec2 uv) {
    float d = Depth(uv);
    float start = mix(5.0, 120.0, uParams.x);
    float f = smoothstep(start, start * 2.5, d);
    return mix(Screen(uv), vec3(0.85, 0.82, 0.95) * mix(0.3, 1.1, uParams.y), f);
}
