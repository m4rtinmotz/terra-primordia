#include "gl.h"

namespace glfn {
#define TP_DEF(ret, name, args) PFN_##name name = nullptr;
TP_GL_FUNCS(TP_DEF)
#undef TP_DEF
}

const char* tpLoadGL(TpGLProc (*getProc)(const char*)) {
#define TP_LOAD(ret, name, args) \
  glfn::name = (glfn::PFN_##name)getProc(#name); \
  if (!glfn::name) return #name;
  TP_GL_FUNCS(TP_LOAD)
#undef TP_LOAD
  return "";
}
