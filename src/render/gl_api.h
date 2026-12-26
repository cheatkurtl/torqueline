// Minimal OpenGL 3.3 core API, loaded at run time. Generated once; no system GL headers are used.
#pragma once
#include <cstddef>
#include <cstdint>

namespace tl {
using uint = unsigned int;
using uchar = unsigned char;
#ifdef _WIN32
#define TL_GLAPI __stdcall
#else
#define TL_GLAPI
#endif
using GLDebugProc = void(TL_GLAPI*)(uint, uint, uint, uint, int, const char*, const void*);

enum : uint {
    GL_POINTS = 0x0,
    GL_LINES = 0x1,
    GL_TRIANGLES = 0x4,
    GL_TRIANGLE_STRIP = 0x5,
    GL_DEPTH_BUFFER_BIT = 0x100,
    GL_COLOR_BUFFER_BIT = 0x4000,
    GL_NEVER = 0x200,
    GL_LESS = 0x201,
    GL_EQUAL = 0x202,
    GL_LEQUAL = 0x203,
    GL_GREATER = 0x204,
    GL_GEQUAL = 0x206,
    GL_ALWAYS = 0x207,
    GL_SRC_ALPHA = 0x302,
    GL_ONE_MINUS_SRC_ALPHA = 0x303,
    GL_FRONT = 0x404,
    GL_BACK = 0x405,
    GL_CULL_FACE = 0xb44,
    GL_DEPTH_TEST = 0xb71,
    GL_BLEND = 0xbe2,
    GL_SCISSOR_TEST = 0xc11,
    GL_TEXTURE_2D = 0xde1,
    GL_UNSIGNED_BYTE = 0x1401,
    GL_SHORT = 0x1402,
    GL_UNSIGNED_SHORT = 0x1403,
    GL_INT = 0x1404,
    GL_UNSIGNED_INT = 0x1405,
    GL_FLOAT = 0x1406,
    GL_HALF_FLOAT = 0x140b,
    GL_DEPTH_COMPONENT = 0x1902,
    GL_RED = 0x1903,
    GL_RGB = 0x1907,
    GL_RGBA = 0x1908,
    GL_VENDOR = 0x1f00,
    GL_RENDERER = 0x1f01,
    GL_VERSION = 0x1f02,
    GL_NEAREST = 0x2600,
    GL_LINEAR = 0x2601,
    GL_LINEAR_MIPMAP_LINEAR = 0x2703,
    GL_TEXTURE_MAG_FILTER = 0x2800,
    GL_TEXTURE_MIN_FILTER = 0x2801,
    GL_TEXTURE_WRAP_S = 0x2802,
    GL_TEXTURE_WRAP_T = 0x2803,
    GL_REPEAT = 0x2901,
    GL_POLYGON_OFFSET_FILL = 0x8037,
    GL_RGBA8 = 0x8058,
    GL_TEXTURE_BORDER_COLOR = 0x1004,
    GL_CLAMP_TO_BORDER = 0x812d,
    GL_CLAMP_TO_EDGE = 0x812f,
    GL_TEXTURE_MAX_LEVEL = 0x813d,
    GL_TEXTURE_BASE_LEVEL = 0x813c,
    GL_DEPTH_COMPONENT24 = 0x81a6,
    GL_RG = 0x8227,
    GL_R8 = 0x8229,
    GL_RG8 = 0x822b,
    GL_R16F = 0x822d,
    GL_R32F = 0x822e,
    GL_RG16F = 0x822f,
    GL_TEXTURE0 = 0x84c0,
    GL_TEXTURE_MAX_ANISOTROPY = 0x84fe,
    GL_RGBA16F = 0x881a,
    GL_RGB8 = 0x8051,
    GL_TEXTURE_COMPARE_MODE = 0x884c,
    GL_TEXTURE_COMPARE_FUNC = 0x884d,
    GL_COMPARE_REF_TO_TEXTURE = 0x884e,
    GL_QUERY_RESULT = 0x8866,
    GL_QUERY_RESULT_AVAILABLE = 0x8867,
    GL_ARRAY_BUFFER = 0x8892,
    GL_ELEMENT_ARRAY_BUFFER = 0x8893,
    GL_STREAM_DRAW = 0x88e0,
    GL_STATIC_DRAW = 0x88e4,
    GL_DYNAMIC_DRAW = 0x88e8,
    GL_PIXEL_PACK_BUFFER = 0x88eb,
    GL_PIXEL_UNPACK_BUFFER = 0x88ec,
    GL_UNIFORM_BUFFER = 0x8a11,
    GL_FRAGMENT_SHADER = 0x8b30,
    GL_VERTEX_SHADER = 0x8b31,
    GL_COMPILE_STATUS = 0x8b81,
    GL_LINK_STATUS = 0x8b82,
    GL_INFO_LOG_LENGTH = 0x8b84,
    GL_TEXTURE_2D_ARRAY = 0x8c1a,
    GL_R11F_G11F_B10F = 0x8c3a,
    GL_SRGB8_ALPHA8 = 0x8c43,
    GL_READ_FRAMEBUFFER = 0x8ca8,
    GL_DRAW_FRAMEBUFFER = 0x8ca9,
    GL_FRAMEBUFFER_COMPLETE = 0x8cd5,
    GL_COLOR_ATTACHMENT0 = 0x8ce0,
    GL_DEPTH_ATTACHMENT = 0x8d00,
    GL_FRAMEBUFFER = 0x8d40,
    GL_RG16_SNORM = 0x8f99,
    GL_TIME_ELAPSED = 0x88bf,
    GL_NUM_EXTENSIONS = 0x821d,
    GL_EXTENSIONS = 0x1f03,
    GL_PROGRAM_BINARY_LENGTH = 0x8741,
    GL_PROGRAM_BINARY_RETRIEVABLE_HINT = 0x8257,
    GL_NUM_PROGRAM_BINARY_FORMATS = 0x87fe,
    GL_MAP_WRITE_BIT = 0x2,
    GL_MAP_INVALIDATE_RANGE_BIT = 0x4,
    GL_MAP_INVALIDATE_BUFFER_BIT = 0x8,
    GL_MAP_UNSYNCHRONIZED_BIT = 0x20,
    GL_MAX_TEXTURE_SIZE = 0xd33,
    GL_PROGRAM_POINT_SIZE = 0x8642,
    GL_UNPACK_ALIGNMENT = 0xcf5,
    GL_PACK_ALIGNMENT = 0xd05,
    GL_DEBUG_OUTPUT = 0x92e0,
    GL_ONE = 0x1,
    GL_ZERO = 0x0,
    GL_NONE = 0x0,
    GL_TEXTURE_CUBE_MAP_SEAMLESS = 0x884f,
    GL_FRAMEBUFFER_SRGB = 0x8db9,
    GL_DEPTH_CLAMP = 0x864f
};

extern void(TL_GLAPI* glActiveTexture)(uint);
extern void(TL_GLAPI* glAttachShader)(uint, uint);
extern void(TL_GLAPI* glBeginQuery)(uint, uint);
extern void(TL_GLAPI* glBindAttribLocation)(uint, uint, const char*);
extern void(TL_GLAPI* glBindBuffer)(uint, uint);
extern void(TL_GLAPI* glBindBufferBase)(uint, uint, uint);
extern void(TL_GLAPI* glBindFramebuffer)(uint, uint);
extern void(TL_GLAPI* glBindTexture)(uint, uint);
extern void(TL_GLAPI* glBindVertexArray)(uint);
extern void(TL_GLAPI* glBlendEquation)(uint);
extern void(TL_GLAPI* glBlendFunc)(uint, uint);
extern void(TL_GLAPI* glBlendFuncSeparate)(uint, uint, uint, uint);
extern void(TL_GLAPI* glBlitFramebuffer)(int, int, int, int, int, int, int, int, uint, uint);
extern void(TL_GLAPI* glBufferData)(uint, std::ptrdiff_t, const void*, uint);
extern void(TL_GLAPI* glBufferSubData)(uint, std::ptrdiff_t, std::ptrdiff_t, const void*);
extern uint(TL_GLAPI* glCheckFramebufferStatus)(uint);
extern void(TL_GLAPI* glClear)(uint);
extern void(TL_GLAPI* glClearColor)(float, float, float, float);
extern void(TL_GLAPI* glClearDepth)(double);
extern void(TL_GLAPI* glColorMask)(uchar, uchar, uchar, uchar);
extern void(TL_GLAPI* glCompileShader)(uint);
extern uint(TL_GLAPI* glCreateProgram)();
extern uint(TL_GLAPI* glCreateShader)(uint);
extern void(TL_GLAPI* glCullFace)(uint);
extern void(TL_GLAPI* glDeleteBuffers)(int, const uint*);
extern void(TL_GLAPI* glDeleteFramebuffers)(int, const uint*);
extern void(TL_GLAPI* glDeleteProgram)(uint);
extern void(TL_GLAPI* glDeleteShader)(uint);
extern void(TL_GLAPI* glDeleteTextures)(int, const uint*);
extern void(TL_GLAPI* glDeleteVertexArrays)(int, const uint*);
extern void(TL_GLAPI* glDepthFunc)(uint);
extern void(TL_GLAPI* glDepthMask)(uchar);
extern void(TL_GLAPI* glDisable)(uint);
extern void(TL_GLAPI* glDrawArrays)(uint, int, int);
extern void(TL_GLAPI* glDrawArraysInstanced)(uint, int, int, int);
extern void(TL_GLAPI* glDrawBuffers)(int, const uint*);
extern void(TL_GLAPI* glDrawElements)(uint, int, uint, const void*);
extern void(TL_GLAPI* glDrawElementsInstanced)(uint, int, uint, const void*, int);
extern void(TL_GLAPI* glDrawElementsInstancedBaseVertex)(uint, int, uint, const void*, int, int);
extern void(TL_GLAPI* glEnable)(uint);
extern void(TL_GLAPI* glEnableVertexAttribArray)(uint);
extern void(TL_GLAPI* glEndQuery)(uint);
extern void(TL_GLAPI* glFinish)();
extern void(TL_GLAPI* glFramebufferTexture2D)(uint, uint, uint, uint, int);
extern void(TL_GLAPI* glFramebufferTextureLayer)(uint, uint, uint, int, int);
extern void(TL_GLAPI* glGenBuffers)(int, uint*);
extern void(TL_GLAPI* glGenFramebuffers)(int, uint*);
extern void(TL_GLAPI* glGenQueries)(int, uint*);
extern void(TL_GLAPI* glGenTextures)(int, uint*);
extern void(TL_GLAPI* glGenVertexArrays)(int, uint*);
extern void(TL_GLAPI* glGenerateMipmap)(uint);
extern uint(TL_GLAPI* glGetError)();
extern void(TL_GLAPI* glGetFloatv)(uint, float*);
extern void(TL_GLAPI* glGetIntegerv)(uint, int*);
extern void(TL_GLAPI* glGetProgramInfoLog)(uint, int, int*, char*);
extern void(TL_GLAPI* glGetProgramiv)(uint, uint, int*);
extern void(TL_GLAPI* glGetQueryObjectiv)(uint, uint, int*);
extern void(TL_GLAPI* glGetQueryObjectui64v)(uint, uint, uint64_t*);
extern void(TL_GLAPI* glGetShaderInfoLog)(uint, int, int*, char*);
extern void(TL_GLAPI* glGetShaderiv)(uint, uint, int*);
extern const uchar*(TL_GLAPI* glGetString)(uint);
extern const uchar*(TL_GLAPI* glGetStringi)(uint, uint);
extern uint(TL_GLAPI* glGetUniformBlockIndex)(uint, const char*);
extern int(TL_GLAPI* glGetUniformLocation)(uint, const char*);
extern void(TL_GLAPI* glLinkProgram)(uint);
extern void*(TL_GLAPI* glMapBufferRange)(uint, std::ptrdiff_t, std::ptrdiff_t, uint);
extern void(TL_GLAPI* glPixelStorei)(uint, int);
extern void(TL_GLAPI* glPolygonOffset)(float, float);
extern void(TL_GLAPI* glReadBuffer)(uint);
extern void(TL_GLAPI* glReadPixels)(int, int, int, int, uint, uint, void*);
extern void(TL_GLAPI* glScissor)(int, int, int, int);
extern void(TL_GLAPI* glShaderSource)(uint, int, const char* const*, const int*);
extern void(TL_GLAPI* glTexImage2D)(uint, int, int, int, int, int, uint, uint, const void*);
extern void(TL_GLAPI* glTexImage3D)(uint, int, int, int, int, int, int, uint, uint, const void*);
extern void(TL_GLAPI* glTexParameterf)(uint, uint, float);
extern void(TL_GLAPI* glTexParameterfv)(uint, uint, const float*);
extern void(TL_GLAPI* glTexParameteri)(uint, uint, int);
extern void(TL_GLAPI* glTexSubImage2D)(uint, int, int, int, int, int, uint, uint, const void*);
extern void(TL_GLAPI* glTexSubImage3D)(uint, int, int, int, int, int, int, int, uint, uint, const void*);
extern void(TL_GLAPI* glUniform1f)(int, float);
extern void(TL_GLAPI* glUniform1i)(int, int);
extern void(TL_GLAPI* glUniform2f)(int, float, float);
extern void(TL_GLAPI* glUniform3f)(int, float, float, float);
extern void(TL_GLAPI* glUniform4f)(int, float, float, float, float);
extern void(TL_GLAPI* glUniform4fv)(int, int, const float*);
extern void(TL_GLAPI* glUniformBlockBinding)(uint, uint, uint);
extern void(TL_GLAPI* glUniformMatrix4fv)(int, int, uchar, const float*);
extern uchar(TL_GLAPI* glUnmapBuffer)(uint);
extern void(TL_GLAPI* glUseProgram)(uint);
extern void(TL_GLAPI* glVertexAttribDivisor)(uint, uint);
extern void(TL_GLAPI* glVertexAttribIPointer)(uint, int, uint, int, const void*);
extern void(TL_GLAPI* glVertexAttribPointer)(uint, int, uint, uchar, int, const void*);
extern void(TL_GLAPI* glViewport)(int, int, int, int);
extern void(TL_GLAPI* glGetProgramBinary)(uint, int, int*, uint*, void*);
extern void(TL_GLAPI* glProgramBinary)(uint, uint, const void*, int);
extern void(TL_GLAPI* glProgramParameteri)(uint, uint, int);
extern void(TL_GLAPI* glDebugMessageCallback)(GLDebugProc, const void*);
bool glLoad();
} // namespace tl
