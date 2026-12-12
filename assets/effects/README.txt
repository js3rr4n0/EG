Your own screen effects (World > Style > Your own shader).

A file here holds one GLSL function that gets the place on screen and returns the colour:

    vec3 Effect(vec2 uv) {
        vec3 c = Screen(uv);          // the picture so far (0..1 colours)
        return c;
    }

You can use:
    Screen(uv)     the picture (after the art styles and the colour table)
    Depth(uv)      metres from the camera
    uTime          seconds
    uResolution    picture size in pixels
    uParams        four values 0..1 (x, y, z, w): the sliders "Value 1-4" in the editor

The game picks the file up again when you save it. If it does not compile, the editor shows the error
under the file name and the game is drawn without it.
