/*

*************************************************************************

ArmageTron -- Just another Tron Lightcycle Game in 3D.
Copyright (C) 2000  Manuel Moos (manuel@moosnet.de)

**************************************************************************

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

***************************************************************************

*/

// Broadcast client: multiview window on a second monitor. See gMultiview.h.

#include "aa_config.h"

#ifndef DEDICATED

#include "gMultiview.h"
#include "rScreen.h"
#include "rGL.h"
#include "tSysTime.h"

#include <SDL_syswm.h>

#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <algorithm>
#include <cstring>

extern SDL_GLContext sr_glcontext;

namespace gmv
{
namespace
{
SDL_Window *   sg_win = NULL;
SDL_GLContext  sg_ctx = NULL;
SDL_Window *   sg_ownerWin = NULL;
SDL_GLContext  sg_ownerCtx = NULL;

// canvas shared with the presenter
std::mutex sg_mutex;
std::condition_variable sg_cv;
std::vector< unsigned char > sg_canvas;
int sg_cw = 0, sg_ch = 0;
int sg_canvasGen = 0;              // bumped when the canvas is reallocated
struct Dirty { int x, y, w, h; };
std::vector< Dirty > sg_dirty;
bool sg_quit = false;
bool sg_kick = false;

std::thread sg_thread;
std::atomic< bool > sg_threaded( false );
std::atomic< int > sg_winW( 1 ), sg_winH( 1 );   // window size in points, for mouse mapping

// presenter state (owned by whoever draws: worker, or the game thread as fallback)
GLuint sg_tex = 0;
int sg_texW = 0, sg_texH = 0, sg_texGen = -1;

// focus juggling (same approach as the old second-monitor window)
bool   sg_wantFocusBack = false;
bool   sg_focusLossHeld = false;
bool   sg_mainFocusSwallowed = false;
bool   sg_passFocusEvent = false;
double sg_heldFocusLossTime = 0;
double sg_suppressFocusUntil = 0;
SDL_Event sg_heldFocusLoss;

int Pot( int v ){ int p = 1; while( p < v ) p <<= 1; return p; }

void RestoreMainContext()
{
    if( sr_screen && sr_glcontext ) SDL_GL_MakeCurrent( sr_screen, sr_glcontext );
}

// letterbox rectangle of the canvas inside a window of ww x wh
void Letterbox( int ww, int wh, int cw, int ch, float & x, float & y, float & w, float & h )
{
    if( cw <= 0 || ch <= 0 || ww <= 0 || wh <= 0 ) { x = y = 0; w = float( ww ); h = float( wh ); return; }
    float s = std::min( float( ww ) / cw, float( wh ) / ch );
    w = cw * s; h = ch * s;
    x = ( ww - w ) * .5f; y = ( wh - h ) * .5f;
}

// uploads pending regions and draws one frame; call with the window's context current
void Present()
{
    int cw, ch, gen;
    std::vector< Dirty > dirty;
    {
        std::unique_lock< std::mutex > lock( sg_mutex );
        cw = sg_cw; ch = sg_ch; gen = sg_canvasGen;
        if( cw > 0 && ch > 0 )
        {
            if( sg_tex == 0 ) glGenTextures( 1, &sg_tex );
            glBindTexture( GL_TEXTURE_2D, sg_tex );
            if( sg_texGen != gen || sg_texW < cw || sg_texH < ch )
            {
                sg_texW = Pot( cw ); sg_texH = Pot( ch ); sg_texGen = gen;
                std::vector< unsigned char > zero( size_t( sg_texW ) * sg_texH * 4, 0 );
                glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
                glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
                glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP );
                glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP );
                glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA, sg_texW, sg_texH, 0, GL_RGBA, GL_UNSIGNED_BYTE, &zero[ 0 ] );
                sg_dirty.clear();
                Dirty all = { 0, 0, cw, ch };
                sg_dirty.push_back( all );
            }
            glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
            glPixelStorei( GL_UNPACK_ROW_LENGTH, cw );
            for( Dirty const & d: sg_dirty )
            {
                if( d.w <= 0 || d.h <= 0 ) continue;
                glTexSubImage2D( GL_TEXTURE_2D, 0, d.x, d.y, d.w, d.h, GL_RGBA, GL_UNSIGNED_BYTE,
                                 &sg_canvas[ ( size_t( d.y ) * cw + d.x ) * 4 ] );
            }
            glPixelStorei( GL_UNPACK_ROW_LENGTH, 0 );
            glPixelStorei( GL_UNPACK_ALIGNMENT, 4 );
        }
        sg_dirty.clear();
        sg_kick = false;
    }

    int pw = 0, ph = 0, ww = 1, wh = 1;
    SDL_GetWindowSize( sg_win, &ww, &wh );
#if SDL_VERSION_ATLEAST(2,0,1)
    SDL_GL_GetDrawableSize( sg_win, &pw, &ph );
#endif
    if( pw <= 0 || ph <= 0 ) { pw = ww; ph = wh; }
    sg_winW = ww; sg_winH = wh;

    glViewport( 0, 0, pw, ph );
    glDisable( GL_SCISSOR_TEST );
    glDisable( GL_DEPTH_TEST );
    glDisable( GL_BLEND );
    glClearColor( .02f, .025f, .03f, 1 );
    glClear( GL_COLOR_BUFFER_BIT );
    glMatrixMode( GL_PROJECTION );
    glLoadIdentity();
    glOrtho( 0, pw, 0, ph, -1, 1 );
    glMatrixMode( GL_MODELVIEW );
    glLoadIdentity();
    if( sg_tex && cw > 0 && ch > 0 )
    {
        float x, y, w, h;
        Letterbox( pw, ph, cw, ch, x, y, w, h );
        float u = float( cw ) / sg_texW, v = float( ch ) / sg_texH;
        glEnable( GL_TEXTURE_2D );
        glBindTexture( GL_TEXTURE_2D, sg_tex );
        glTexEnvi( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE );
        glColor4f( 1, 1, 1, 1 );
        glBegin( GL_QUADS );
        glTexCoord2f( 0, 0 ); glVertex2f( x, y );
        glTexCoord2f( u, 0 ); glVertex2f( x + w, y );
        glTexCoord2f( u, v ); glVertex2f( x + w, y + h );
        glTexCoord2f( 0, v ); glVertex2f( x, y + h );
        glEnd();
        glDisable( GL_TEXTURE_2D );
    }
    SDL_GL_SwapWindow( sg_win );
}

void Worker()
{
    if( SDL_GL_MakeCurrent( sg_win, sg_ctx ) != 0 )
    {
        sg_threaded = false;   // the game thread presents instead
        return;
    }
    SDL_GL_SetSwapInterval( 0 );
    for( ;; )
    {
        {
            std::unique_lock< std::mutex > lock( sg_mutex );
            sg_cv.wait_for( lock, std::chrono::milliseconds( 250 ), [](){ return sg_quit || sg_kick; } );
            if( sg_quit ) break;
        }
        Present();
    }
    if( sg_tex ) glDeleteTextures( 1, &sg_tex );
    sg_tex = 0; sg_texGen = -1;
    glFinish();
    SDL_GL_MakeCurrent( sg_win, NULL );
}

void StopWorker()
{
    if( sg_thread.joinable() )
    {
        {
            std::lock_guard< std::mutex > lock( sg_mutex );
            sg_quit = true;
        }
        sg_cv.notify_all();
        sg_thread.join();
    }
    sg_quit = false;
}

// if the program ends with the window still open, don't let the thread's destructor call std::terminate
struct ExitGuard
{
    ~ExitGuard()
    {
        if( !sg_thread.joinable() ) return;
        {
            std::lock_guard< std::mutex > lock( sg_mutex );
            sg_quit = true;
        }
        sg_cv.notify_all();
        sg_thread.detach();
    }
} sg_exitGuard;

#ifdef WIN32
BOOL CALLBACK MonitorEnum( HMONITOR, HDC, LPRECT r, LPARAM list )
{
    SDL_Rect rect = { r->left, r->top, r->right - r->left, r->bottom - r->top };
    reinterpret_cast< std::vector< SDL_Rect > * >( list )->push_back( rect );
    return TRUE;
}
#endif

void Monitors( std::vector< SDL_Rect > & out )
{
    out.clear();
#ifdef WIN32
    // the SDL shipped with the game only reads the monitor list at startup
    EnumDisplayMonitors( NULL, NULL, &MonitorEnum, reinterpret_cast< LPARAM >( &out ) );
    if( !out.empty() ) return;
#endif
    int n = SDL_GetNumVideoDisplays();
    for( int i = 0; i < n; ++i )
    {
        SDL_Rect r;
        if( SDL_GetDisplayBounds( i, &r ) == 0 ) out.push_back( r );
    }
}

int MonitorOf( std::vector< SDL_Rect > const & mons, SDL_Window * win )
{
    if( !win ) return -1;
    int x, y, w, h;
    SDL_GetWindowPosition( win, &x, &y );
    SDL_GetWindowSize( win, &w, &h );
    int cx = x + w / 2, cy = y + h / 2;
    for( size_t i = 0; i < mons.size(); ++i )
        if( cx >= mons[ i ].x && cx < mons[ i ].x + mons[ i ].w && cy >= mons[ i ].y && cy < mons[ i ].y + mons[ i ].h )
            return int( i );
    return -1;
}
} // namespace

bool IsOpen(){ return sg_win != NULL; }
Uint32 WindowID(){ return sg_win ? SDL_GetWindowID( sg_win ) : 0; }
bool Stale(){ return sg_win && ( sg_ownerWin != sr_screen || sg_ownerCtx != sr_glcontext ); }

bool Open( int display, bool windowed )
{
    if( sg_win ) return true;
    if( !sr_screen || !sr_glcontext ) return false;
    std::vector< SDL_Rect > mons;
    Monitors( mons );
    int n = int( mons.size() );
    int mainDisplay = MonitorOf( mons, sr_screen );
    if( mainDisplay < 0 ) mainDisplay = 0;
    int d = -1;
    if( display >= 0 && display < n ) d = display;
    else for( int i = 0; i < n; ++i ) if( i != mainDisplay ) { d = i; break; }
    if( d < 0 )
    {
        if( n == 0 ) return false;
        d = mainDisplay;
        windowed = true;   // only one monitor: a normal window on it
    }
    if( d == mainDisplay ) windowed = true;
    SDL_Rect b = mons[ d ];

    Uint32 flags = SDL_WINDOW_OPENGL;
    int x = b.x, y = b.y, w = b.w, h = b.h;
    if( windowed )
    {
        w = std::min( 1280, b.w - 80 );
        h = std::min( 760, b.h - 80 );
        x = b.x + ( b.w - w ) / 2;
        y = b.y + ( b.h - h ) / 2;
        flags |= SDL_WINDOW_RESIZABLE;
    }
    else flags |= SDL_WINDOW_BORDERLESS;
#ifdef WIN32
    flags |= SDL_WINDOW_HIDDEN;   // shown below without taking the focus
#else
    flags |= SDL_WINDOW_SHOWN;
#endif

    SDL_SetHint( SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0" );
    sg_suppressFocusUntil = tRealSysTimeFloat() + 1.5;

    RestoreMainContext();
    SDL_GL_SetAttribute( SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0 );
    sg_win = SDL_CreateWindow( "Armagetron Broadcast - Multiview", x, y, w, h, flags );
    if( !sg_win ) { RestoreMainContext(); return false; }
    sg_ctx = SDL_GL_CreateContext( sg_win );
    if( !sg_ctx )
    {
        SDL_DestroyWindow( sg_win );
        sg_win = NULL;
        RestoreMainContext();
        return false;
    }
    SDL_GL_SetSwapInterval( 0 );

#ifdef WIN32
    {
        SDL_SysWMinfo info;
        SDL_VERSION( &info.version );
        if( SDL_GetWindowWMInfo( sg_win, &info ) )
        {
            HWND hwnd = info.info.win.window;
            LONG ex = GetWindowLong( hwnd, GWL_EXSTYLE );
            SetWindowLong( hwnd, GWL_EXSTYLE, ex | WS_EX_NOACTIVATE );
            ShowWindow( hwnd, SW_SHOWNOACTIVATE );
        }
        else SDL_ShowWindow( sg_win );
    }
#endif
    SDL_GetWindowSize( sg_win, &w, &h );
    sg_winW = w; sg_winH = h;

    sg_ownerWin = sr_screen;
    sg_ownerCtx = sr_glcontext;
    // hand the context to the presenter thread; it must not be current here
    RestoreMainContext();
    sg_quit = false;
    sg_threaded = true;
    sg_thread = std::thread( &Worker );
    sg_wantFocusBack = true;

    // let the mouse reach the multiview monitor
    SDL_SetRelativeMouseMode( SDL_FALSE );
    SDL_ShowCursor( 1 );
    return true;
}

void Close()
{
    if( !sg_win ) return;
    StopWorker();
    if( !sg_threaded && sg_tex )
    {
        SDL_GL_MakeCurrent( sg_win, sg_ctx );
        glDeleteTextures( 1, &sg_tex );
        sg_tex = 0; sg_texGen = -1;
    }
    RestoreMainContext();
    if( sg_ctx ) SDL_GL_DeleteContext( sg_ctx );
    sg_ctx = NULL;
    SDL_DestroyWindow( sg_win );
    sg_win = NULL;
    sg_ownerWin = NULL;
    sg_ownerCtx = NULL;
    sg_tex = 0; sg_texGen = -1;
    RestoreMainContext();
}

void SetCanvasSize( int w, int h )
{
    std::lock_guard< std::mutex > lock( sg_mutex );
    if( w == sg_cw && h == sg_ch ) return;
    sg_cw = w; sg_ch = h;
    sg_canvas.assign( size_t( std::max( 0, w ) ) * std::max( 0, h ) * 4, 0 );
    ++sg_canvasGen;
    sg_dirty.clear();
}

int CanvasW(){ return sg_cw; }
int CanvasH(){ return sg_ch; }

unsigned char * LockCanvas()
{
    sg_mutex.lock();
    return sg_canvas.empty() ? NULL : &sg_canvas[ 0 ];
}

void UnlockCanvas( int x, int y, int w, int h )
{
    Dirty d = { x, y, w, h };
    // merge identical regions
    bool have = false;
    for( Dirty const & o: sg_dirty ) if( o.x == x && o.y == y && o.w == w && o.h == h ) have = true;
    if( !have ) sg_dirty.push_back( d );
    sg_kick = true;
    sg_mutex.unlock();
    sg_cv.notify_all();
}

bool WindowToCanvas( int mx, int my, float & cx, float & cy )
{
    int ww = sg_winW, wh = sg_winH;
    float x, y, w, h;
    Letterbox( ww, wh, sg_cw, sg_ch, x, y, w, h );
    if( w <= 0 || h <= 0 ) return false;
    // window y grows downwards; the letterbox is symmetric so the same offsets apply
    float u = ( mx - x ) / w, v = ( my - y ) / h;
    if( u < 0 || u >= 1 || v < 0 || v >= 1 ) return false;
    cx = u * sg_cw;
    cy = v * sg_ch;
    return true;
}

void Update()
{
    if( !sg_win ) return;
    double now = tRealSysTimeFloat();

    // a held-back focus loss of the game window that didn't go to us is real (alt-tab)
    if( sg_focusLossHeld && now - sg_heldFocusLossTime > .25 )
    {
        sg_focusLossHeld = false;
        if( SDL_GetKeyboardFocus() != sg_win )
        {
            sg_mainFocusSwallowed = false;
            sg_passFocusEvent = true;
            SDL_PushEvent( &sg_heldFocusLoss );
        }
    }
    if( sg_wantFocusBack && sr_screen )
    {
        sg_wantFocusBack = false;
        sg_suppressFocusUntil = now + .5;
        SDL_RaiseWindow( sr_screen );
    }
    if( !sg_threaded )
    {
        // the worker could not take the context: present from here
        static double next = 0;
        bool kick;
        {
            std::lock_guard< std::mutex > lock( sg_mutex );
            kick = sg_kick;
        }
        if( ( kick || now > next ) && SDL_GL_MakeCurrent( sg_win, sg_ctx ) == 0 )
        {
            next = now + .25;
            Present();
            RestoreMainContext();
        }
    }
}

bool Filter( SDL_Event const * e, bool & closeRequested )
{
    closeRequested = false;
    if( !sg_win ) return false;
    Uint32 cid = SDL_GetWindowID( sg_win );
    Uint32 mid = sr_screen ? SDL_GetWindowID( sr_screen ) : 0;
    double now = tRealSysTimeFloat();
    if( e->type == SDL_WINDOWEVENT )
    {
        if( e->window.windowID == cid )
        {
            switch( e->window.event )
            {
            case SDL_WINDOWEVENT_ENTER:
                SDL_SetCursor( SDL_GetDefaultCursor() );
                break;
            case SDL_WINDOWEVENT_CLOSE:
                closeRequested = true;
                break;
            case SDL_WINDOWEVENT_FOCUS_GAINED:
                sg_focusLossHeld = false;   // the game lost focus to us: not a real loss
                sg_wantFocusBack = true;
                break;
            case SDL_WINDOWEVENT_SIZE_CHANGED:
            case SDL_WINDOWEVENT_RESIZED:
            {
                int w, h;
                SDL_GetWindowSize( sg_win, &w, &h );
                sg_winW = w; sg_winH = h;
                std::lock_guard< std::mutex > lock( sg_mutex );
                sg_kick = true;
                sg_cv.notify_all();
                break;
            }
            default:
                break;
            }
            return true;
        }
        if( e->window.windowID == mid )
        {
            // focus bouncing between the game and this window must not look like
            // alt-tab to the game (that pauses local games and reloads textures)
            if( sg_passFocusEvent ) { sg_passFocusEvent = false; return false; }
            if( e->window.event == SDL_WINDOWEVENT_FOCUS_LOST )
            {
                sg_heldFocusLoss = *e;
                sg_heldFocusLossTime = now;
                sg_focusLossHeld = true;
                sg_mainFocusSwallowed = true;
                return true;
            }
            if( e->window.event == SDL_WINDOWEVENT_FOCUS_GAINED )
            {
                sg_focusLossHeld = false;
                if( sg_mainFocusSwallowed || now < sg_suppressFocusUntil )
                {
                    sg_mainFocusSwallowed = false;
                    return true;
                }
            }
        }
        return false;
    }
    if( ( e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP ) && e->button.windowID == cid )
        sg_wantFocusBack = true;
    if( ( e->type == SDL_KEYDOWN || e->type == SDL_KEYUP ) && e->key.windowID == cid )
        sg_wantFocusBack = true;   // keys still reach the game
    return false;
}
} // namespace gmv

#endif
