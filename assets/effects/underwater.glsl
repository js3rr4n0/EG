// Under water: the picture wobbles and turns blue-green.
// Value 1: wobble. Value 2: how deep (colour).
vec3 Effect(vec2 uv) {
    vec2 w = vec2(sin(uv.y * 18.0 + uTime * 1.7), cos(uv.x * 14.0 + uTime * 1.3)) * 0.006 * uParams.x;
    vec3 c = Screen(uv + w);
    vec3 deep = vec3(0.05, 0.35, 0.42);
    return mix(c, c * deep * 2.2, uParams.y);
}
