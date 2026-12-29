// OpenGL headers. Android and the desktop test build use OpenGL ES 3.0; the
// Windows and Linux game (NS_DESKTOP_GL) uses OpenGL 3.3 core through glad,
// with the same shaders (see compile() in gfx.cpp).
#pragma once
#include <cstddef>  // offsetof, for vertex layouts
#if defined(NS_DESKTOP_GL)
#include <glad/gl.h>
#else
#include <GLES3/gl3.h>
#endif
#ifndef GL_RGBA16F
#define GL_RGBA16F 0x881A
#endif
