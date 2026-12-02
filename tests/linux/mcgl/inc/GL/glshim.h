#ifndef SHIM_GL_H
#define SHIM_GL_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef unsigned int GLenum, GLuint, GLbitfield; typedef int GLint, GLsizei; typedef float GLfloat; typedef double GLdouble;
typedef unsigned char GLboolean, GLubyte;
#define GL_ALPHA_TEST 0xBC0
#define GL_AMBIENT 0x1200
#define GL_AMBIENT_AND_DIFFUSE 0x1602
#define GL_BACK 0x405
#define GL_BLEND 0xBE2
#define GL_CCW 0x901
#define GL_COLOR_ARRAY 0x8076
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_COLOR_MATERIAL 0xB57
#define GL_COMPILE 0x1300
#define GL_CULL_FACE 0xB44
#define GL_DEPTH_BUFFER_BIT 0x100
#define GL_DEPTH_TEST 0xB71
#define GL_DIFFUSE 0x1201
#define GL_DST_COLOR 0x306
#define GL_EXP 0x800
#define GL_FALSE 0x0
#define GL_FLOAT 0x1406
#define GL_FOG 0xB60
#define GL_FOG_COLOR 0xB66
#define GL_FOG_DENSITY 0xB62
#define GL_FOG_END 0xB64
#define GL_FOG_MODE 0xB65
#define GL_FOG_START 0xB63
#define GL_FRONT 0x404
#define GL_FRONT_AND_BACK 0x408
#define GL_GREATER 0x204
#define GL_LEQUAL 0x203
#define GL_LESS 0x201
#define GL_LIGHT0 0x4000
#define GL_LIGHTING 0xB50
#define GL_LIGHT_MODEL_AMBIENT 0xB53
#define GL_LINEAR 0x2601
#define GL_LINES 0x1
#define GL_LINE_STRIP 0x3
#define GL_MODELVIEW 0x1700
#define GL_MODELVIEW_MATRIX 0xBA6
#define GL_NEAREST 0x2600
#define GL_NICEST 0x1102
#define GL_NORMALIZE 0xBA1
#define GL_NO_ERROR 0x0
#define GL_ONE 0x1
#define GL_ONE_MINUS_SRC_ALPHA 0x303
#define GL_PERSPECTIVE_CORRECTION_HINT 0xC50
#define GL_POSITION 0x1203
#define GL_PROJECTION 0x1701
#define GL_PROJECTION_MATRIX 0xBA7
#define GL_QUADS 0x7
#define GL_RESCALE_NORMAL 0x803A
#define GL_RGBA 0x1908
#define GL_SMOOTH 0x1D01
#define GL_SRC_ALPHA 0x302
#define GL_SRC_COLOR 0x300
#define GL_TEXTURE_2D 0xDE1
#define GL_TEXTURE_COORD_ARRAY 0x8078
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TRUE 0x1
#define GL_UNPACK_ALIGNMENT 0xCF5
#define GL_UNSIGNED_BYTE 0x1401
#define GL_VERTEX_ARRAY 0x8074
void glEnable(GLenum);
void glDisable(GLenum);
void glRotatef(GLfloat, GLfloat, GLfloat, GLfloat);
void glTranslatef(GLfloat, GLfloat, GLfloat);
void glTranslated(GLdouble, GLdouble, GLdouble);
void glScalef(GLfloat, GLfloat, GLfloat);
void glBindTexture(GLenum, GLuint);
void glColor4f(GLfloat, GLfloat, GLfloat, GLfloat);
void glColor3f(GLfloat, GLfloat, GLfloat);
void glVertex3f(GLfloat, GLfloat, GLfloat);
void glVertex2f(GLfloat, GLfloat);
void glNormal3f(GLfloat, GLfloat, GLfloat);
void glTexCoord2f(GLfloat, GLfloat);
void glBlendFunc(GLenum, GLenum);
void glPushMatrix(void);
void glPopMatrix(void);
void glBegin(GLenum);
void glEnd(void);
void glLoadIdentity(void);
void glDepthMask(GLboolean);
void glColorMask(GLboolean, GLboolean, GLboolean, GLboolean);
void glCallList(GLuint);
void glMatrixMode(GLenum);
void glNewList(GLuint, GLenum);
GLuint glGenLists(GLsizei);
void glEndList(void);
void glDeleteLists(GLuint, GLsizei);
void glDepthFunc(GLenum);
void glClear(GLbitfield);
void glClearColor(GLfloat, GLfloat, GLfloat, GLfloat);
void glFogf(GLenum, GLfloat);
void glFogi(GLenum, GLint);
void glFogfv(GLenum, const GLfloat *);
void glLightfv(GLenum, GLenum, const GLfloat *);
void glLightModelfv(GLenum, const GLfloat *);
void glEnableClientState(GLenum);
void glDisableClientState(GLenum);
void glCullFace(GLenum);
void glTexParameteri(GLenum, GLenum, GLint);
void glOrtho(GLdouble, GLdouble, GLdouble, GLdouble, GLdouble, GLdouble);
void glGetFloatv(GLenum, GLfloat *);
GLenum glGetError(void);
void glColorMaterial(GLenum, GLenum);
void glViewport(GLint, GLint, GLsizei, GLsizei);
void glVertexPointer(GLint, GLenum, GLsizei, const void *);
void glTexCoordPointer(GLint, GLenum, GLsizei, const void *);
void glColorPointer(GLint, GLenum, GLsizei, const void *);
void glTexSubImage2D(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
void glTexImage2D(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
void glShadeModel(GLenum);
void glPixelStorei(GLenum, GLint);
void glLineWidth(GLfloat);
void glHint(GLenum, GLenum);
void glGenTextures(GLsizei, GLuint *);
void glFrontFace(GLenum);
void glDrawArrays(GLenum, GLint, GLsizei);
void glAlphaFunc(GLenum, GLfloat);
void glFinish(void);
void glReadPixels(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
void glFrustum(GLdouble, GLdouble, GLdouble, GLdouble, GLdouble, GLdouble);
void glMultMatrixf(const GLfloat *);
void glLoadMatrixf(const GLfloat *);
void glColor4ub(GLubyte, GLubyte, GLubyte, GLubyte);
void glColor3ub(GLubyte, GLubyte, GLubyte);
void glGetIntegerv(GLenum, GLint *);
const char *gluErrorString(GLenum e);
void gluPerspective(GLdouble fovy, GLdouble aspect, GLdouble zn, GLdouble zf);
#ifdef __cplusplus
}
#endif
#endif
