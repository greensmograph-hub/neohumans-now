#include "gfx/gl.h"
namespace neo::gl {
#define X(ret, name, args) ret(NEO_GLAPI* name) args = nullptr;
NEO_GL_FUNCS(X)
#undef X
const char* load(void* (*proc)(const char*)) {
#define X(ret, name, args) \
  name = reinterpret_cast<ret(NEO_GLAPI*) args>(proc("gl" #name)); \
  if (!name) return "gl" #name;
  NEO_GL_FUNCS(X)
#undef X
  return nullptr;
}
}  // namespace neo::gl
