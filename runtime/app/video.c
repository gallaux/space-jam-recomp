#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "video.h"
#define LIBRA_RUNTIME_OPENGL
#include "librashader.h"
#ifdef _WIN32
#define GLAPI_ __stdcall
#else
#define GLAPI_
#endif
#define GL_LIST                                                                                                      \
    G_(void, GenTextures, (int, unsigned *))                                                                         \
    G_(void, BindTexture, (unsigned, unsigned))                                                                      \
    G_(void, TexParameteri, (unsigned, unsigned, int))                                                               \
    G_(void, TexImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *))                      \
    G_(void, PixelStorei, (unsigned, int))                                                                           \
    G_(void, TexSubImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *))                   \
    G_(void, ActiveTexture, (unsigned))                                                                              \
    G_(void, BindFramebuffer, (unsigned, unsigned))                                                                  \
    G_(void, ClearColor, (float, float, float, float))                                                               \
    G_(void, Clear, (unsigned)) G_(void, Disable, (unsigned))                                                        \
        G_(void, ReadPixels, (int, int, int, int, unsigned, unsigned, void *))                                       \
            G_(void, Viewport, (int, int, int, int)) G_(unsigned, CreateShader, (unsigned))                          \
                G_(void, ShaderSource, (unsigned, int, const char *const *, const int *))                            \
                    G_(void, CompileShader, (unsigned)) G_(void, GetShaderiv, (unsigned, unsigned, int *))           \
                        G_(unsigned, CreateProgram, (void)) G_(void, AttachShader, (unsigned, unsigned))             \
                            G_(void, LinkProgram, (unsigned)) G_(void, UseProgram, (unsigned))                       \
                                G_(int, GetUniformLocation, (unsigned, const char *))                                \
                                    G_(void, Uniform4f, (int, float, float, float, float))                           \
                                        G_(void, Uniform1i, (int, int)) G_(void, GenVertexArrays, (int, unsigned *)) \
                                            G_(void, BindVertexArray, (unsigned))                                    \
                                                G_(void, DrawArrays, (unsigned, int, int))                           \
                                                    G_(void, BindSampler, (unsigned, unsigned))
#define G_(r, n, a) static r(GLAPI_ *gl##n) a;
GL_LIST
#undef G_

enum {
    TEX2D = 0x0DE1,
    RGBA8 = 0x8058,
    RGBA_ = 0x1908,
    BGRA_ = 0x80E1,
    UBYTE = 0x1401,
    FRAMEBUFFER = 0x8D40,
    NEAREST = 0x2600,
    LINEAR = 0x2601
};

#define LIBRA_LIST             \
    L_(instance_abi_version)   \
    L_(preset_create)          \
    L_(gl_filter_chain_create) \
    L_(gl_filter_chain_frame) L_(gl_filter_chain_free) L_(error_write) L_(error_free_string) L_(error_free)
#define L_(n) static PFN_libra_##n lib_##n;
LIBRA_LIST
#undef L_
static SDL_Window *window;
static unsigned program, vao;
static int u_rect, u_size, u_mode;

typedef struct {
    unsigned id;
    int w, h;
} Tex;

static Tex picture, filtered_, overlay;
static libra_gl_filter_chain_t chain;
static size_t shown;

static const char VS[] = "#version 330 core\nuniform vec4 rect; out vec2 uv;\n"
                         "void main(){ vec2 c=vec2(gl_VertexID&1,gl_VertexID>>1); uv=c; "
                         "gl_Position=vec4(mix(rect.xy,rect.zw,c),0.,1.); }";
/* mode 0: sharp pixels at any size (smooth only across the one screen pixel where two meet), 1: smooth, 2:
 * nearest */
static const char FS[] =
    "#version 330 core\nuniform sampler2D t; uniform vec4 size; uniform int mode; in vec2 uv; out vec4 o;\n"
    "void main(){ vec2 p=uv*size.xy; if(mode==0){ vec2 k=max(size.zw/size.xy,1.); vec2 c=fract(p)-.5; vec2 "
    "r=.5-.5/k;\n"
    " p=floor(p)+(c-clamp(c,-r,r))*k+.5; } else if(mode==2) p=floor(p)+.5; "
    "o=vec4(texture(t,p/size.xy).rgb,1.); }";

static unsigned shader(unsigned type, const char *src) {
    unsigned s = glCreateShader(type);
    int ok = 0;
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    glGetShaderiv(s, 0x8B81, &ok);
    return ok ? s : 0;
}

int video_open(SDL_Window *win) {
    unsigned v, f;
    int all = 1;
    window = win;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    if (!SDL_GL_CreateContext(win)) return 0;
#define G_(r, n, a)                                    \
    *(void **)&gl##n = SDL_GL_GetProcAddress("gl" #n); \
    all = all && gl##n;
    GL_LIST
#undef G_
    if (!all) return 0;
    v = shader(0x8B31, VS);
    f = shader(0x8B30, FS);
    if (!v || !f) return 0;
    program = glCreateProgram();
    glAttachShader(program, v);
    glAttachShader(program, f);
    glLinkProgram(program);
    u_rect = glGetUniformLocation(program, "rect");
    u_size = glGetUniformLocation(program, "size");
    u_mode = glGetUniformLocation(program, "mode");
    glGenVertexArrays(1, &vao);
    SDL_GL_SetSwapInterval(0); /* paced by the game's clock */
    return 1;
}

void video_vsync(int on) { SDL_GL_SetSwapInterval(on); }

void video_swap(void) { SDL_GL_SwapWindow(window); }

static void upload(Tex *t, const uint32_t *px, int w, int h, unsigned format) {
    if (!t->id) glGenTextures(1, &t->id);
    glActiveTexture(0x84C0);
    glBindTexture(TEX2D, t->id);
    glPixelStorei(0x0CF5, 4);
    glPixelStorei(0x0CF2, 0);
    if (t->w != w || t->h != h) {
        glTexImage2D(TEX2D, 0, RGBA8, w, h, 0, RGBA_, UBYTE, NULL);
        t->w = w;
        t->h = h;
        glTexParameteri(TEX2D, 0x2800, LINEAR);
        glTexParameteri(TEX2D, 0x2801, LINEAR);
        glTexParameteri(TEX2D, 0x2802, 0x812F);
        glTexParameteri(TEX2D, 0x2803, 0x812F);
        glTexParameteri(TEX2D, 0x813D, 0);
        glTexParameteri(TEX2D, 0x8E45, 1);
    }
    if (px) glTexSubImage2D(TEX2D, 0, 0, 0, w, h, format, UBYTE, px);
}

static void quad(const Tex *t, SDL_Rect r, int mode) {
    int W, H;
    SDL_GL_GetDrawableSize(window, &W, &H);
    glDisable(0x0C11);
    glDisable(0x0BE2);
    glDisable(0x0B71);
    glDisable(0x0B44);
    glDisable(0x8DB9);
    glBindFramebuffer(FRAMEBUFFER, 0);
    glViewport(0, 0, W, H);
    glUseProgram(program);
    glBindVertexArray(vao);
    glActiveTexture(0x84C0);
    glBindTexture(TEX2D, t->id);
    glBindSampler(0, 0);
    glUniform4f(u_rect, 2.f * r.x / W - 1, 1 - 2.f * r.y / H, 2.f * (r.x + r.w) / W - 1, 1 - 2.f * (r.y + r.h) / H);
    glUniform4f(u_size, (float)t->w, (float)t->h, (float)r.w, (float)r.h);
    glUniform1i(u_mode, mode);
    glDrawArrays(5, 0, 4);
}

/* ------------------------------------------------------------------ filters */
static char why_text[400];

static const char *failed(libra_error_t e) {
    char *t = NULL;
    if (!e) return NULL;
    snprintf(why_text, sizeof why_text, "%s", !lib_error_write(e, &t) && t ? t : "the filter failed");
    if (t) lib_error_free_string(&t);
    lib_error_free(&e);
    fprintf(stderr, "[filter] %s\n", why_text);
    return why_text;
}

static const char *open_library(void) {
    static int tried;
    static const char *why;
    char p[900], *b;
    void *o;
    int all = 1;
    if (tried) return why;
    tried = 1;
#if defined(_WIN32)
#define LIBRA_FILE "librashader.dll"
#elif defined(__APPLE__)
#define LIBRA_FILE "librashader.dylib"
#else
#define LIBRA_FILE "librashader.so"
#endif
    b = SDL_GetBasePath();
    snprintf(p, sizeof p, "%s" LIBRA_FILE, b ? b : "");
    SDL_free(b);
    if (!(o = SDL_LoadObject(p))) {
        fprintf(stderr, "[filter] %s\n", SDL_GetError());
        return why = "Filters need " LIBRA_FILE " beside the program (see README)";
    }
#define L_(n)                                              \
    *(void **)&lib_##n = SDL_LoadFunction(o, "libra_" #n); \
    all = all && lib_##n;
    LIBRA_LIST
#undef L_
    if (!all || lib_instance_abi_version() != LIBRASHADER_CURRENT_ABI) why = "This " LIBRA_FILE " is another version";
    return why;
}

static const void *loader(const char *name) { return SDL_GL_GetProcAddress(name); }

const char *video_filter(const char *preset) {
    const char *why;
    libra_shader_preset_t made = NULL;
    libra_gl_filter_chain_t c = NULL;
    filter_chain_gl_opt_t o;
    if (!preset) {
        if (chain) lib_gl_filter_chain_free(&chain);
        chain = NULL;
        return NULL;
    }
    if ((why = open_library())) return why;
    if ((why = failed(lib_preset_create(preset, &made)))) return why;
    memset(&o, 0, sizeof o);
    o.version = LIBRASHADER_CURRENT_VERSION;
    o.glsl_version = 330;
    o.disable_cache = 1;
    if ((why = failed(lib_gl_filter_chain_create(&made, loader, &o, &c)))) return why;
    if (chain) lib_gl_filter_chain_free(&chain);
    chain = c;
    shown = 0;
    return NULL;
}

void video_draw(const uint32_t *px, int w, int h, SDL_Rect r, int scaling, int filtered) {
    const Tex *t = &picture;
    glBindFramebuffer(FRAMEBUFFER, 0);
    glDisable(0x0C11);
    glClearColor(0, 0, 0, 1);
    glClear(0x4000);
    upload(&picture, px, w, h, BGRA_);
    if (filtered && chain && r.w > 0 && r.h > 0) {
        libra_image_gl_t in, out;
        libra_viewport_t vp;
        frame_gl_opt_t o;
        upload(&filtered_, NULL, r.w, r.h, RGBA_);
        glBindTexture(TEX2D, 0);
        in.handle = picture.id;
        in.format = RGBA8;
        in.width = (uint32_t)w;
        in.height = (uint32_t)h;
        out.handle = filtered_.id;
        out.format = RGBA8;
        out.width = (uint32_t)r.w;
        out.height = (uint32_t)r.h;
        vp.x = vp.y = 0;
        vp.width = (uint32_t)r.w;
        vp.height = (uint32_t)r.h;
        memset(&o, 0, sizeof o);
        o.version = LIBRASHADER_CURRENT_VERSION;
        o.frame_direction = 1;
        o.total_subframes = o.current_subframe = 1;
        o.frames_per_second = 60;
        o.frametime_delta = 17;
        o.brightness_nits = 200;
        o.aspect_ratio = (float)r.w / (float)r.h;
        if (!failed(lib_gl_filter_chain_frame(&chain, shown++, in, out, &vp, NULL, &o))) {
            t = &filtered_;
            scaling = SCALE_RAW;
        }
    }
    quad(t, r, scaling);
}

uint32_t *video_read(int *w, int *h) {
    static uint32_t *a, *b;
    static int n;
    int y;
    SDL_GL_GetDrawableSize(window, w, h);
    if (n < *w * *h) {
        n = *w * *h;
        a = realloc(a, (size_t)n * 4);
        b = realloc(b, (size_t)n * 4);
        if (!a || !b) abort();
    }
    glBindFramebuffer(FRAMEBUFFER, 0);
    glPixelStorei(0x0D05, 4);
    glReadPixels(0, 0, *w, *h, RGBA_, UBYTE, a);
    for (y = 0; y < *h; y++) memcpy(b + (size_t)y * *w, a + (size_t)(*h - 1 - y) * *w, (size_t)*w * 4);
    return b;
}

void video_over(const uint32_t *rgba, int w, int h) {
    SDL_Rect r;
    r.x = r.y = 0;
    r.w = w;
    r.h = h;
    upload(&overlay, rgba, w, h, RGBA_);
    quad(&overlay, r, SCALE_RAW);
}
