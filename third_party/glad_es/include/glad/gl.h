// OpenGL ES builds (phones): the engine includes <glad/gl.h> everywhere; here it gets OpenGL ES 3 instead of 3.3 core.
#pragma once
#include <glad/gles2.h>
#define gladLoadGL gladLoadGLES2
