#pragma once
#include <cstdint>
#include <cstddef>
typedef unsigned int GLuint; typedef int GLint; typedef int GLsizei; typedef unsigned int GLenum;
typedef unsigned char GLboolean; typedef unsigned char GLubyte; typedef float GLfloat;
typedef ptrdiff_t GLsizeiptr; typedef ptrdiff_t GLintptr;
#define GL_TRIANGLES 0x0004
#define GL_FLOAT 0x1406
#define GL_FALSE 0
#define GL_TRUE 1
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE0 0x84C0
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_NEAREST 0x2600
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_ALPHA 0x1906
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_ARRAY_BUFFER 0x8892
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_STREAM_DRAW 0x88E0
#define GL_BLEND 0x0BE2
#define GL_DEPTH_TEST 0x0B71
#define GL_CULL_FACE 0x0B44
#define GL_SCISSOR_TEST 0x0C11
#define GL_STENCIL_TEST 0x0B90
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_VIEWPORT 0x0BA2
#define GL_CURRENT_PROGRAM 0x8B8D
#define GL_ACTIVE_TEXTURE 0x84E0
#define GL_TEXTURE_BINDING_2D 0x8069
#define GL_ARRAY_BUFFER_BINDING 0x8894
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#define GL_BLEND_SRC_RGB 0x80C9
#define GL_BLEND_DST_RGB 0x80C8
#define GL_BLEND_SRC_ALPHA 0x80CB
#define GL_BLEND_DST_ALPHA 0x80CA
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_FRAMEBUFFER 0x8D40
void glViewport(GLint,GLint,GLsizei,GLsizei);
void glDisable(GLenum); void glEnable(GLenum);
GLboolean glIsEnabled(GLenum);
void glBlendFunc(GLenum,GLenum); void glBlendFuncSeparate(GLenum,GLenum,GLenum,GLenum);
GLuint glCreateShader(GLenum); void glShaderSource(GLuint,GLsizei,const char* const*,const GLint*);
void glCompileShader(GLuint); void glGetShaderiv(GLuint,GLenum,GLint*);
void glGetShaderInfoLog(GLuint,GLsizei,GLsizei*,char*);
GLuint glCreateProgram(); void glAttachShader(GLuint,GLuint); void glLinkProgram(GLuint);
void glGetProgramiv(GLuint,GLenum,GLint*); void glGetProgramInfoLog(GLuint,GLsizei,GLsizei*,char*);
void glDeleteShader(GLuint); void glDeleteProgram(GLuint); void glUseProgram(GLuint);
GLint glGetAttribLocation(GLuint,const char*); GLint glGetUniformLocation(GLuint,const char*);
void glUniform1i(GLint,GLint);
void glGenBuffers(GLsizei,GLuint*); void glBindBuffer(GLenum,GLuint);
void glBufferData(GLenum,GLsizeiptr,const void*,GLenum);
void glDeleteBuffers(GLsizei,const GLuint*);
void glEnableVertexAttribArray(GLuint); void glDisableVertexAttribArray(GLuint);
void glVertexAttribPointer(GLuint,GLint,GLenum,GLboolean,GLsizei,const void*);
void glDrawArrays(GLenum,GLint,GLsizei);
void glGenTextures(GLsizei,GLuint*); void glBindTexture(GLenum,GLuint);
void glTexImage2D(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*);
void glTexParameteri(GLenum,GLenum,GLint);
void glDeleteTextures(GLsizei,const GLuint*);
void glActiveTexture(GLenum); void glGetIntegerv(GLenum,GLint*);
void glPixelStorei(GLenum,GLint);
void glBindFramebuffer(GLenum,GLuint);
