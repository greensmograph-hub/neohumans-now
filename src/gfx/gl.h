// The slice of OpenGL 3.3 core the renderer uses, declared by hand so no loader library or
// system GL header is needed. Add a function: one line in NEO_GL_FUNCS.
#pragma once
#include <cstddef>
#include <cstdint>

#if defined(_WIN32)
#define NEO_GLAPI __stdcall
#else
#define NEO_GLAPI
#endif

namespace neo::gl {

using uint = unsigned int;
using sizei = ptrdiff_t;

#define NEO_GL_FUNCS(X) \
  X(void, Enable, (uint)) X(void, Disable, (uint)) X(void, BlendFuncSeparate, (uint, uint, uint, uint)) X(void, DepthFunc, (uint)) \
  X(void, DepthMask, (uint8_t)) X(void, CullFace, (uint)) X(void, Viewport, (int, int, int, int)) X(void, ClearColor, (float, float, float, float)) \
  X(void, Clear, (uint)) X(void, PolygonOffset, (float, float)) X(uint, GetError, (void)) X(const uint8_t*, GetString, (uint)) \
  X(void, GenTextures, (int, uint*)) X(void, DeleteTextures, (int, const uint*)) X(void, BindTexture, (uint, uint)) X(void, ActiveTexture, (uint)) \
  X(void, TexImage2D, (uint, int, int, int, int, int, uint, uint, const void*)) X(void, TexSubImage2D, (uint, int, int, int, int, int, uint, uint, const void*)) \
  X(void, TexParameteri, (uint, uint, int)) X(void, PixelStorei, (uint, int)) X(void, ReadPixels, (int, int, int, int, uint, uint, void*)) \
  X(void, GenBuffers, (int, uint*)) X(void, DeleteBuffers, (int, const uint*)) X(void, BindBuffer, (uint, uint)) X(void, BindBufferBase, (uint, uint, uint)) \
  X(void, BufferData, (uint, sizei, const void*, uint)) X(void, BufferSubData, (uint, sizei, sizei, const void*)) X(void, TexBuffer, (uint, uint, uint)) \
  X(void, GenVertexArrays, (int, uint*)) X(void, DeleteVertexArrays, (int, const uint*)) X(void, BindVertexArray, (uint)) \
  X(void, EnableVertexAttribArray, (uint)) X(void, VertexAttribPointer, (uint, int, uint, uint8_t, int, const void*)) \
  X(void, VertexAttribIPointer, (uint, int, uint, int, const void*)) X(void, VertexAttribDivisor, (uint, uint)) X(void, VertexAttrib4fv, (uint, const float*)) \
  X(void, DrawArrays, (uint, int, int)) X(void, DrawArraysInstanced, (uint, int, int, int)) X(void, DrawElements, (uint, int, uint, const void*)) \
  X(void, DrawElementsInstanced, (uint, int, uint, const void*, int)) X(void, DrawElementsBaseVertex, (uint, int, uint, const void*, int)) \
  X(uint, CreateShader, (uint)) X(void, ShaderSource, (uint, int, const char* const*, const int*)) X(void, CompileShader, (uint)) \
  X(void, GetShaderiv, (uint, uint, int*)) X(void, GetShaderInfoLog, (uint, int, int*, char*)) X(uint, CreateProgram, (void)) X(void, AttachShader, (uint, uint)) \
  X(void, LinkProgram, (uint)) X(void, GetProgramiv, (uint, uint, int*)) X(void, GetProgramInfoLog, (uint, int, int*, char*)) X(void, UseProgram, (uint)) X(void, DeleteShader, (uint)) \
  X(int, GetUniformLocation, (uint, const char*)) X(uint, GetUniformBlockIndex, (uint, const char*)) X(void, UniformBlockBinding, (uint, uint, uint)) \
  X(void, Uniform1i, (int, int)) X(void, Uniform1f, (int, float)) X(void, Uniform2f, (int, float, float)) X(void, Uniform4f, (int, float, float, float, float)) \
  X(void, GenFramebuffers, (int, uint*)) X(void, DeleteFramebuffers, (int, const uint*)) X(void, BindFramebuffer, (uint, uint)) X(void, FramebufferTexture2D, (uint, uint, uint, uint, int)) \
  X(uint, CheckFramebufferStatus, (uint)) X(void, BlitFramebuffer, (int, int, int, int, int, int, int, int, uint, uint)) X(void, DrawBuffer, (uint)) X(void, ReadBuffer, (uint)) X(void, Finish, (void)) \
  X(void, GenQueries, (int, uint*)) X(void, BeginQuery, (uint, uint)) X(void, EndQuery, (uint)) X(void, GetQueryObjectiv, (uint, uint, int*)) X(void, GetQueryObjectui64v, (uint, uint, uint64_t*))

#define X(ret, name, args) extern ret(NEO_GLAPI* name) args;
NEO_GL_FUNCS(X)
#undef X

// Fills in every pointer above. Returns the name of the first missing function, or null.
const char* load(void* (*proc)(const char*));

enum : uint {
  TRIANGLES = 4, LESS = 0x201, LEQUAL = 0x203, GREATER = 0x204, ONE = 1, ZERO = 0, SRC_ALPHA = 0x302, ONE_MINUS_SRC_ALPHA = 0x303,
  FRONT = 0x404, BACK = 0x405, CULL_FACE = 0xB44, DEPTH_TEST = 0xB71, BLEND = 0xBE2, SCISSOR_TEST = 0xC11, POLYGON_OFFSET_FILL = 0x8037,
  UNPACK_ALIGNMENT = 0xCF5, UNPACK_ROW_LENGTH = 0xCF2, PACK_ALIGNMENT = 0xD05, TEXTURE_2D = 0xDE1, UNSIGNED_BYTE = 0x1401, SHORT = 0x1402, UNSIGNED_SHORT = 0x1403, UNSIGNED_INT = 0x1405, FLOAT = 0x1406, BYTE = 0x1400,
  RED = 0x1903, RG = 0x8227, RG32F = 0x8230, RGB = 0x1907, RGBA = 0x1908, RGBA8 = 0x8058, R8 = 0x8229, R32F = 0x822E, RGBA32F = 0x8814, DEPTH_COMPONENT = 0x1902, DEPTH_COMPONENT24 = 0x81A6, DEPTH_COMPONENT16 = 0x81A5,
  NEAREST = 0x2600, LINEAR = 0x2601, TEXTURE_MAG_FILTER = 0x2800, TEXTURE_MIN_FILTER = 0x2801, TEXTURE_WRAP_S = 0x2802, TEXTURE_WRAP_T = 0x2803, CLAMP_TO_EDGE = 0x812F,
  TEXTURE_COMPARE_MODE = 0x884C, TEXTURE_COMPARE_FUNC = 0x884D, COMPARE_REF_TO_TEXTURE = 0x884E, TEXTURE0 = 0x84C0, TEXTURE_BUFFER = 0x8C2A,
  ARRAY_BUFFER = 0x8892, ELEMENT_ARRAY_BUFFER = 0x8893, UNIFORM_BUFFER = 0x8A11, STREAM_DRAW = 0x88E0, STATIC_DRAW = 0x88E4, DYNAMIC_DRAW = 0x88E8,
  FRAGMENT_SHADER = 0x8B30, VERTEX_SHADER = 0x8B31, COMPILE_STATUS = 0x8B81, LINK_STATUS = 0x8B82, FRAMEBUFFER = 0x8D40, READ_FRAMEBUFFER = 0x8CA8, DRAW_FRAMEBUFFER = 0x8CA9,
  COLOR_ATTACHMENT0 = 0x8CE0, DEPTH_ATTACHMENT = 0x8D00, FRAMEBUFFER_COMPLETE = 0x8CD5, COLOR_BUFFER_BIT = 0x4000, DEPTH_BUFFER_BIT = 0x100, TIME_ELAPSED = 0x88BF, QUERY_RESULT = 0x8866, QUERY_RESULT_AVAILABLE = 0x8867, RENDERER = 0x1F01, VERSION = 0x1F02
};

}  // namespace neo::gl
