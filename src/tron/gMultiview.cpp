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

// Broadcast client: presenter windows on other monitors (multiview, team view). See gMultiview.h.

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
// one presenter window (multiview, team view)
struct View
{
    SDL_Window *   win = NULL;
    SDL_GLContext  ctx = NULL;
    SDL_Window *   ownerWin = NULL;
    SDL_GLContext  ownerCtx = NULL;

    // canvas shared with the presenter
    std::mutex mutex;
    std::condition_variable cv;
    std::vector< unsigned char > canvas;
    int cw = 0, ch = 0;
    int canvasGen = 0;              // bumped when the canvas is reallocated
    struct Dirty { int x, y, w, h; };
    std::vector< Dirty > dirty;
    bool quit = false;
    bool kick = false;

    std::thread thread;
    std::atomic< bool > threaded{ false };
    std::atomic< int > winW{ 1 }, winH{ 1 };   // window size in points, for mouse mapping

    // presenter state (owned by whoever draws: worker, or the game thread as fallback)
    GLuint tex = 0;
    int texW = 0, texH = 0, texGen = -1;
    double nextFallback = 0;
};
View sg_views[ VIEW_COUNT ];

// focus juggling for the game window (same approach as the old second-monitor window)
bool   sg_wantFocusBack = false;
bool   sg_focusLossHeld = false;
bool   sg_mainFocusSwallowed = false;
bool   sg_passFocusEvent = false;
double sg_heldFocusLossTime = 0;
double sg_suppressFocusUntil = 0;
SDL_Event sg_heldFocusLoss;

View * Get( int v ){ return v >= 0 && v < VIEW_COUNT ? &sg_views[ v ] : NULL; }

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
void Present( View & V )
{
    int cw, ch, gen;
    {
        std::unique_lock< std::mutex > lock( V.mutex );
        cw = V.cw; ch = V.ch; gen = V.canvasGen;
        if( cw > 0 && ch > 0 )
        {
            if( V.tex == 0 ) glGenTextures( 1, &V.tex );
            glBindTexture( GL_TEXTURE_2D, V.tex );
            if( V.texGen != gen || V.texW < cw || V.texH < ch )
            {
                V.texW = Pot( cw ); V.texH = Pot( ch ); V.texGen = gen;
                std::vector< unsigned char > zero( size_t( V.texW ) * V.texH * 4, 0 );
                glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
                glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
                glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP );
                glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP );
                glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA, V.texW, V.texH, 0, GL_RGBA, GL_UNSIGNED_BYTE, &zero[ 0 ] );
                V.dirty.clear();
                View::Dirty all = { 0, 0, cw, ch };
                V.dirty.push_back( all );
            }
            glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
            glPixelStorei( GL_UNPACK_ROW_LENGTH, cw );
            for( View::Dirty const & d: V.dirty )
            {
                if( d.w <= 0 || d.h <= 0 ) continue;
                glTexSubImage2D( GL_TEXTURE_2D, 0, d.x, d.y, d.w, d.h, GL_RGBA, GL_UNSIGNED_BYTE,
                                 &V.canvas[ ( size_t( d.y ) * cw + d.x ) * 4 ] );
            }
            glPixelStorei( GL_UNPACK_ROW_LENGTH, 0 );
            glPixelStorei( GL_UNPACK_ALIGNMENT, 4 );
        }
        V.dirty.clear();
        V.kick = false;
    }

    int pw = 0, ph = 0, ww = 1, wh = 1;
    SDL_GetWindowSize( V.win, &ww, &wh );
#if SDL_VERSION_ATLEAST(2,0,1)
    SDL_GL_GetDrawableSize( V.win, &pw, &ph );
#endif
    if( pw <= 0 || ph <= 0 ) { pw = ww; ph = wh; }
    V.winW = ww; V.winH = wh;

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
    if( V.tex && cw > 0 && ch > 0 )
    {
        float x, y, w, h;
        Letterbox( pw, ph, cw, ch, x, y, w, h );
        float u = float( cw ) / V.texW, v = float( ch ) / V.texH;
        glEnable( GL_TEXTURE_2D );
        glBindTexture( GL_TEXTURE_2D, V.tex );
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
    SDL_GL_SwapWindow( V.win );
}

void Worker( View * pv )
{
    View & V = *pv;
    if( SDL_GL_MakeCurrent( V.win, V.ctx ) != 0 )
    {
        V.threaded = false;   // the game thread presents instead
        return;
    }
    SDL_GL_SetSwapInterval( 0 );
    for( ;; )
    {
        {
            std::unique_lock< std::mutex > lock( V.mutex );
            V.cv.wait_for( lock, std::chrono::milliseconds( 250 ), [ &V ](){ return V.quit || V.kick; } );
            if( V.quit ) break;
        }
        Present( V );
    }
    if( V.tex ) glDeleteTextures( 1, &V.tex );
    V.tex = 0; V.texGen = -1;
    glFinish();
    SDL_GL_MakeCurrent( V.win, NULL );
}

void StopWorker( View & V )
{
    if( V.thread.joinable() )
    {
        {
            std::lock_guard< std::mutex > lock( V.mutex );
            V.quit = true;
        }
        V.cv.notify_all();
        V.thread.join();
    }
    V.quit = false;
}

// if the program ends with a window still open, don't let the thread's destructor call std::terminate
struct ExitGuard
{
    ~ExitGuard()
    {
        for( View & V: sg_views )
        {
            if( !V.thread.joinable() ) continue;
            {
                std::lock_guard< std::mutex > lock( V.mutex );
                V.quit = true;
            }
            V.cv.notify_all();
            V.thread.detach();
        }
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

bool IsOpen( int v ){ View * V = Get( v ); return V && V->win != NULL; }
Uint32 WindowID( int v ){ View * V = Get( v ); return V && V->win ? SDL_GetWindowID( V->win ) : 0; }
bool Stale( int v ){ View * V = Get( v ); return V && V->win && ( V->ownerWin != sr_screen || V->ownerCtx != sr_glcontext ); }

int ViewOfWindow( Uint32 id )
{
    if( !id ) return -1;
    for( int v = 0; v < VIEW_COUNT; ++v ) if( sg_views[ v ].win && SDL_GetWindowID( sg_views[ v ].win ) == id ) return v;
    return -1;
}

int MonitorCount()
{
    std::vector< SDL_Rect > mons;
    Monitors( mons );
    return int( mons.size() );
}

bool Open( int v, int display, bool windowed, char const * title )
{
    View * pV = Get( v );
    if( !pV ) return false;
    View & V = *pV;
    if( V.win ) return true;
    if( !sr_screen || !sr_glcontext ) return false;
    std::vector< SDL_Rect > mons;
    Monitors( mons );
    int n = int( mons.size() );
    int mainDisplay = MonitorOf( mons, sr_screen );
    if( mainDisplay < 0 ) mainDisplay = 0;
    // monitors the other windows already use
    std::vector< int > used( 1, mainDisplay );
    for( int o = 0; o < VIEW_COUNT; ++o ) if( o != v && sg_views[ o ].win ) used.push_back( MonitorOf( mons, sg_views[ o ].win ) );
    int d = -1;
    if( display >= 0 && display < n ) d = display;
    else for( int i = 0; i < n; ++i ) if( std::find( used.begin(), used.end(), i ) == used.end() ) { d = i; break; }
    if( d < 0 )
    {
        if( n == 0 ) return false;
        d = mainDisplay;
        windowed = true;   // no free monitor: a normal window on the game's monitor
    }
    if( d == mainDisplay ) windowed = true;
    SDL_Rect b = mons[ d ];

    Uint32 flags = SDL_WINDOW_OPENGL;
    int x = b.x, y = b.y, w = b.w, h = b.h;
    if( windowed )
    {
        w = std::min( 1280, b.w - 80 );
        h = std::min( 760, b.h - 80 );
        x = b.x + ( b.w - w ) / 2 + v * 40;
        y = b.y + ( b.h - h ) / 2 + v * 40;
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
    V.win = SDL_CreateWindow( title ? title : "Armagetron Broadcast", x, y, w, h, flags );
    if( !V.win ) { RestoreMainContext(); return false; }
    V.ctx = SDL_GL_CreateContext( V.win );
    if( !V.ctx )
    {
        SDL_DestroyWindow( V.win );
        V.win = NULL;
        RestoreMainContext();
        return false;
    }
    SDL_GL_SetSwapInterval( 0 );

#ifdef WIN32
    {
        SDL_SysWMinfo info;
        SDL_VERSION( &info.version );
        if( SDL_GetWindowWMInfo( V.win, &info ) )
        {
            HWND hwnd = info.info.win.window;
            LONG ex = GetWindowLong( hwnd, GWL_EXSTYLE );
            SetWindowLong( hwnd, GWL_EXSTYLE, ex | WS_EX_NOACTIVATE );
            ShowWindow( hwnd, SW_SHOWNOACTIVATE );
        }
        else SDL_ShowWindow( V.win );
    }
#endif
    SDL_GetWindowSize( V.win, &w, &h );
    V.winW = w; V.winH = h;

    V.ownerWin = sr_screen;
    V.ownerCtx = sr_glcontext;
    // hand the context to the presenter thread; it must not be current here
    RestoreMainContext();
    V.quit = false;
    V.threaded = true;
    V.thread = std::thread( &Worker, &V );
    sg_wantFocusBack = true;

    // let the mouse reach the other monitors
    SDL_SetRelativeMouseMode( SDL_FALSE );
    SDL_ShowCursor( 1 );
    return true;
}

void Close( int v )
{
    View * pV = Get( v );
    if( !pV || !pV->win ) return;
    View & V = *pV;
    StopWorker( V );
    if( !V.threaded && V.tex )
    {
        SDL_GL_MakeCurrent( V.win, V.ctx );
        glDeleteTextures( 1, &V.tex );
        V.tex = 0; V.texGen = -1;
    }
    RestoreMainContext();
    if( V.ctx ) SDL_GL_DeleteContext( V.ctx );
    V.ctx = NULL;
    SDL_DestroyWindow( V.win );
    V.win = NULL;
    V.ownerWin = NULL;
    V.ownerCtx = NULL;
    V.tex = 0; V.texGen = -1;
    RestoreMainContext();
}

void CloseAll()
{
    for( int v = 0; v < VIEW_COUNT; ++v ) Close( v );
}

void SetCanvasSize( int v, int w, int h )
{
    View * V = Get( v );
    if( !V ) return;
    std::lock_guard< std::mutex > lock( V->mutex );
    if( w == V->cw && h == V->ch ) return;
    V->cw = w; V->ch = h;
    V->canvas.assign( size_t( std::max( 0, w ) ) * std::max( 0, h ) * 4, 0 );
    ++V->canvasGen;
    V->dirty.clear();
}

int CanvasW( int v ){ View * V = Get( v ); return V ? V->cw : 0; }
int CanvasH( int v ){ View * V = Get( v ); return V ? V->ch : 0; }

unsigned char * LockCanvas( int v )
{
    View * V = Get( v );
    if( !V ) return NULL;
    V->mutex.lock();
    return V->canvas.empty() ? NULL : &V->canvas[ 0 ];
}

void UnlockCanvas( int v, int x, int y, int w, int h )
{
    View * V = Get( v );
    if( !V ) return;
    View::Dirty d = { x, y, w, h };
    // merge identical regions
    bool have = false;
    for( View::Dirty const & o: V->dirty ) if( o.x == x && o.y == y && o.w == w && o.h == h ) have = true;
    if( !have ) V->dirty.push_back( d );
    V->kick = true;
    V->mutex.unlock();
    V->cv.notify_all();
}

bool WindowToCanvas( int v, int mx, int my, float & cx, float & cy )
{
    View * V = Get( v );
    if( !V ) return false;
    int ww = V->winW, wh = V->winH;
    float x, y, w, h;
    Letterbox( ww, wh, V->cw, V->ch, x, y, w, h );
    if( w <= 0 || h <= 0 ) return false;
    // window y grows downwards; the letterbox is symmetric so the same offsets apply
    float u = ( mx - x ) / w, vv = ( my - y ) / h;
    if( u < 0 || u >= 1 || vv < 0 || vv >= 1 ) return false;
    cx = u * V->cw;
    cy = vv * V->ch;
    return true;
}

void Update()
{
    bool any = false;
    for( View const & V: sg_views ) if( V.win ) any = true;
    if( !any ) return;
    double now = tRealSysTimeFloat();

    // a held-back focus loss of the game window that didn't go to one of ours is real (alt-tab)
    if( sg_focusLossHeld && now - sg_heldFocusLossTime > .25 )
    {
        sg_focusLossHeld = false;
        SDL_Window * kf = SDL_GetKeyboardFocus();
        bool ours = false;
        for( View const & V: sg_views ) if( V.win && kf == V.win ) ours = true;
        if( !ours )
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
    for( View & V: sg_views )
    {
        if( !V.win || V.threaded ) continue;
        // the worker could not take the context: present from here
        bool kick;
        {
            std::lock_guard< std::mutex > lock( V.mutex );
            kick = V.kick;
        }
        if( ( kick || now > V.nextFallback ) && SDL_GL_MakeCurrent( V.win, V.ctx ) == 0 )
        {
            V.nextFallback = now + .25;
            Present( V );
            RestoreMainContext();
        }
    }
}

bool Filter( SDL_Event const * e, int & closeRequested )
{
    closeRequested = -1;
    bool any = false;
    for( View const & V: sg_views ) if( V.win ) any = true;
    if( !any ) return false;
    Uint32 mid = sr_screen ? SDL_GetWindowID( sr_screen ) : 0;
    double now = tRealSysTimeFloat();
    if( e->type == SDL_WINDOWEVENT )
    {
        int v = ViewOfWindow( e->window.windowID );
        if( v >= 0 )
        {
            View & V = sg_views[ v ];
            switch( e->window.event )
            {
            case SDL_WINDOWEVENT_ENTER:
                SDL_SetCursor( SDL_GetDefaultCursor() );
                break;
            case SDL_WINDOWEVENT_CLOSE:
                closeRequested = v;
                break;
            case SDL_WINDOWEVENT_FOCUS_GAINED:
                sg_focusLossHeld = false;   // the game lost focus to us: not a real loss
                sg_wantFocusBack = true;
                break;
            case SDL_WINDOWEVENT_SIZE_CHANGED:
            case SDL_WINDOWEVENT_RESIZED:
            {
                int w, h;
                SDL_GetWindowSize( V.win, &w, &h );
                V.winW = w; V.winH = h;
                std::lock_guard< std::mutex > lock( V.mutex );
                V.kick = true;
                V.cv.notify_all();
                break;
            }
            default:
                break;
            }
            return true;
        }
        if( e->window.windowID == mid )
        {
            // focus bouncing between the game and these windows must not look like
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
    if( ( e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP ) && ViewOfWindow( e->button.windowID ) >= 0 )
        sg_wantFocusBack = true;
    if( ( e->type == SDL_KEYDOWN || e->type == SDL_KEYUP ) && ViewOfWindow( e->key.windowID ) >= 0 )
        sg_wantFocusBack = true;   // keys still reach the game
    return false;
}
} // namespace gmv

#endif
