#include <jni.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>
#include <string>

#define LOG_TAG "FlappyBird"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// ── Constants ────────────────────────────────────────────────────────────────
static const float GRAVITY        = 2200.0f;
static const float JUMP_FORCE     = -750.0f;
static const float PIPE_SPEED     = 320.0f;
static const float PIPE_SPAWN_INT = 1.8f;
static const float PIPE_GAP       = 260.0f;
static const float PIPE_W         = 90.0f;
static const float BIRD_X_RATIO   = 0.25f;
static const float BIRD_R         = 28.0f;

// ── Game State ───────────────────────────────────────────────────────────────
enum State { WAITING, PLAYING, DEAD };

struct Pipe {
    float x, gapY;
    bool  scored;
};

struct GameState {
    State state      = WAITING;
    float birdY      = 0;
    float birdVel    = 0;
    float birdAngle  = 0;
    int   score      = 0;
    int   highScore  = 0;
    float pipeTimer  = 0;
    float flashAlpha = 0;
    float deadTimer  = 0;
    float W = 1080, H = 1920;   // updated on surface change
    std::vector<Pipe> pipes;
};

static GameState G;

// ── EGL / GL ─────────────────────────────────────────────────────────────────
static EGLDisplay eglDisplay = EGL_NO_DISPLAY;
static EGLSurface eglSurface = EGL_NO_SURFACE;
static EGLContext eglContext  = EGL_NO_CONTEXT;

// ── Simple immediate-mode GL helpers ─────────────────────────────────────────
static GLuint gProg = 0, gVBO = 0;

static const char* VS = R"(
attribute vec2 aPos;
uniform vec2  uRes;
uniform vec2  uTrans;
uniform float uRot;
void main(){
    vec2 p = aPos;
    if(uRot != 0.0){
        float c = cos(uRot), s = sin(uRot);
        p = vec2(p.x*c - p.y*s, p.x*s + p.y*c);
    }
    p += uTrans;
    vec2 clip = (p / uRes) * 2.0 - 1.0;
    gl_Position = vec4(clip.x, -clip.y, 0.0, 1.0);
}
)";

static const char* FS = R"(
precision mediump float;
uniform vec4 uColor;
void main(){ gl_FragColor = uColor; }
)";

static GLuint compileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    return s;
}

static void initGL() {
    GLuint vs = compileShader(GL_VERTEX_SHADER,   VS);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, FS);
    gProg = glCreateProgram();
    glAttachShader(gProg, vs); glAttachShader(gProg, fs);
    glLinkProgram(gProg);
    glDeleteShader(vs); glDeleteShader(fs);

    glGenBuffers(1, &gVBO);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

struct Color4 { float r,g,b,a; };

static void setColor(Color4 c) {
    glUniform4f(glGetUniformLocation(gProg,"uColor"), c.r,c.g,c.b,c.a);
}
static void setTrans(float tx, float ty, float rot=0) {
    glUniform2f(glGetUniformLocation(gProg,"uTrans"), tx, ty);
    glUniform1f(glGetUniformLocation(gProg,"uRot"),   rot);
}
static void drawPoly(const float* verts, int n, Color4 col, GLenum mode=GL_TRIANGLE_FAN) {
    glBindBuffer(GL_ARRAY_BUFFER, gVBO);
    glBufferData(GL_ARRAY_BUFFER, n*2*sizeof(float), verts, GL_DYNAMIC_DRAW);
    GLint aPos = glGetAttribLocation(gProg,"aPos");
    glEnableVertexAttribArray(aPos);
    glVertexAttribPointer(aPos,2,GL_FLOAT,GL_FALSE,0,nullptr);
    setColor(col);
    glDrawArrays(mode, 0, n);
}

static void drawRect(float x, float y, float w, float h, Color4 col) {
    float v[] = { x,y, x+w,y, x+w,y+h, x,y+h };
    drawPoly(v, 4, col);
}

static void drawCircle(float cx, float cy, float r, Color4 col, int segs=32) {
    std::vector<float> v;
    v.push_back(cx); v.push_back(cy);
    for(int i=0;i<=segs;i++){
        float a = i*2*M_PI/segs;
        v.push_back(cx + r*cosf(a));
        v.push_back(cy + r*sinf(a));
    }
    drawPoly(v.data(), (int)v.size()/2, col, GL_TRIANGLE_FAN);
}

// ── Draw helpers ──────────────────────────────────────────────────────────────
static void drawPipe(float x, float gapY) {
    float W = G.W, H = G.H;
    float groundH = H * 0.1f;
    float topH    = gapY - PIPE_GAP/2;
    float botY    = gapY + PIPE_GAP/2;
    float botH    = H - groundH - botY;
    float capH    = 40.0f;
    float inset   = 12.0f;

    Color4 green  = {0.25f,0.68f,0.15f,1};
    Color4 dgreen = {0.18f,0.50f,0.10f,1};

    // Top pipe
    drawRect(x+inset, 0,       PIPE_W-inset*2, topH,        green);
    drawRect(x,       topH-capH, PIPE_W,        capH,        green);
    drawRect(x,       topH-capH, 6,             capH,        dgreen);
    drawRect(x+PIPE_W-6, topH-capH, 6,          capH,        dgreen);
    drawRect(x,       topH-capH, PIPE_W,        6,           dgreen);

    // Bottom pipe
    drawRect(x+inset, botY+capH, PIPE_W-inset*2, botH,      green);
    drawRect(x,       botY,      PIPE_W,          capH,      green);
    drawRect(x,       botY,      6,               capH,      dgreen);
    drawRect(x+PIPE_W-6, botY,   6,               capH,      dgreen);
    drawRect(x,       botY+capH-6, PIPE_W,        6,         dgreen);
}

static void drawBird(float bx, float by, float angle) {
    // We translate/rotate via the shader
    glUseProgram(gProg);
    glUniform2f(glGetUniformLocation(gProg,"uRes"), G.W, G.H);

    // Body (drawn at origin, translated to bird pos)
    setTrans(bx, by, angle);

    Color4 yellow  = {1.0f,0.85f,0.1f,1};
    Color4 orange  = {1.0f,0.55f,0.0f,1};
    Color4 white_  = {1.0f,1.0f,1.0f,1};
    Color4 black_  = {0.1f,0.1f,0.1f,1};

    // Wing (offset from center)
    drawCircle(-10, 8, BIRD_R*0.6f, orange);
    // Body
    drawCircle(0,   0, BIRD_R,      yellow);
    // Eye white
    drawCircle(12, -10, BIRD_R*0.38f, white_);
    // Pupil
    drawCircle(15, -10, BIRD_R*0.18f, black_);
    // Beak
    float beak[] = { 18,-4, 40,2, 18,10 };
    drawPoly(beak, 3, orange, GL_TRIANGLES);

    // Reset transform
    setTrans(0,0,0);
}

static void drawCloud(float cx, float cy) {
    Color4 cloud = {1,1,1,0.85f};
    drawCircle(cx,     cy,    44, cloud);
    drawCircle(cx+50,  cy+14, 32, cloud);
    drawCircle(cx-44,  cy+18, 30, cloud);
    drawCircle(cx+18,  cy-20, 36, cloud);
}

// Tiny bitmap font — each digit is 5x7 pixels encoded as 5 bytes (rows)
static const uint8_t FONT[10][5] = {
    {0x1E,0x21,0x21,0x21,0x1E}, // 0
    {0x00,0x22,0x3F,0x20,0x00}, // 1
    {0x22,0x31,0x29,0x25,0x22}, // 2
    {0x12,0x21,0x25,0x25,0x1A}, // 3
    {0x0C,0x0A,0x09,0x3F,0x08}, // 4
    {0x17,0x25,0x25,0x25,0x19}, // 5
    {0x1E,0x25,0x25,0x25,0x18}, // 6
    {0x01,0x01,0x31,0x09,0x07}, // 7
    {0x1A,0x25,0x25,0x25,0x1A}, // 8
    {0x06,0x09,0x09,0x09,0x06}, // 9
};

static void drawDigit(float x, float y, int d, float scale, Color4 col) {
    for(int row=0;row<7;row++){
        for(int col_=0;col_<5;col_++){
            // reconstruct 7-row font from 5-byte columns
            bool on = (col_ < 5) && ((FONT[d][col_] >> row) & 1);
            if(on) drawRect(x+col_*scale, y+row*scale, scale-1, scale-1, col);
        }
    }
}

static void drawNumber(float cx, float cy, int num, float scale, Color4 col) {
    std::string s = std::to_string(num);
    float totalW  = s.size() * (5*scale + 2);
    float startX  = cx - totalW/2;
    for(char c : s){
        drawDigit(startX, cy, c-'0', scale, col);
        startX += 5*scale + 2;
    }
}

// ── Render frame ─────────────────────────────────────────────────────────────
static void render() {
    float W = G.W, H = G.H;
    float groundH = H * 0.10f;

    glViewport(0,0,(GLsizei)W,(GLsizei)H);
    glUseProgram(gProg);
    glUniform2f(glGetUniformLocation(gProg,"uRes"), W, H);
    setTrans(0,0,0);

    // Sky
    drawRect(0,   0,   W, H/2, {0.35f,0.75f,1.0f,1});
    drawRect(0, H/2,   W, H/2, {0.60f,0.90f,1.0f,1});

    // Static clouds
    drawCloud(W*0.15f, H*0.08f);
    drawCloud(W*0.55f, H*0.06f);
    drawCloud(W*0.80f, H*0.14f);

    // Pipes
    for(auto& p : G.pipes) drawPipe(p.x, p.gapY);

    // Ground
    drawRect(0, H-groundH,   W, groundH,   {0.55f,0.38f,0.18f,1});
    drawRect(0, H-groundH,   W, groundH*0.15f, {0.30f,0.72f,0.20f,1});

    // Bird
    drawBird(W*BIRD_X_RATIO, G.birdY, G.birdAngle);

    // Flash
    if(G.flashAlpha > 0)
        drawRect(0,0,W,H, {1,1,1,G.flashAlpha});

    // HUD
    Color4 white_  = {1,1,1,1};
    Color4 yellow_ = {1,0.9f,0.2f,1};
    Color4 red_    = {1,0.3f,0.3f,1};
    Color4 shadow_ = {0,0,0,0.5f};
    float sc = W/180.0f;   // scale font to screen width

    if(G.state == WAITING) {
        drawNumber(W/2+sc, H*0.25f+sc, 0, sc*2, shadow_);
        // Just show score=0 as prompt
        drawRect(W/2-W*0.35f, H*0.38f, W*0.70f, H*0.08f, {0,0,0,0.5f});
        // TAP label approximated with score display placeholder — real text via Java overlay
    }
    else if(G.state == PLAYING) {
        drawNumber(W/2+sc, H*0.08f+sc, G.score, sc*2.5f, shadow_);
        drawNumber(W/2,    H*0.08f,    G.score, sc*2.5f, white_);
    }
    else { // DEAD
        drawRect(W*0.1f, H*0.33f, W*0.80f, H*0.22f, {0.05f,0.05f,0.05f,0.80f});
        drawNumber(W/2+sc, H*0.36f+sc, G.score,     sc*2.0f, shadow_);
        drawNumber(W/2,    H*0.36f,    G.score,     sc*2.0f, red_);
        drawNumber(W/2+sc, H*0.44f+sc, G.highScore, sc*2.0f, shadow_);
        drawNumber(W/2,    H*0.44f,    G.highScore, sc*2.0f, yellow_);
    }
}

// ── Game logic ────────────────────────────────────────────────────────────────
static void resetGame() {
    G.state      = WAITING;
    G.birdY      = G.H / 2.0f;
    G.birdVel    = 0;
    G.birdAngle  = 0;
    G.score      = 0;
    G.pipeTimer  = 0;
    G.flashAlpha = 0;
    G.deadTimer  = 0;
    G.pipes.clear();
}

static void die() {
    G.state      = DEAD;
    G.flashAlpha = 1.0f;
}

static void update(float dt) {
    float W = G.W, H = G.H;
    float groundH = H * 0.10f;

    if(G.state == PLAYING) {
        G.birdVel   += GRAVITY * dt;
        G.birdY     += G.birdVel * dt;
        G.birdAngle  = fmaxf(-0.52f, fminf(1.57f, G.birdVel / 900.0f));

        G.pipeTimer += dt;
        if(G.pipeTimer >= PIPE_SPAWN_INT) {
            G.pipeTimer = 0;
            float minY = H * 0.25f;
            float maxY = H - groundH - H*0.25f;
            float gapY = minY + (float)rand()/RAND_MAX * (maxY - minY);
            G.pipes.push_back({W + PIPE_W, gapY, false});
        }

        float bx = W * BIRD_X_RATIO;
        float by = G.birdY;

        for(int i=(int)G.pipes.size()-1; i>=0; i--) {
            G.pipes[i].x -= PIPE_SPEED * dt;
            if(!G.pipes[i].scored && G.pipes[i].x + PIPE_W < bx) {
                G.pipes[i].scored = true;
                G.score++;
                if(G.score > G.highScore) G.highScore = G.score;
            }
            if(G.pipes[i].x < -PIPE_W - 20) {
                G.pipes.erase(G.pipes.begin()+i);
                continue;
            }
            // Collision
            float px = G.pipes[i].x, py = G.pipes[i].gapY;
            if(bx+BIRD_R > px && bx-BIRD_R < px+PIPE_W) {
                if(by-BIRD_R < py-PIPE_GAP/2 || by+BIRD_R > py+PIPE_GAP/2) {
                    die(); return;
                }
            }
        }

        if(by + BIRD_R >= H - groundH || by - BIRD_R <= 0) { die(); return; }
    }
    else if(G.state == DEAD) {
        G.deadTimer  += dt;
        G.birdVel    += GRAVITY * dt;
        G.birdY      += G.birdVel * dt;
        G.birdY       = fminf(G.birdY, G.H*(1-0.10f) - BIRD_R);
        G.birdAngle   = 1.57f;
        if(G.flashAlpha > 0) G.flashAlpha -= dt * 3.0f;
    }
}

static void onTap() {
    switch(G.state) {
        case WAITING:
            G.state   = PLAYING;
            G.birdVel = JUMP_FORCE;
            break;
        case PLAYING:
            G.birdVel = JUMP_FORCE;
            break;
        case DEAD:
            if(G.deadTimer > 0.5f) resetGame();
            break;
    }
}

// ── JNI surface lifecycle ─────────────────────────────────────────────────────
static ANativeWindow* window = nullptr;
static int64_t lastTime = 0;

static int64_t nowNs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec*1000000000LL + ts.tv_nsec;
}

extern "C" {

JNIEXPORT void JNICALL
Java_com_flappy_bird_GameView_nativeInit(JNIEnv*, jobject) {
    srand((unsigned)time(nullptr));
}

JNIEXPORT void JNICALL
Java_com_flappy_bird_GameView_nativeSurfaceCreated(JNIEnv* env, jobject, jobject surface) {
    window = ANativeWindow_fromSurface(env, surface);

    EGLint attribs[] = {
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_BLUE_SIZE,8, EGL_GREEN_SIZE,8, EGL_RED_SIZE,8,
        EGL_NONE
    };
    EGLint numConfigs; EGLConfig config;
    eglDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(eglDisplay, nullptr, nullptr);
    eglChooseConfig(eglDisplay, attribs, &config, 1, &numConfigs);

    EGLint ctxAttribs[] = { EGL_CONTEXT_CLIENT_VERSION,2, EGL_NONE };
    eglContext = eglCreateContext(eglDisplay, config, EGL_NO_CONTEXT, ctxAttribs);
    eglSurface = eglCreateWindowSurface(eglDisplay, config, window, nullptr);
    eglMakeCurrent(eglDisplay, eglSurface, eglSurface, eglContext);

    initGL();
    lastTime = nowNs();
}

JNIEXPORT void JNICALL
Java_com_flappy_bird_GameView_nativeSurfaceChanged(JNIEnv*, jobject, jint w, jint h) {
    G.W = (float)w;
    G.H = (float)h;
    resetGame();
}

JNIEXPORT void JNICALL
Java_com_flappy_bird_GameView_nativeDrawFrame(JNIEnv*, jobject) {
    int64_t now = nowNs();
    float dt = (float)((now - lastTime) / 1e9);
    lastTime = now;
    if(dt > 0.05f) dt = 0.05f;

    update(dt);
    render();
    eglSwapBuffers(eglDisplay, eglSurface);
}

JNIEXPORT void JNICALL
Java_com_flappy_bird_GameView_nativeSurfaceDestroyed(JNIEnv*, jobject) {
    if(eglDisplay != EGL_NO_DISPLAY) {
        eglMakeCurrent(eglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglDestroyContext(eglDisplay, eglContext);
        eglDestroySurface(eglDisplay, eglSurface);
        eglTerminate(eglDisplay);
    }
    if(window) { ANativeWindow_release(window); window=nullptr; }
    eglDisplay = EGL_NO_DISPLAY;
    eglContext  = EGL_NO_CONTEXT;
    eglSurface  = EGL_NO_SURFACE;
}

JNIEXPORT void JNICALL
Java_com_flappy_bird_GameView_nativeOnTap(JNIEnv*, jobject) {
    onTap();
}

JNIEXPORT jstring JNICALL
Java_com_flappy_bird_GameView_nativeGetStateLabel(JNIEnv* env, jobject) {
    const char* label = "";
    if(G.state == WAITING)             label = "TAP TO START";
    else if(G.state == DEAD && G.deadTimer > 0.5f) label = "TAP TO RETRY";
    return env->NewStringUTF(label);
}

} // extern "C"
