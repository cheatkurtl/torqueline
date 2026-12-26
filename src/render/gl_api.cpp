// Generated together with gl_api.h
#include "gl_api.h"
#include "core/util.h"
#include "platform/platform.h"

namespace tl {
void(TL_GLAPI* glActiveTexture)(uint);
void(TL_GLAPI* glAttachShader)(uint, uint);
void(TL_GLAPI* glBeginQuery)(uint, uint);
void(TL_GLAPI* glBindAttribLocation)(uint, uint, const char*);
void(TL_GLAPI* glBindBuffer)(uint, uint);
void(TL_GLAPI* glBindBufferBase)(uint, uint, uint);
void(TL_GLAPI* glBindFramebuffer)(uint, uint);
void(TL_GLAPI* glBindTexture)(uint, uint);
void(TL_GLAPI* glBindVertexArray)(uint);
void(TL_GLAPI* glBlendEquation)(uint);
void(TL_GLAPI* glBlendFunc)(uint, uint);
void(TL_GLAPI* glBlendFuncSeparate)(uint, uint, uint, uint);
void(TL_GLAPI* glBlitFramebuffer)(int, int, int, int, int, int, int, int, uint, uint);
void(TL_GLAPI* glBufferData)(uint, std::ptrdiff_t, const void*, uint);
void(TL_GLAPI* glBufferSubData)(uint, std::ptrdiff_t, std::ptrdiff_t, const void*);
uint(TL_GLAPI* glCheckFramebufferStatus)(uint);
void(TL_GLAPI* glClear)(uint);
void(TL_GLAPI* glClearColor)(float, float, float, float);
void(TL_GLAPI* glClearDepth)(double);
void(TL_GLAPI* glColorMask)(uchar, uchar, uchar, uchar);
void(TL_GLAPI* glCompileShader)(uint);
uint(TL_GLAPI* glCreateProgram)();
uint(TL_GLAPI* glCreateShader)(uint);
void(TL_GLAPI* glCullFace)(uint);
void(TL_GLAPI* glDeleteBuffers)(int, const uint*);
void(TL_GLAPI* glDeleteFramebuffers)(int, const uint*);
void(TL_GLAPI* glDeleteProgram)(uint);
void(TL_GLAPI* glDeleteShader)(uint);
void(TL_GLAPI* glDeleteTextures)(int, const uint*);
void(TL_GLAPI* glDeleteVertexArrays)(int, const uint*);
void(TL_GLAPI* glDepthFunc)(uint);
void(TL_GLAPI* glDepthMask)(uchar);
void(TL_GLAPI* glDisable)(uint);
void(TL_GLAPI* glDrawArrays)(uint, int, int);
void(TL_GLAPI* glDrawArraysInstanced)(uint, int, int, int);
void(TL_GLAPI* glDrawBuffers)(int, const uint*);
void(TL_GLAPI* glDrawElements)(uint, int, uint, const void*);
void(TL_GLAPI* glDrawElementsInstanced)(uint, int, uint, const void*, int);
void(TL_GLAPI* glDrawElementsInstancedBaseVertex)(uint, int, uint, const void*, int, int);
void(TL_GLAPI* glEnable)(uint);
void(TL_GLAPI* glEnableVertexAttribArray)(uint);
void(TL_GLAPI* glEndQuery)(uint);
void(TL_GLAPI* glFinish)();
void(TL_GLAPI* glFramebufferTexture2D)(uint, uint, uint, uint, int);
void(TL_GLAPI* glFramebufferTextureLayer)(uint, uint, uint, int, int);
void(TL_GLAPI* glGenBuffers)(int, uint*);
void(TL_GLAPI* glGenFramebuffers)(int, uint*);
void(TL_GLAPI* glGenQueries)(int, uint*);
void(TL_GLAPI* glGenTextures)(int, uint*);
void(TL_GLAPI* glGenVertexArrays)(int, uint*);
void(TL_GLAPI* glGenerateMipmap)(uint);
uint(TL_GLAPI* glGetError)();
void(TL_GLAPI* glGetFloatv)(uint, float*);
void(TL_GLAPI* glGetIntegerv)(uint, int*);
void(TL_GLAPI* glGetProgramInfoLog)(uint, int, int*, char*);
void(TL_GLAPI* glGetProgramiv)(uint, uint, int*);
void(TL_GLAPI* glGetQueryObjectiv)(uint, uint, int*);
void(TL_GLAPI* glGetQueryObjectui64v)(uint, uint, uint64_t*);
void(TL_GLAPI* glGetShaderInfoLog)(uint, int, int*, char*);
void(TL_GLAPI* glGetShaderiv)(uint, uint, int*);
const uchar*(TL_GLAPI* glGetString)(uint);
const uchar*(TL_GLAPI* glGetStringi)(uint, uint);
uint(TL_GLAPI* glGetUniformBlockIndex)(uint, const char*);
int(TL_GLAPI* glGetUniformLocation)(uint, const char*);
void(TL_GLAPI* glLinkProgram)(uint);
void*(TL_GLAPI* glMapBufferRange)(uint, std::ptrdiff_t, std::ptrdiff_t, uint);
void(TL_GLAPI* glPixelStorei)(uint, int);
void(TL_GLAPI* glPolygonOffset)(float, float);
void(TL_GLAPI* glReadBuffer)(uint);
void(TL_GLAPI* glReadPixels)(int, int, int, int, uint, uint, void*);
void(TL_GLAPI* glScissor)(int, int, int, int);
void(TL_GLAPI* glShaderSource)(uint, int, const char* const*, const int*);
void(TL_GLAPI* glTexImage2D)(uint, int, int, int, int, int, uint, uint, const void*);
void(TL_GLAPI* glTexImage3D)(uint, int, int, int, int, int, int, uint, uint, const void*);
void(TL_GLAPI* glTexParameterf)(uint, uint, float);
void(TL_GLAPI* glTexParameterfv)(uint, uint, const float*);
void(TL_GLAPI* glTexParameteri)(uint, uint, int);
void(TL_GLAPI* glTexSubImage2D)(uint, int, int, int, int, int, uint, uint, const void*);
void(TL_GLAPI* glTexSubImage3D)(uint, int, int, int, int, int, int, int, uint, uint, const void*);
void(TL_GLAPI* glUniform1f)(int, float);
void(TL_GLAPI* glUniform1i)(int, int);
void(TL_GLAPI* glUniform2f)(int, float, float);
void(TL_GLAPI* glUniform3f)(int, float, float, float);
void(TL_GLAPI* glUniform4f)(int, float, float, float, float);
void(TL_GLAPI* glUniform4fv)(int, int, const float*);
void(TL_GLAPI* glUniformBlockBinding)(uint, uint, uint);
void(TL_GLAPI* glUniformMatrix4fv)(int, int, uchar, const float*);
uchar(TL_GLAPI* glUnmapBuffer)(uint);
void(TL_GLAPI* glUseProgram)(uint);
void(TL_GLAPI* glVertexAttribDivisor)(uint, uint);
void(TL_GLAPI* glVertexAttribIPointer)(uint, int, uint, int, const void*);
void(TL_GLAPI* glVertexAttribPointer)(uint, int, uint, uchar, int, const void*);
void(TL_GLAPI* glViewport)(int, int, int, int);
void(TL_GLAPI* glGetProgramBinary)(uint, int, int*, uint*, void*);
void(TL_GLAPI* glProgramBinary)(uint, uint, const void*, int);
void(TL_GLAPI* glProgramParameteri)(uint, uint, int);
void(TL_GLAPI* glDebugMessageCallback)(GLDebugProc, const void*);

bool glLoad() {
    bool ok = true;
    glActiveTexture = (decltype(glActiveTexture))platGL("glActiveTexture");
    if (!glActiveTexture) {
        logf("missing glActiveTexture");
        ok = false;
    }
    glAttachShader = (decltype(glAttachShader))platGL("glAttachShader");
    if (!glAttachShader) {
        logf("missing glAttachShader");
        ok = false;
    }
    glBeginQuery = (decltype(glBeginQuery))platGL("glBeginQuery");
    if (!glBeginQuery) {
        logf("missing glBeginQuery");
        ok = false;
    }
    glBindAttribLocation = (decltype(glBindAttribLocation))platGL("glBindAttribLocation");
    if (!glBindAttribLocation) {
        logf("missing glBindAttribLocation");
        ok = false;
    }
    glBindBuffer = (decltype(glBindBuffer))platGL("glBindBuffer");
    if (!glBindBuffer) {
        logf("missing glBindBuffer");
        ok = false;
    }
    glBindBufferBase = (decltype(glBindBufferBase))platGL("glBindBufferBase");
    if (!glBindBufferBase) {
        logf("missing glBindBufferBase");
        ok = false;
    }
    glBindFramebuffer = (decltype(glBindFramebuffer))platGL("glBindFramebuffer");
    if (!glBindFramebuffer) {
        logf("missing glBindFramebuffer");
        ok = false;
    }
    glBindTexture = (decltype(glBindTexture))platGL("glBindTexture");
    if (!glBindTexture) {
        logf("missing glBindTexture");
        ok = false;
    }
    glBindVertexArray = (decltype(glBindVertexArray))platGL("glBindVertexArray");
    if (!glBindVertexArray) {
        logf("missing glBindVertexArray");
        ok = false;
    }
    glBlendEquation = (decltype(glBlendEquation))platGL("glBlendEquation");
    if (!glBlendEquation) {
        logf("missing glBlendEquation");
        ok = false;
    }
    glBlendFunc = (decltype(glBlendFunc))platGL("glBlendFunc");
    if (!glBlendFunc) {
        logf("missing glBlendFunc");
        ok = false;
    }
    glBlendFuncSeparate = (decltype(glBlendFuncSeparate))platGL("glBlendFuncSeparate");
    if (!glBlendFuncSeparate) {
        logf("missing glBlendFuncSeparate");
        ok = false;
    }
    glBlitFramebuffer = (decltype(glBlitFramebuffer))platGL("glBlitFramebuffer");
    if (!glBlitFramebuffer) {
        logf("missing glBlitFramebuffer");
        ok = false;
    }
    glBufferData = (decltype(glBufferData))platGL("glBufferData");
    if (!glBufferData) {
        logf("missing glBufferData");
        ok = false;
    }
    glBufferSubData = (decltype(glBufferSubData))platGL("glBufferSubData");
    if (!glBufferSubData) {
        logf("missing glBufferSubData");
        ok = false;
    }
    glCheckFramebufferStatus = (decltype(glCheckFramebufferStatus))platGL("glCheckFramebufferStatus");
    if (!glCheckFramebufferStatus) {
        logf("missing glCheckFramebufferStatus");
        ok = false;
    }
    glClear = (decltype(glClear))platGL("glClear");
    if (!glClear) {
        logf("missing glClear");
        ok = false;
    }
    glClearColor = (decltype(glClearColor))platGL("glClearColor");
    if (!glClearColor) {
        logf("missing glClearColor");
        ok = false;
    }
    glClearDepth = (decltype(glClearDepth))platGL("glClearDepth");
    if (!glClearDepth) {
        logf("missing glClearDepth");
        ok = false;
    }
    glColorMask = (decltype(glColorMask))platGL("glColorMask");
    if (!glColorMask) {
        logf("missing glColorMask");
        ok = false;
    }
    glCompileShader = (decltype(glCompileShader))platGL("glCompileShader");
    if (!glCompileShader) {
        logf("missing glCompileShader");
        ok = false;
    }
    glCreateProgram = (decltype(glCreateProgram))platGL("glCreateProgram");
    if (!glCreateProgram) {
        logf("missing glCreateProgram");
        ok = false;
    }
    glCreateShader = (decltype(glCreateShader))platGL("glCreateShader");
    if (!glCreateShader) {
        logf("missing glCreateShader");
        ok = false;
    }
    glCullFace = (decltype(glCullFace))platGL("glCullFace");
    if (!glCullFace) {
        logf("missing glCullFace");
        ok = false;
    }
    glDeleteBuffers = (decltype(glDeleteBuffers))platGL("glDeleteBuffers");
    if (!glDeleteBuffers) {
        logf("missing glDeleteBuffers");
        ok = false;
    }
    glDeleteFramebuffers = (decltype(glDeleteFramebuffers))platGL("glDeleteFramebuffers");
    if (!glDeleteFramebuffers) {
        logf("missing glDeleteFramebuffers");
        ok = false;
    }
    glDeleteProgram = (decltype(glDeleteProgram))platGL("glDeleteProgram");
    if (!glDeleteProgram) {
        logf("missing glDeleteProgram");
        ok = false;
    }
    glDeleteShader = (decltype(glDeleteShader))platGL("glDeleteShader");
    if (!glDeleteShader) {
        logf("missing glDeleteShader");
        ok = false;
    }
    glDeleteTextures = (decltype(glDeleteTextures))platGL("glDeleteTextures");
    if (!glDeleteTextures) {
        logf("missing glDeleteTextures");
        ok = false;
    }
    glDeleteVertexArrays = (decltype(glDeleteVertexArrays))platGL("glDeleteVertexArrays");
    if (!glDeleteVertexArrays) {
        logf("missing glDeleteVertexArrays");
        ok = false;
    }
    glDepthFunc = (decltype(glDepthFunc))platGL("glDepthFunc");
    if (!glDepthFunc) {
        logf("missing glDepthFunc");
        ok = false;
    }
    glDepthMask = (decltype(glDepthMask))platGL("glDepthMask");
    if (!glDepthMask) {
        logf("missing glDepthMask");
        ok = false;
    }
    glDisable = (decltype(glDisable))platGL("glDisable");
    if (!glDisable) {
        logf("missing glDisable");
        ok = false;
    }
    glDrawArrays = (decltype(glDrawArrays))platGL("glDrawArrays");
    if (!glDrawArrays) {
        logf("missing glDrawArrays");
        ok = false;
    }
    glDrawArraysInstanced = (decltype(glDrawArraysInstanced))platGL("glDrawArraysInstanced");
    if (!glDrawArraysInstanced) {
        logf("missing glDrawArraysInstanced");
        ok = false;
    }
    glDrawBuffers = (decltype(glDrawBuffers))platGL("glDrawBuffers");
    if (!glDrawBuffers) {
        logf("missing glDrawBuffers");
        ok = false;
    }
    glDrawElements = (decltype(glDrawElements))platGL("glDrawElements");
    if (!glDrawElements) {
        logf("missing glDrawElements");
        ok = false;
    }
    glDrawElementsInstanced = (decltype(glDrawElementsInstanced))platGL("glDrawElementsInstanced");
    if (!glDrawElementsInstanced) {
        logf("missing glDrawElementsInstanced");
        ok = false;
    }
    glDrawElementsInstancedBaseVertex = (decltype(glDrawElementsInstancedBaseVertex))platGL("glDrawElementsInstancedBaseVertex");
    if (!glDrawElementsInstancedBaseVertex) {
        logf("missing glDrawElementsInstancedBaseVertex");
        ok = false;
    }
    glEnable = (decltype(glEnable))platGL("glEnable");
    if (!glEnable) {
        logf("missing glEnable");
        ok = false;
    }
    glEnableVertexAttribArray = (decltype(glEnableVertexAttribArray))platGL("glEnableVertexAttribArray");
    if (!glEnableVertexAttribArray) {
        logf("missing glEnableVertexAttribArray");
        ok = false;
    }
    glEndQuery = (decltype(glEndQuery))platGL("glEndQuery");
    if (!glEndQuery) {
        logf("missing glEndQuery");
        ok = false;
    }
    glFinish = (decltype(glFinish))platGL("glFinish");
    if (!glFinish) {
        logf("missing glFinish");
        ok = false;
    }
    glFramebufferTexture2D = (decltype(glFramebufferTexture2D))platGL("glFramebufferTexture2D");
    if (!glFramebufferTexture2D) {
        logf("missing glFramebufferTexture2D");
        ok = false;
    }
    glFramebufferTextureLayer = (decltype(glFramebufferTextureLayer))platGL("glFramebufferTextureLayer");
    if (!glFramebufferTextureLayer) {
        logf("missing glFramebufferTextureLayer");
        ok = false;
    }
    glGenBuffers = (decltype(glGenBuffers))platGL("glGenBuffers");
    if (!glGenBuffers) {
        logf("missing glGenBuffers");
        ok = false;
    }
    glGenFramebuffers = (decltype(glGenFramebuffers))platGL("glGenFramebuffers");
    if (!glGenFramebuffers) {
        logf("missing glGenFramebuffers");
        ok = false;
    }
    glGenQueries = (decltype(glGenQueries))platGL("glGenQueries");
    if (!glGenQueries) {
        logf("missing glGenQueries");
        ok = false;
    }
    glGenTextures = (decltype(glGenTextures))platGL("glGenTextures");
    if (!glGenTextures) {
        logf("missing glGenTextures");
        ok = false;
    }
    glGenVertexArrays = (decltype(glGenVertexArrays))platGL("glGenVertexArrays");
    if (!glGenVertexArrays) {
        logf("missing glGenVertexArrays");
        ok = false;
    }
    glGenerateMipmap = (decltype(glGenerateMipmap))platGL("glGenerateMipmap");
    if (!glGenerateMipmap) {
        logf("missing glGenerateMipmap");
        ok = false;
    }
    glGetError = (decltype(glGetError))platGL("glGetError");
    if (!glGetError) {
        logf("missing glGetError");
        ok = false;
    }
    glGetFloatv = (decltype(glGetFloatv))platGL("glGetFloatv");
    if (!glGetFloatv) {
        logf("missing glGetFloatv");
        ok = false;
    }
    glGetIntegerv = (decltype(glGetIntegerv))platGL("glGetIntegerv");
    if (!glGetIntegerv) {
        logf("missing glGetIntegerv");
        ok = false;
    }
    glGetProgramInfoLog = (decltype(glGetProgramInfoLog))platGL("glGetProgramInfoLog");
    if (!glGetProgramInfoLog) {
        logf("missing glGetProgramInfoLog");
        ok = false;
    }
    glGetProgramiv = (decltype(glGetProgramiv))platGL("glGetProgramiv");
    if (!glGetProgramiv) {
        logf("missing glGetProgramiv");
        ok = false;
    }
    glGetQueryObjectiv = (decltype(glGetQueryObjectiv))platGL("glGetQueryObjectiv");
    if (!glGetQueryObjectiv) {
        logf("missing glGetQueryObjectiv");
        ok = false;
    }
    glGetQueryObjectui64v = (decltype(glGetQueryObjectui64v))platGL("glGetQueryObjectui64v");
    if (!glGetQueryObjectui64v) {
        logf("missing glGetQueryObjectui64v");
        ok = false;
    }
    glGetShaderInfoLog = (decltype(glGetShaderInfoLog))platGL("glGetShaderInfoLog");
    if (!glGetShaderInfoLog) {
        logf("missing glGetShaderInfoLog");
        ok = false;
    }
    glGetShaderiv = (decltype(glGetShaderiv))platGL("glGetShaderiv");
    if (!glGetShaderiv) {
        logf("missing glGetShaderiv");
        ok = false;
    }
    glGetString = (decltype(glGetString))platGL("glGetString");
    if (!glGetString) {
        logf("missing glGetString");
        ok = false;
    }
    glGetStringi = (decltype(glGetStringi))platGL("glGetStringi");
    if (!glGetStringi) {
        logf("missing glGetStringi");
        ok = false;
    }
    glGetUniformBlockIndex = (decltype(glGetUniformBlockIndex))platGL("glGetUniformBlockIndex");
    if (!glGetUniformBlockIndex) {
        logf("missing glGetUniformBlockIndex");
        ok = false;
    }
    glGetUniformLocation = (decltype(glGetUniformLocation))platGL("glGetUniformLocation");
    if (!glGetUniformLocation) {
        logf("missing glGetUniformLocation");
        ok = false;
    }
    glLinkProgram = (decltype(glLinkProgram))platGL("glLinkProgram");
    if (!glLinkProgram) {
        logf("missing glLinkProgram");
        ok = false;
    }
    glMapBufferRange = (decltype(glMapBufferRange))platGL("glMapBufferRange");
    if (!glMapBufferRange) {
        logf("missing glMapBufferRange");
        ok = false;
    }
    glPixelStorei = (decltype(glPixelStorei))platGL("glPixelStorei");
    if (!glPixelStorei) {
        logf("missing glPixelStorei");
        ok = false;
    }
    glPolygonOffset = (decltype(glPolygonOffset))platGL("glPolygonOffset");
    if (!glPolygonOffset) {
        logf("missing glPolygonOffset");
        ok = false;
    }
    glReadBuffer = (decltype(glReadBuffer))platGL("glReadBuffer");
    if (!glReadBuffer) {
        logf("missing glReadBuffer");
        ok = false;
    }
    glReadPixels = (decltype(glReadPixels))platGL("glReadPixels");
    if (!glReadPixels) {
        logf("missing glReadPixels");
        ok = false;
    }
    glScissor = (decltype(glScissor))platGL("glScissor");
    if (!glScissor) {
        logf("missing glScissor");
        ok = false;
    }
    glShaderSource = (decltype(glShaderSource))platGL("glShaderSource");
    if (!glShaderSource) {
        logf("missing glShaderSource");
        ok = false;
    }
    glTexImage2D = (decltype(glTexImage2D))platGL("glTexImage2D");
    if (!glTexImage2D) {
        logf("missing glTexImage2D");
        ok = false;
    }
    glTexImage3D = (decltype(glTexImage3D))platGL("glTexImage3D");
    if (!glTexImage3D) {
        logf("missing glTexImage3D");
        ok = false;
    }
    glTexParameterf = (decltype(glTexParameterf))platGL("glTexParameterf");
    if (!glTexParameterf) {
        logf("missing glTexParameterf");
        ok = false;
    }
    glTexParameterfv = (decltype(glTexParameterfv))platGL("glTexParameterfv");
    if (!glTexParameterfv) {
        logf("missing glTexParameterfv");
        ok = false;
    }
    glTexParameteri = (decltype(glTexParameteri))platGL("glTexParameteri");
    if (!glTexParameteri) {
        logf("missing glTexParameteri");
        ok = false;
    }
    glTexSubImage2D = (decltype(glTexSubImage2D))platGL("glTexSubImage2D");
    if (!glTexSubImage2D) {
        logf("missing glTexSubImage2D");
        ok = false;
    }
    glTexSubImage3D = (decltype(glTexSubImage3D))platGL("glTexSubImage3D");
    if (!glTexSubImage3D) {
        logf("missing glTexSubImage3D");
        ok = false;
    }
    glUniform1f = (decltype(glUniform1f))platGL("glUniform1f");
    if (!glUniform1f) {
        logf("missing glUniform1f");
        ok = false;
    }
    glUniform1i = (decltype(glUniform1i))platGL("glUniform1i");
    if (!glUniform1i) {
        logf("missing glUniform1i");
        ok = false;
    }
    glUniform2f = (decltype(glUniform2f))platGL("glUniform2f");
    if (!glUniform2f) {
        logf("missing glUniform2f");
        ok = false;
    }
    glUniform3f = (decltype(glUniform3f))platGL("glUniform3f");
    if (!glUniform3f) {
        logf("missing glUniform3f");
        ok = false;
    }
    glUniform4f = (decltype(glUniform4f))platGL("glUniform4f");
    if (!glUniform4f) {
        logf("missing glUniform4f");
        ok = false;
    }
    glUniform4fv = (decltype(glUniform4fv))platGL("glUniform4fv");
    if (!glUniform4fv) {
        logf("missing glUniform4fv");
        ok = false;
    }
    glUniformBlockBinding = (decltype(glUniformBlockBinding))platGL("glUniformBlockBinding");
    if (!glUniformBlockBinding) {
        logf("missing glUniformBlockBinding");
        ok = false;
    }
    glUniformMatrix4fv = (decltype(glUniformMatrix4fv))platGL("glUniformMatrix4fv");
    if (!glUniformMatrix4fv) {
        logf("missing glUniformMatrix4fv");
        ok = false;
    }
    glUnmapBuffer = (decltype(glUnmapBuffer))platGL("glUnmapBuffer");
    if (!glUnmapBuffer) {
        logf("missing glUnmapBuffer");
        ok = false;
    }
    glUseProgram = (decltype(glUseProgram))platGL("glUseProgram");
    if (!glUseProgram) {
        logf("missing glUseProgram");
        ok = false;
    }
    glVertexAttribDivisor = (decltype(glVertexAttribDivisor))platGL("glVertexAttribDivisor");
    if (!glVertexAttribDivisor) {
        logf("missing glVertexAttribDivisor");
        ok = false;
    }
    glVertexAttribIPointer = (decltype(glVertexAttribIPointer))platGL("glVertexAttribIPointer");
    if (!glVertexAttribIPointer) {
        logf("missing glVertexAttribIPointer");
        ok = false;
    }
    glVertexAttribPointer = (decltype(glVertexAttribPointer))platGL("glVertexAttribPointer");
    if (!glVertexAttribPointer) {
        logf("missing glVertexAttribPointer");
        ok = false;
    }
    glViewport = (decltype(glViewport))platGL("glViewport");
    if (!glViewport) {
        logf("missing glViewport");
        ok = false;
    }
    glGetProgramBinary = (decltype(glGetProgramBinary))platGL("glGetProgramBinary");
    glProgramBinary = (decltype(glProgramBinary))platGL("glProgramBinary");
    glProgramParameteri = (decltype(glProgramParameteri))platGL("glProgramParameteri");
    glDebugMessageCallback = (decltype(glDebugMessageCallback))platGL("glDebugMessageCallback");
    return ok;
}
} // namespace tl
