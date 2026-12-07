// 仅用于本机链接验证，不参与 Android 构建
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <sys/types.h>
#include "GLES2/gl2.h"
#include "EGL/egl.h"
int __android_log_print(int, const char*, const char*, ...) { return 0; }
int __system_property_get(const char*, char* dst) { if (dst) dst[0]=0; return 0; }
EGLBoolean eglQuerySurface(EGLDisplay, EGLSurface, EGLint, EGLint* v) { if(v)*v=1920; return 1; }
void glViewport(GLint,GLint,GLsizei,GLsizei){}
void glDisable(GLenum){} void glEnable(GLenum){}
GLboolean glIsEnabled(GLenum){return 0;}
void glBlendFunc(GLenum,GLenum){} void glBlendFuncSeparate(GLenum,GLenum,GLenum,GLenum){}
GLuint glCreateShader(GLenum){return 1;}
void glShaderSource(GLuint,GLsizei,const char* const*,const GLint*){}
void glCompileShader(GLuint){} void glGetShaderiv(GLuint,GLenum,GLint* v){if(v)*v=1;}
void glGetShaderInfoLog(GLuint,GLsizei,GLsizei*,char*){}
GLuint glCreateProgram(){return 1;} void glAttachShader(GLuint,GLuint){} void glLinkProgram(GLuint){}
void glGetProgramiv(GLuint,GLenum,GLint* v){if(v)*v=1;}
void glGetProgramInfoLog(GLuint,GLsizei,GLsizei*,char*){}
void glDeleteShader(GLuint){} void glDeleteProgram(GLuint){} void glUseProgram(GLuint){}
GLint glGetAttribLocation(GLuint,const char*){return 0;}
GLint glGetUniformLocation(GLuint,const char*){return 0;}
void glUniform1i(GLint,GLint){}
void glGenBuffers(GLsizei,GLuint*){} void glBindBuffer(GLenum,GLuint){}
void glBufferData(GLenum,GLsizeiptr,const void*,GLenum){}
void glDeleteBuffers(GLsizei,const GLuint*){}
void glEnableVertexAttribArray(GLuint){} void glDisableVertexAttribArray(GLuint){}
void glVertexAttribPointer(GLuint,GLint,GLenum,GLboolean,GLsizei,const void*){}
void glDrawArrays(GLenum,GLint,GLsizei){}
void glGenTextures(GLsizei,GLuint*){} void glBindTexture(GLenum,GLuint){}
void glTexImage2D(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*){}
void glTexParameteri(GLenum,GLenum,GLint){}
void glDeleteTextures(GLsizei,const GLuint*){}
void glActiveTexture(GLenum){} void glGetIntegerv(GLenum,GLint* v){if(v)*v=0;}
void glPixelStorei(GLenum,GLint){} void glBindFramebuffer(GLenum,GLuint){}
