/*
 * custom client: drawing for the second-monitor window, off the game's thread.
 *
 * The companion's drawing code still runs on the game thread (it reads the game
 * world), but every GL call it makes is only recorded into a frame buffer here.
 * A worker thread that owns the window's GL context replays the frame and swaps,
 * so the game never switches GL contexts or waits on a second buffer swap.
 *
 * Text is rasterised with FreeType on the game thread into a glyph atlas (the
 * FreeType shipped with the Windows build isn't safe to use from two threads);
 * the worker only uploads the atlas and draws textured quads.
 *
 * Include this LAST in gCompanion.cpp: it redirects the gl* calls used there.
 */

#ifndef ArmageTron_gCompanionGL_H
#define ArmageTron_gCompanionGL_H

#include "rGL.h"
#include "rSDL.h"
#include "tString.h"

namespace gcr
{
// --- recording (game thread) ---
void Begin( GLenum mode );
void End();
void Vertex2f( float x, float y );
void Color4f( float r, float g, float b, float a );
void LineWidth( float w );
void Enable( GLenum cap );
void Disable( GLenum cap );
void BlendFunc( GLenum s, GLenum d );
void Scissor( GLint x, GLint y, GLsizei w, GLsizei h );
void Viewport( GLint x, GLint y, GLsizei w, GLsizei h );
void MatrixMode( GLenum m );
void LoadIdentity();
void PushMatrix();
void PopMatrix();
void Translatef( float x, float y, float z );
void Scalef( float x, float y, float z );
void Rotatef( float a, float x, float y, float z );
void Ortho( double l, double r, double b, double t, double n, double f );
void Hint( GLenum target, GLenum mode );
void ClearColor( float r, float g, float b, float a );
void Clear( GLbitfield mask );

// --- text (game thread); px is the pixel size, metrics match FTGL texture fonts ---
bool  FontOK( int px );
float Advance( tString const & utf8, int px );
float Ascender( int px );
//! draws text in the current colour with its pen at x, baseline (y grows downwards)
void  Text( float x, float baseline, int px, tString const & utf8 );

// --- frames (game thread) ---
void BeginFrame();
void EndFrame( int w, int h );   //!< hands the recorded frame to the renderer

// --- renderer ---
//! starts drawing into win/ctx. ctx must not be current on any thread. With
//! threaded=false frames are drawn right away on the game thread (old behaviour).
bool Start( SDL_Window * win, SDL_GLContext ctx, SDL_Window * mainWin, SDL_GLContext mainCtx, bool threaded );
void Stop();                     //!< waits for the worker; afterwards ctx can be deleted
bool Running();
bool Threaded();

struct Stats
{
    float recordMs;   //!< game thread time per companion frame (record + hand-off)
    float renderMs;   //!< renderer time per frame (replay + swap)
    int   frames;     //!< frames drawn
    int   dropped;    //!< frames replaced before the renderer got to them
};
Stats GetStats();
void  AddRecordTime( float ms );
}

#ifndef GCR_NO_REDIRECT
#define glBegin        gcr::Begin
#define glEnd          gcr::End
#define glVertex2f     gcr::Vertex2f
#define glColor4f      gcr::Color4f
#define glLineWidth    gcr::LineWidth
#define glEnable       gcr::Enable
#define glDisable      gcr::Disable
#define glBlendFunc    gcr::BlendFunc
#define glScissor      gcr::Scissor
#define glViewport     gcr::Viewport
#define glMatrixMode   gcr::MatrixMode
#define glLoadIdentity gcr::LoadIdentity
#define glPushMatrix   gcr::PushMatrix
#define glPopMatrix    gcr::PopMatrix
#define glTranslatef   gcr::Translatef
#define glScalef       gcr::Scalef
#define glRotatef      gcr::Rotatef
#define glOrtho        gcr::Ortho
#define glHint         gcr::Hint
#define glClearColor   gcr::ClearColor
#define glClear        gcr::Clear
#endif

#endif
