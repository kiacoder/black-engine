// First-party WebGL-target smoke test: only toolchain headers, no ports.
#include <GLES2/gl2.h>
#include <emscripten.h>
extern "C" {
EMSCRIPTEN_KEEPALIVE int BE_Init(int w, int h) {
    glViewport(0, 0, w, h);
    glClearColor(0.025f, 0.035f, 0.055f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    return 1;
}
}
