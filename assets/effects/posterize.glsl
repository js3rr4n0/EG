// Posterize: a few flat steps of each colour, like a screen print.
// Value 1: how many steps (2 to 12).
vec3 Effect(vec2 uv) {
    float steps = floor(mix(2.0, 12.0, uParams.x));
    return floor(Screen(uv) * steps + 0.5) / steps;
}
