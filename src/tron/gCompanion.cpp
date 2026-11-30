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

// Second-monitor companion window.
//
// A borderless window on another display, with its own OpenGL context that
// shares textures (fonts) with the game's context. It is redrawn right after
// the game swaps its buffers (rSysdep's post-swap hook), at most
// COMPANION_FPS times a second. Mouse clicks on it are handled here and never
// reach the game; on Windows the window can't take keyboard focus at all
// (WS_EX_NOACTIVATE), elsewhere focus is handed straight back.

#include "aa_config.h"

#ifndef DEDICATED

#include "gCompanion.h"
#include "gKeyOverlay.h"

#include "rScreen.h"
#include "rSysdep.h"
#include "rFont.h"
#include "rGL.h"
#include "rRender.h"
#include "tConfiguration.h"
#include "tSysTime.h"
#include "tString.h"
#include "tToDo.h"
#include "tColor.h"
#include "uInput.h"
#include "ePlayer.h"
#include "eTeam.h"
#include "eGrid.h"
#include "eCamera.h"
#include "eAdvWall.h"
#include "tRectangle.h"
#include "eTimer.h"
#include "nNetwork.h"
#include "gCycle.h"
#include "gWall.h"
#include "zone/zZone.h"
#include "zone/zShape.h"
#include "tDirectories.h"

#ifdef HAVE_FTGL_FTGL_H
#include <FTGL/ftgl.h>
#elif defined(HAVE_FTGL_H)
#include <ftgl.h>
#else
#include <FTGLTextureFont.h>
#endif

#include <vector>
#include <deque>
#include <functional>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <cctype>
#include <cstdlib>

#ifdef WIN32
#include <SDL_syswm.h>
#endif

// last: from here on, gl* calls are recorded and drawn by the companion's own thread
#include "gCompanionGL.h"

extern SDL_GLContext sr_glcontext;
extern std::deque< zZone * > sz_Zones;
extern void (*sr_postSwapHook)();
tString const & sg_GetMapFile();

// ---------------------------------------------------------------------------
// settings
// ---------------------------------------------------------------------------

bool sg_companionEnabled    = true;
bool sg_companionHideHudMap = true;
bool sg_companionFreeMouse  = true;
bool sg_companionWindowed   = false;
int  sg_companionDisplay    = -1;
int  sg_companionFps        = 60;

static tConfItem< bool > sg_ce ( "COMPANION_ENABLED",      sg_companionEnabled );
static tConfItem< bool > sg_chm( "COMPANION_HIDE_HUD_MAP", sg_companionHideHudMap );
static tConfItem< bool > sg_cfm( "COMPANION_FREE_MOUSE",   sg_companionFreeMouse );
static tConfItem< bool > sg_cw ( "COMPANION_WINDOWED",     sg_companionWindowed );
static tConfItem< int >  sg_cd ( "COMPANION_DISPLAY",      sg_companionDisplay );
static tConfItem< int >  sg_cf ( "COMPANION_FPS",          sg_companionFps );
// custom client v1.7: draw the window on its own thread (0 = on the game thread, like before)
bool sg_companionThreaded   = true;
static tConfItem< bool > sg_cth( "COMPANION_THREADED",     sg_companionThreaded );
bool sg_companionRoundReset = true;
bool sg_companionMapOnly = false;
static tConfItem< bool > sg_cmap( "COMPANION_MAP_ONLY",    sg_companionMapOnly );
static tConfItem< bool > sg_crr( "COMPANION_ROUND_RESET",  sg_companionRoundReset );

enum { MODE_FORT, MODE_SUMO, MODE_RACE, MODE_DM, MODE_COUNT };
enum { VIEW_ARENA, VIEW_ME, VIEW_MYBASE, VIEW_ENEMYBASE, VIEW_RING, VIEW_GOAL, VIEW_ENEMYZONE, VIEW_SPLIT };
enum { ROT_NORTH, ROT_SPAWN, ROT_HEADING, ROT_COUNT };

static char const * const sg_modeShort[ MODE_COUNT ] = { "FORT", "SUMO", "RACE", "DM" };
static char const * const sg_modeLong [ MODE_COUNT ] = { "FORTRESS", "SUMO", "RACE / TST", "DEATHMATCH" };
static char const * const sg_viewName[] = { "ARENA", "ME", "MY BASE", "ENEMY BASE", "RING", "GOAL", "ENEMY ZONE", "SPLIT" };
static char const * const sg_rotName[ ROT_COUNT ] = { "NORTH", "SPAWN", "HEADING" };
static char const * const sg_specialName[ MODE_COUNT ] = { "ENEMY ZONE ONLY", "EDGE DISTANCE", "GOAL LINE", "NEAREST ENEMY" };

#define VIEW_MAX 6
static int const sg_views[ MODE_COUNT ][ VIEW_MAX ] =
{
    { VIEW_ARENA, VIEW_ENEMYZONE, VIEW_ENEMYBASE, VIEW_MYBASE, VIEW_ME, VIEW_SPLIT },
    { VIEW_ARENA, VIEW_RING, VIEW_ME, -1, -1, -1 },
    { VIEW_ME, VIEW_GOAL, VIEW_ARENA, -1, -1, -1 },
    { VIEW_ARENA, VIEW_ME, -1, -1, -1, -1 },
};
static float const sg_zooms[] = { 1, 1.6, 2.5, 4 };
static int const sg_zoomCount = 4;

static int  sg_modeOverride = -1; // -1 = auto
static tConfItem< int > sg_cmo( "COMPANION_MODE", sg_modeOverride );

static int  sg_view   [ MODE_COUNT ] = { 0, 1, 0, 0 };
static int  sg_zoom   [ MODE_COUNT ] = { 0, 0, 2, 0 };
static int  sg_rot    [ MODE_COUNT ] = { ROT_SPAWN, ROT_SPAWN, ROT_HEADING, ROT_SPAWN };
static bool sg_names  [ MODE_COUNT ] = { true, true, false, true };
static bool sg_trails [ MODE_COUNT ] = { true, true, true, true };
static bool sg_special[ MODE_COUNT ] = { false, true, true, false };

#define COMPANION_MODE_CONF( M, P ) \
static tConfItem< int >  sg_cv##M( "COMPANION_" P "_VIEW",    sg_view[ M ] ); \
static tConfItem< int >  sg_cz##M( "COMPANION_" P "_ZOOM",    sg_zoom[ M ] ); \
static tConfItem< int >  sg_cr##M( "COMPANION_" P "_ROTATE",  sg_rot[ M ] ); \
static tConfItem< bool > sg_cn##M( "COMPANION_" P "_NAMES",   sg_names[ M ] ); \
static tConfItem< bool > sg_ct##M( "COMPANION_" P "_TRAILS",  sg_trails[ M ] ); \
static tConfItem< bool > sg_cs##M( "COMPANION_" P "_SPECIAL", sg_special[ M ] );

COMPANION_MODE_CONF( MODE_FORT, "FORT" )
COMPANION_MODE_CONF( MODE_SUMO, "SUMO" )
COMPANION_MODE_CONF( MODE_RACE, "RACE" )
COMPANION_MODE_CONF( MODE_DM,   "DM" )

// ---------------------------------------------------------------------------
// state
// ---------------------------------------------------------------------------

static SDL_Window *   sg_win = NULL;
static SDL_GLContext  sg_ctx = NULL;
static SDL_Window *   sg_ownerWin = NULL;     // main window/context we share with
static SDL_GLContext  sg_ownerCtx = NULL;
static double         sg_retryTime = 0;
static double         sg_layoutCheck = 0;
static bool           sg_borderless = false;
static double         sg_nextFrame = 0;
static double         sg_suppressFocusUntil = -1;
static bool           sg_focusLossHeld = false;      // a focus loss of the game window waits here
static bool           sg_mainFocusSwallowed = false; // the game wasn't told about the last focus loss
static bool           sg_passFocusEvent = false;     // let the next main window focus event through
static double         sg_heldFocusLossTime = 0;
static SDL_Event      sg_heldFocusLoss;
static bool           sg_wantFocusBack = false;
static SDL_Cursor *   sg_blankCursor = NULL;
static int            sg_w = 0, sg_h = 0;     // drawable size
static float          sg_ptScale = 1;         // drawable pixels per window point
static float          sg_mouseX = -1, sg_mouseY = -1;
static tString        sg_serverName;
static int            sg_detectedMode = MODE_DM;

struct gCompanionHit
{
    float x, y, w, h;
    std::function< void() > act;
};
static std::vector< gCompanionHit > sg_hits;

void sg_CompanionSetServerName( tString const & name )
{
    sg_serverName = name;
}

bool sg_CompanionActive()
{
    return sg_win != NULL;
}

bool sg_CompanionHidesHudMap()
{
    return sg_win != NULL && sg_companionHideHudMap;
}

static int sg_CurrentMode()
{
    if( sg_modeOverride >= 0 && sg_modeOverride < MODE_COUNT )
        return sg_modeOverride;
    return sg_detectedMode;
}

static int sg_ViewCount( int mode )
{
    int n = 0;
    while( n < VIEW_MAX && sg_views[ mode ][ n ] >= 0 ) ++n;
    return n;
}

static int sg_CurrentView( int mode )
{
    int n = sg_ViewCount( mode );
    int i = sg_view[ mode ];
    if( i < 0 || i >= n ) i = 0;
    return sg_views[ mode ][ i ];
}

// ---------------------------------------------------------------------------
// hotkeys
// ---------------------------------------------------------------------------

static bool sg_KeyToggle( REAL x )   { if( x > 0 ) sg_companionEnabled = !sg_companionEnabled; return true; }
static bool sg_KeyMode( REAL x )     { if( x > 0 ) { sg_modeOverride++; if( sg_modeOverride >= MODE_COUNT ) sg_modeOverride = -1; } return true; }
static bool sg_KeyView( REAL x )     { if( x > 0 ) { int m = sg_CurrentMode(); sg_view[ m ] = ( sg_view[ m ] + 1 ) % sg_ViewCount( m ); } return true; }
static bool sg_KeyZoomIn( REAL x )   { if( x > 0 ) { int m = sg_CurrentMode(); if( sg_zoom[ m ] < sg_zoomCount - 1 ) sg_zoom[ m ]++; } return true; }
static bool sg_KeyZoomOut( REAL x )  { if( x > 0 ) { int m = sg_CurrentMode(); if( sg_zoom[ m ] > 0 ) sg_zoom[ m ]--; } return true; }
static bool sg_KeyRotate( REAL x )   { if( x > 0 ) { int m = sg_CurrentMode(); sg_rot[ m ] = ( sg_rot[ m ] + 1 ) % ROT_COUNT; } return true; }
static bool sg_KeyNames( REAL x )    { if( x > 0 ) { int m = sg_CurrentMode(); sg_names[ m ] = !sg_names[ m ]; } return true; }
static bool sg_KeyMapOnly( REAL x )  { if( x > 0 ) sg_companionMapOnly = !sg_companionMapOnly; return true; }
static bool sg_KeySpecial( REAL x )  { if( x > 0 ) { int m = sg_CurrentMode(); sg_special[ m ] = !sg_special[ m ]; } return true; }

static uActionGlobal sg_actToggle ( "COMPANION_TOGGLE" );
static uActionGlobal sg_actMode   ( "COMPANION_MODE_NEXT" );
static uActionGlobal sg_actView   ( "COMPANION_VIEW_NEXT" );
static uActionGlobal sg_actZoomIn ( "COMPANION_ZOOM_IN" );
static uActionGlobal sg_actZoomOut( "COMPANION_ZOOM_OUT" );
static uActionGlobal sg_actRotate ( "COMPANION_ROTATE" );
static uActionGlobal sg_actNames  ( "COMPANION_NAMES" );
static uActionGlobal sg_actSpecial( "COMPANION_SPECIAL" );
static uActionGlobal sg_actMapOnly( "COMPANION_MAP_ONLY" );

static uActionGlobalFunc sg_afToggle ( &sg_actToggle,  &sg_KeyToggle );
static uActionGlobalFunc sg_afMode   ( &sg_actMode,    &sg_KeyMode );
static uActionGlobalFunc sg_afView   ( &sg_actView,    &sg_KeyView );
static uActionGlobalFunc sg_afZoomIn ( &sg_actZoomIn,  &sg_KeyZoomIn );
static uActionGlobalFunc sg_afZoomOut( &sg_actZoomOut, &sg_KeyZoomOut );
static uActionGlobalFunc sg_afRotate ( &sg_actRotate,  &sg_KeyRotate );
static uActionGlobalFunc sg_afNames  ( &sg_actNames,   &sg_KeyNames );
static uActionGlobalFunc sg_afSpecial( &sg_actSpecial, &sg_KeySpecial );
static uActionGlobalFunc sg_afMapOnly( &sg_actMapOnly, &sg_KeyMapOnly );

// ---------------------------------------------------------------------------
// drawing helpers (pixel coordinates, origin top left)
// ---------------------------------------------------------------------------

namespace
{

struct Col
{
    float r, g, b, a;
    Col( float r_ = 1, float g_ = 1, float b_ = 1, float a_ = 1 ): r( r_ ), g( g_ ), b( b_ ), a( a_ ) {}
    Col A( float alpha ) const { return Col( r, g, b, a * alpha ); }
    void Apply() const { glColor4f( r, g, b, a ); }
};

// palette: near-black blue, hairline borders, one cyan accent
Col const C_BG     ( .027, .035, .047 );
Col const C_PANEL  ( .047, .059, .078 );
Col const C_LINE   ( .14,  .18,  .23 );
Col const C_ACCENT ( .25,  .86,  1.0 );
Col const C_TEXT   ( .91,  .94,  .97 );
Col const C_DIM    ( .48,  .56,  .64 );
Col const C_FAINT  ( .30,  .36,  .43 );
Col const C_WARN   ( 1.0,  .42,  .34 );
Col const C_GOOD   ( .36,  .95,  .55 );

float s = 1;  // UI scale

void Ortho()
{
    glMatrixMode( GL_PROJECTION );
    glLoadIdentity();
    glOrtho( 0, sg_w, sg_h, 0, -1, 1 );
    glMatrixMode( GL_MODELVIEW );
    glLoadIdentity();
}

void Rect( float x, float y, float w, float h, Col const & c )
{
    glDisable( GL_TEXTURE_2D );
    c.Apply();
    glBegin( GL_QUADS );
    glVertex2f( x, y ); glVertex2f( x + w, y ); glVertex2f( x + w, y + h ); glVertex2f( x, y + h );
    glEnd();
}

void Frame( float x, float y, float w, float h, Col const & c, float lw = 1 )
{
    Rect( x, y, w, lw, c );
    Rect( x, y + h - lw, w, lw, c );
    Rect( x, y, lw, h, c );
    Rect( x + w - lw, y, lw, h, c );
}

void Line( float x1, float y1, float x2, float y2, Col const & c, float lw )
{
    glDisable( GL_TEXTURE_2D );
    glLineWidth( lw );
    c.Apply();
    glBegin( GL_LINES );
    glVertex2f( x1, y1 ); glVertex2f( x2, y2 );
    glEnd();
}

void Circle( float x, float y, float r, Col const & c, float lw, bool fill = false )
{
    glDisable( GL_TEXTURE_2D );
    glLineWidth( lw );
    c.Apply();
    glBegin( fill ? GL_TRIANGLE_FAN : GL_LINE_LOOP );
    if( fill ) glVertex2f( x, y );
    int n = 40;
    for( int i = 0; i <= n; ++i )
    {
        float a = i * 2 * M_PI / n;
        glVertex2f( x + r * cos( a ), y + r * sin( a ) );
    }
    glEnd();
}

// a panel: flat fill, hairline frame, short accent tick in the top left corner
void Panel( float x, float y, float w, float h )
{
    Rect( x, y, w, h, C_PANEL );
    Frame( x, y, w, h, C_LINE );
    Rect( x, y, 18 * s, 2 * s, C_ACCENT );
}

// --- text: the game's font, rasterised here and drawn by the companion's renderer ---

int FontPx( float size )
{
    return std::max( 6, int( size + .5 ) );
}

struct Segment
{
    bool colored;
    Col color;
    std::string text;
};

// splits "0xRRGGBB" colour codes out of a string
void Segments( std::string const & in, std::vector< Segment > & out )
{
    Segment cur = { false, Col(), std::string() };
    for( size_t i = 0; i < in.size(); )
    {
        if( in[ i ] == '0' && i + 7 < in.size() && in[ i + 1 ] == 'x' )
        {
            std::string code = in.substr( i + 2, 6 );
            bool hex = true;
            for( size_t k = 0; k < 6; ++k ) if( !isxdigit( (unsigned char)code[ k ] ) ) hex = false;
            if( hex || code == "RESETT" )
            {
                if( !cur.text.empty() ) out.push_back( cur );
                cur.text.clear();
                if( hex )
                {
                    long v = strtol( code.c_str(), NULL, 16 );
                    cur.colored = true;
                    cur.color = Col( ( ( v >> 16 ) & 255 ) / 255.0, ( ( v >> 8 ) & 255 ) / 255.0, ( v & 255 ) / 255.0, 1 );
                }
                else cur.colored = false;
                i += 8;
                continue;
            }
        }
        cur.text += in[ i ];
        ++i;
    }
    if( !cur.text.empty() ) out.push_back( cur );
}

float RawWidth( std::string const & str, float size )
{
    if( str.empty() ) return 0;
    return gcr::Advance( tString( str ), FontPx( size ) );
}

float TextWidth( tString const & str, float size )
{
    std::vector< Segment > segs;
    Segments( str, segs );
    float w = 0;
    for( size_t i = 0; i < segs.size(); ++i ) w += RawWidth( segs[ i ].text, size );
    return w;
}

Col Lift( rColor const & c );

// draws text with its top left (align 0), top centre (1) or top right (2) at x,y;
// colour codes in the text are honoured (brightened for the dark background)
float Text( float x, float y, float size, tString const & str, Col const & c, int align = 0, float maxWidth = 0 )
{
    int px = FontPx( size );
    if( !gcr::FontOK( px ) ) return 0;
    std::vector< Segment > segs;
    Segments( str, segs );
    float width = 0;
    for( size_t i = 0; i < segs.size(); ++i ) width += RawWidth( segs[ i ].text, size );
    if( maxWidth > 0 && width > maxWidth )
    {
        // shorten with an ellipsis, dropping the colours
        std::string base = tColoredString::RemoveColors( str.c_str() );
        int len = base.size();
        std::string cutStr;
        while( len > 1 )
        {
            --len;
            cutStr = base.substr( 0, len ) + "..";
            if( RawWidth( cutStr, size ) <= maxWidth ) break;
        }
        segs.clear();
        Segment one = { false, Col(), cutStr };
        segs.push_back( one );
        width = RawWidth( cutStr, size );
    }
    if( align == 1 ) x -= width * .5;
    else if( align == 2 ) x -= width;

    float baseline = y + gcr::Ascender( px ) * .92;
    glEnable( GL_TEXTURE_2D );
    glEnable( GL_BLEND );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    for( size_t i = 0; i < segs.size(); ++i )
    {
        Col sc = c;
        if( segs[ i ].colored )
        {
            Col l = Lift( rColor( segs[ i ].color.r, segs[ i ].color.g, segs[ i ].color.b ) );
            sc = Col( l.r, l.g, l.b, c.a );
        }
        sc.Apply();
        tString t( segs[ i ].text );
        gcr::Text( x, baseline, px, t );
        x += gcr::Advance( t, px );
    }
    glDisable( GL_TEXTURE_2D );
    return width;
}

bool Hover( float x, float y, float w, float h )
{
    return sg_mouseX >= x && sg_mouseX < x + w && sg_mouseY >= y && sg_mouseY < y + h;
}

void AddHit( float x, float y, float w, float h, std::function< void() > act )
{
    gCompanionHit hit = { x, y, w, h, act };
    sg_hits.push_back( hit );
}

Col Lift( rColor const & c )
{
    // keep dark player colours readable on the dark background
    float lum = .3 * c.r_ + .59 * c.g_ + .11 * c.b_;
    float t = lum < .55 ? ( .55 - lum ) / .55 * .75 : 0;
    return Col( c.r_ + ( 1 - c.r_ ) * t, c.g_ + ( 1 - c.g_ ) * t, c.b_ + ( 1 - c.b_ ) * t, 1 );
}

rColor TeamColor( eTeam const * team )
{
    if( !team ) return rColor( .6, .6, .6 );
    return rColor( team->R() / 15.0, team->G() / 15.0, team->B() / 15.0 );
}

// segmented control; returns height used
void Segmented( float x, float y, float w, float h, char const * label, std::vector< tString > const & items, int selected, std::function< void( int ) > pick )
{
    float lw = 74 * s;
    Text( x, y + ( h - 13 * s ) * .5, 13 * s, tString( label ), C_DIM );
    float cx = x + lw;
    float cw = ( w - lw ) / std::max( (size_t)1, items.size() );
    for( size_t i = 0; i < items.size(); ++i )
    {
        float ix = cx + i * cw;
        bool sel = (int)i == selected;
        bool hov = Hover( ix, y, cw, h );
        Rect( ix, y, cw, h, sel ? C_ACCENT.A( .14 ) : ( hov ? C_LINE.A( .5 ) : C_BG ) );
        Frame( ix, y, cw + ( i + 1 < items.size() ? 1 : 0 ), h, C_LINE );
        if( sel ) Rect( ix, y + h - 2 * s, cw, 2 * s, C_ACCENT );
        Text( ix + cw * .5, y + ( h - 13 * s ) * .5, 13 * s, items[ i ], sel ? C_ACCENT : C_TEXT, 1, cw - 6 * s );
        int idx = i;
        AddHit( ix, y, cw, h, [ pick, idx ]() { pick( idx ); } );
    }
}

// checkbox-like chip; returns width used
float Chip( float x, float y, float h, char const * label, bool on, std::function< void() > toggle )
{
    float box = 11 * s;
    float tw = TextWidth( tString( label ), 13 * s );
    float w = box + 10 * s + tw + 16 * s;
    bool hov = Hover( x, y, w, h );
    Rect( x, y, w, h, on ? C_ACCENT.A( .10 ) : ( hov ? C_LINE.A( .5 ) : C_BG ) );
    Frame( x, y, w, h, on ? C_ACCENT.A( .55 ) : C_LINE );
    float bx = x + 8 * s, by = y + ( h - box ) * .5;
    Frame( bx, by, box, box, on ? C_ACCENT : C_DIM );
    if( on ) Rect( bx + 3 * s, by + 3 * s, box - 6 * s, box - 6 * s, C_ACCENT );
    Text( bx + box + 8 * s, y + ( h - 13 * s ) * .5, 13 * s, tString( label ), on ? C_TEXT : C_DIM );
    AddHit( x, y, w, h, toggle );
    return w;
}

} // namespace

// ---------------------------------------------------------------------------
// game data
// ---------------------------------------------------------------------------

namespace
{

enum { ZONE_MINE, ZONE_ENEMY, ZONE_WIN, ZONE_DEATH, ZONE_OTHER };

struct ZoneI
{
    zZone * zone;
    zShape * shape;
    tCoord pos;
    float radius;
    rColor color;
    int kind;
    bool circle;
};

struct World
{
    bool valid;
    tCoord low, high;
    gCycle * me;           // the cycle the camera follows (may be someone else when spectating)
    eTeam * team;          // team of that cycle, or the local player's team
    bool hasSpawn;         // where that cycle started this round
    tCoord spawn;
    std::vector< ZoneI > zones;
};

void CollectZones( World & w )
{
    // Zones are read from their shapes in the game world. Online 0.2.x
    // servers (most fort servers) send bare shapes with no zone object
    // behind them, so the zone list would be empty there.
    tList< eGameObject > const & objects = eGrid::CurrentGrid()->GameObjects();
    for( int i = 0; i < objects.Len(); ++i )
    {
        zShape * shape = dynamic_cast< zShape * >( objects( i ) );
        if( !shape ) continue;
        ZoneI z;
        z.zone = NULL;
        z.shape = shape;
        z.color = shape->getColor();
        if( z.color.a_ <= 0 ) continue;
        z.circle = dynamic_cast< zShapeCircle * >( shape ) != NULL;
        z.pos = z.circle ? shape->Position() : shape->findCenter();
        z.radius = z.circle ? shape->calcBoundSq() : sqrt( fabs( shape->calcBoundSq() ) );
        if( !( z.radius > 0 ) ) continue;

        z.kind = ZONE_OTHER;
        // a zone in a team's colour is that team's fortress
        for( int t = 0; t < eTeam::teams.Len(); ++t )
        {
            eTeam * team = eTeam::teams( t );
            rColor tc = TeamColor( team );
            float d = fabs( z.color.r_ - tc.r_ ) + fabs( z.color.g_ - tc.g_ ) + fabs( z.color.b_ - tc.b_ );
            if( d < .3 )
            {
                z.kind = ( team == w.team ) ? ZONE_MINE : ZONE_ENEMY;
                break;
            }
        }
        if( z.kind == ZONE_OTHER )
        {
            rColor const & c = z.color;
            if( c.g_ > .6 && c.r_ < .45 && c.b_ < .45 ) z.kind = ZONE_WIN;
            else if( c.r_ > .6 && c.g_ < .4 && c.b_ < .4 ) z.kind = ZONE_DEATH;
        }
        w.zones.push_back( z );
    }

    // Fallback for servers that recolour their zones: if no zone has a team
    // colour, the one closest to where we spawned is ours, the others the enemy's.
    bool anyTeamZone = false;
    int candidates = 0;
    for( size_t i = 0; i < w.zones.size(); ++i )
    {
        int k = w.zones[ i ].kind;
        if( k == ZONE_MINE || k == ZONE_ENEMY ) anyTeamZone = true;
        if( k == ZONE_OTHER ) ++candidates;
    }
    if( !anyTeamZone && candidates >= 2 && w.hasSpawn )
    {
        int mine = -1;
        float best = 1E30;
        for( size_t i = 0; i < w.zones.size(); ++i )
        {
            if( w.zones[ i ].kind != ZONE_OTHER ) continue;
            float d = ( w.zones[ i ].pos - w.spawn ).Norm();
            if( d < best ) { best = d; mine = i; }
        }
        for( size_t i = 0; i < w.zones.size(); ++i )
            if( w.zones[ i ].kind == ZONE_OTHER )
                w.zones[ i ].kind = ( (int)i == mine ) ? ZONE_MINE : ZONE_ENEMY;
    }
}

void GatherWorld( World & w )
{
    w.valid = false;
    w.me = NULL;
    w.team = NULL;
    w.hasSpawn = false;
    if( !eGrid::CurrentGrid() || se_rimWalls.Len() == 0 ) return;
    tRectangle const & b = eWallRim::GetBounds();
    w.low = b.GetLow();
    w.high = b.GetHigh();
    if( !( w.high.x > w.low.x ) || !( w.high.y > w.low.y ) ) return;
    w.valid = true;

    ePlayer * lp = ePlayer::PlayerConfig( 0 );
    if( lp )
    {
        eCamera * cam = lp->cam;
        if( cam ) w.me = dynamic_cast< gCycle * >( cam->Center() );
        if( lp->netPlayer && lp->netPlayer->CurrentTeam() ) w.team = lp->netPlayer->CurrentTeam();
    }
    if( !w.team && w.me && w.me->Player() ) w.team = w.me->Player()->CurrentTeam();

    // remember where the followed cycle started (a new cycle object every round)
    static gCycle * lastMe = NULL;
    static tCoord spawnPos( 0, 0 );
    if( w.me && w.me != lastMe ) spawnPos = w.me->Position();
    lastMe = w.me;
    w.hasSpawn = w.me != NULL;
    w.spawn = spawnPos;

    CollectZones( w );
}

int DetectMode( World const & w )
{
    std::string map = sg_GetMapFile();
    std::string server = tColoredString::RemoveColors( sg_serverName.c_str() );
    std::transform( map.begin(), map.end(), map.begin(), ::tolower );
    std::transform( server.begin(), server.end(), server.begin(), ::tolower );
    char const * fort[] = { "fort", NULL };
    char const * sumo[] = { "sumo", NULL };
    char const * race[] = { "tst", "trap", "race", "maze", "tunnel", "speedrun", NULL };
    for( int pass = 0; pass < 2; ++pass )
    {
        std::string const & str = pass == 0 ? map : server;
        for( char const ** k = fort; *k; ++k ) if( str.find( *k ) != std::string::npos ) return MODE_FORT;
        for( char const ** k = sumo; *k; ++k ) if( str.find( *k ) != std::string::npos ) return MODE_SUMO;
        for( char const ** k = race; *k; ++k ) if( str.find( *k ) != std::string::npos ) return MODE_RACE;
    }
    if( w.valid )
    {
        int teamZones = 0, winZones = 0;
        float maxR = 0;
        float arena = std::max( w.high.x - w.low.x, w.high.y - w.low.y );
        for( size_t i = 0; i < w.zones.size(); ++i )
        {
            int k = w.zones[ i ].kind;
            if( k == ZONE_MINE || k == ZONE_ENEMY ) ++teamZones;
            if( k == ZONE_WIN ) ++winZones;
            maxR = std::max( maxR, w.zones[ i ].radius );
        }
        if( teamZones >= 2 ) return MODE_FORT;
        if( winZones > 0 ) return MODE_RACE;
        if( w.zones.size() == 1 && maxR * 2 > arena * .3 ) return MODE_SUMO;
    }
    return MODE_DM;
}

ZoneI const * PickZone( World const & w, int kind, tCoord const & from, bool largest = false )
{
    ZoneI const * best = NULL;
    float bestVal = 1E30;
    for( size_t i = 0; i < w.zones.size(); ++i )
    {
        ZoneI const & z = w.zones[ i ];
        if( kind >= 0 && z.kind != kind ) continue;
        float val = largest ? -z.radius : ( z.pos - from ).Norm();
        if( val < bestVal ) { bestVal = val; best = &z; }
    }
    return best;
}

} // namespace

// ---------------------------------------------------------------------------
// the map
// ---------------------------------------------------------------------------

namespace
{

struct View
{
    bool valid;
    tCoord centre;
    float span;   // world units across the smaller side of the map
    float angle;  // degrees: rotate world by this so "up" points up
};

View sg_smooth = { false, tCoord( 0, 0 ), 1, 0 };
double sg_lastViewTime = 0;
// the two halves of the split view glide on their own
View sg_smoothL = { false, tCoord( 0, 0 ), 1, 0 }, sg_smoothR = { false, tCoord( 0, 0 ), 1, 0 };
double sg_lastViewTimeL = 0, sg_lastViewTimeR = 0;

float WrapDeg( float a )
{
    while( a > 180 ) a -= 360;
    while( a < -180 ) a += 360;
    return a;
}

struct MapXf
{
    float cx, cy, k;     // map centre in pixels, pixels per world unit
    float cosA, sinA;
    tCoord c;
    void ToScreen( tCoord const & p, float & x, float & y ) const
    {
        float dx = p.x - c.x, dy = p.y - c.y;
        float rx = dx * cosA - dy * sinA;
        float ry = dx * sinA + dy * cosA;
        x = cx + rx * k;
        y = cy - ry * k;
    }
    void DirToScreen( tCoord const & d, float & x, float & y ) const
    {
        x = d.x * cosA - d.y * sinA;
        y = -( d.x * sinA + d.y * cosA );
    }
};

void DrawWalls( tList< gNetPlayerWall > & list, float alphaScale )
{
    unsigned len = list.Len();
    double currentTime = se_GameTime();
    bool limitedLength = gCycle::WallsLength() > 0;
    double wallsStayUpDelay = gCycle::WallsStayUpDelay();
    glBegin( GL_LINES );
    for( unsigned i = 0; i < len; i++ )
    {
        gNetPlayerWall * wall = list[ i ];
        gCycle * cycle = wall->Cycle();
        if( !cycle ) continue;
        double wallsLength = cycle->ThisWallsLength();
        double alpha = 1;
        if( !cycle->Alive() && wallsStayUpDelay >= 0 )
        {
            alpha -= 2 * ( currentTime - cycle->DeathTime() - wallsStayUpDelay );
            if( alpha <= 0 ) continue;
        }
        Col c = Lift( cycle->color_ );
        glColor4f( c.r, c.g, c.b, alpha * alphaScale );
        double cycleDist = cycle->GetDistance();
        double minDist = limitedLength && cycleDist > wallsLength ? cycleDist - wallsLength : 0;
        eCoord const & begPos = wall->EndPoint( 0 ), & endPos = wall->EndPoint( 1 );
        tArray< gPlayerWallCoord > & coords = wall->Coords();
        double begDist = wall->BegPos();
        double lenDist = wall->EndPos() - begDist;
        unsigned numcoords = coords.Len();
        if( numcoords < 2 || lenDist == 0 ) continue;
        bool prevDangerous = coords[ 0 ].IsDangerous;
        double prevDist = coords[ 0 ].Pos;
        if( prevDist < minDist ) prevDist = minDist;
        prevDist = ( prevDist - begDist ) / lenDist;
        for( unsigned j = 1; j < numcoords; j++ )
        {
            bool curDangerous = coords[ j ].IsDangerous;
            double curDist = coords[ j ].Pos;
            if( curDist < minDist ) curDist = minDist;
            curDist = ( curDist - begDist ) / lenDist;
            if( prevDangerous )
            {
                glVertex2f( begPos.x + prevDist * ( endPos.x - begPos.x ), begPos.y + prevDist * ( endPos.y - begPos.y ) );
                glVertex2f( begPos.x + curDist * ( endPos.x - begPos.x ), begPos.y + curDist * ( endPos.y - begPos.y ) );
            }
            prevDangerous = curDangerous;
            prevDist = curDist;
        }
    }
    glEnd();
}

void DashedLine( float x1, float y1, float x2, float y2, Col const & c, float lw )
{
    float dx = x2 - x1, dy = y2 - y1;
    float len = sqrt( dx * dx + dy * dy );
    if( len < 1 ) return;
    float dash = 8 * s, gap = 6 * s;
    glLineWidth( lw );
    c.Apply();
    glBegin( GL_LINES );
    for( float t = 0; t < len; t += dash + gap )
    {
        float t2 = std::min( len, t + dash );
        glVertex2f( x1 + dx * t / len, y1 + dy * t / len );
        glVertex2f( x1 + dx * t2 / len, y1 + dy * t2 / len );
    }
    glEnd();
}

tString Fmt1( char const * label, float v )
{
    tString r;
    r << label << int( v + .5 );
    return r;
}

void DrawMap( float x, float y, float w, float h, World const & world, int mode,
              int viewOverride, View & sg_smooth, double & sg_lastViewTime,
              tString const & title, Col const & titleColor, bool showCaption )
{
    Panel( x, y, w, h );
    if( !world.valid )
    {
        Text( x + w * .5, y + h * .5 - 10 * s, 18 * s, tString( "WAITING FOR A ROUND" ), C_DIM, 1 );
        return;
    }

    int view = viewOverride >= 0 ? viewOverride : sg_CurrentView( mode );
    float zoom = sg_zooms[ std::max( 0, std::min( sg_zoomCount - 1, sg_zoom[ mode ] ) ) ];
    tCoord arenaC = ( world.low + world.high ) * .5;
    float arenaSpan = std::max( world.high.x - world.low.x, world.high.y - world.low.y ) * 1.06;
    tCoord mePos = world.me ? tCoord( world.me->PredictPosition() ) : arenaC;

    // target view
    View target = { true, arenaC, arenaSpan, 0 };
    switch( view )
    {
    case VIEW_ME:
        target.centre = mePos;
        target.span = arenaSpan * .45;
        break;
    case VIEW_ENEMYZONE:
    {
        // the enemy fortress in the middle, with room around it to see who's coming
        ZoneI const * z = PickZone( world, ZONE_ENEMY, mePos );
        if( z ) { target.centre = z->pos; target.span = std::max( arenaSpan * .55f, z->radius * 4 ); }
        break;
    }
    case VIEW_MYBASE:
    case VIEW_ENEMYBASE:
    {
        ZoneI const * z = PickZone( world, view == VIEW_MYBASE ? ZONE_MINE : ZONE_ENEMY, mePos );
        if( z ) { target.centre = z->pos; target.span = z->radius * 2 * 1.7; }
        break;
    }
    case VIEW_RING:
    {
        ZoneI const * z = PickZone( world, -1, mePos, true );
        if( z ) { target.centre = z->pos; target.span = z->radius * 2 * 1.15; }
        break;
    }
    case VIEW_GOAL:
    {
        ZoneI const * z = PickZone( world, ZONE_WIN, mePos );
        if( z )
        {
            target.centre = ( z->pos + mePos ) * .5;
            target.span = std::max( ( z->pos - mePos ).Norm() * 1.35f, z->radius * 5 );
        }
        break;
    }
    default:
        break;
    }
    target.span = std::max( 4.0f, target.span / zoom );

    int rot = sg_rot[ mode ];
    if( world.me && rot != ROT_NORTH )
    {
        eCoord dir = rot == ROT_SPAWN ? world.me->SpawnDirection() : world.me->Direction();
        if( dir.NormSquared() > 1E-6 )
            target.angle = 90 - atan2( dir.y, dir.x ) * 180 / M_PI;
    }

    // glide to the target
    double now = tRealSysTimeFloat();
    double dt = now - sg_lastViewTime;
    sg_lastViewTime = now;
    if( !sg_smooth.valid || dt > .5 || dt < 0 )
        sg_smooth = target;
    else
    {
        float k = 1 - exp( -dt / .12 );
        if( ( target.centre - sg_smooth.centre ).Norm() > arenaSpan ) k = 1;
        sg_smooth.centre = sg_smooth.centre + ( target.centre - sg_smooth.centre ) * k;
        sg_smooth.span += ( target.span - sg_smooth.span ) * k;
        sg_smooth.angle = WrapDeg( sg_smooth.angle + WrapDeg( target.angle - sg_smooth.angle ) * k );
    }

    MapXf xf;
    xf.cx = x + w * .5;
    xf.cy = y + h * .5;
    xf.k = ( std::min( w, h ) - 8 * s ) / sg_smooth.span;
    float a = sg_smooth.angle * M_PI / 180;
    xf.cosA = cos( a );
    xf.sinA = sin( a );
    xf.c = sg_smooth.centre;

    // clip to the panel
    glEnable( GL_SCISSOR_TEST );
    glScissor( int( x + 1 ), int( sg_h - ( y + h - 1 ) ), int( w - 2 ), int( h - 2 ) );

    // world transform
    glMatrixMode( GL_MODELVIEW );
    glPushMatrix();
    glTranslatef( xf.cx, xf.cy, 0 );
    glScalef( xf.k, -xf.k, 1 );
    glRotatef( sg_smooth.angle, 0, 0, 1 );
    glTranslatef( -xf.c.x, -xf.c.y, 0 );

    // floor grid, like the game's, but faint
    {
        float spacing = 10;
        while( spacing * xf.k < 26 * s ) spacing *= 2;
        float gx0 = floor( world.low.x / spacing ) * spacing, gy0 = floor( world.low.y / spacing ) * spacing;
        glLineWidth( 1 );
        C_ACCENT.A( .06 ).Apply();
        glBegin( GL_LINES );
        for( float gx = gx0; gx <= world.high.x; gx += spacing ) { glVertex2f( gx, world.low.y ); glVertex2f( gx, world.high.y ); }
        for( float gy = gy0; gy <= world.high.y; gy += spacing ) { glVertex2f( world.low.x, gy ); glVertex2f( world.high.x, gy ); }
        glEnd();
    }

    // zones
    bool enemyOnly = mode == MODE_FORT && sg_special[ mode ] && viewOverride < 0;
    ZoneI const * onlyZone = enemyOnly ? PickZone( world, ZONE_ENEMY, mePos ) : NULL;
    for( size_t i = 0; i < world.zones.size(); ++i )
    {
        ZoneI const & z = world.zones[ i ];
        if( onlyZone && &z != onlyZone ) continue;
        Col c( z.color.r_, z.color.g_, z.color.b_, 1 );
        if( z.circle )
        {
            int n = 72;
            c.A( .10 ).Apply();
            glBegin( GL_TRIANGLE_FAN );
            glVertex2f( z.pos.x, z.pos.y );
            for( int j = 0; j <= n; ++j ) glVertex2f( z.pos.x + z.radius * cos( j * 2 * M_PI / n ), z.pos.y + z.radius * sin( j * 2 * M_PI / n ) );
            glEnd();
            glLineWidth( 2 * s );
            c.A( .9 ).Apply();
            glBegin( GL_LINE_LOOP );
            for( int j = 0; j < n; ++j ) glVertex2f( z.pos.x + z.radius * cos( j * 2 * M_PI / n ), z.pos.y + z.radius * sin( j * 2 * M_PI / n ) );
            glEnd();
        }
        else
        {
            static std::vector< tCoord > outline;
            if( z.shape->Outline2D( outline ) && outline.size() >= 2 )
            {
                glLineWidth( 2 * s );
                glColor4f( z.color.r_, z.color.g_, z.color.b_, z.color.a_ );
                glBegin( GL_LINE_LOOP );
                for( size_t j = 0; j < outline.size(); ++j ) glVertex2f( outline[ j ].x, outline[ j ].y );
                glEnd();
            }
        }
    }

    // trails
    if( sg_trails[ mode ] )
    {
        glLineWidth( 2 * s );
        DrawWalls( sg_netPlayerWallsGridded, .95 );
        DrawWalls( sg_netPlayerWalls, .95 );
    }

    // arena border
    glLineWidth( 2 * s );
    C_TEXT.A( .85 ).Apply();
    glBegin( GL_LINES );
    for( int i = se_rimWalls.Len() - 1; i >= 0; --i )
    {
        eWallRim * wall = se_rimWalls[ i ];
        eCoord b = wall->EndPoint( 0 ), e = wall->EndPoint( 1 );
        glVertex2f( b.x, b.y );
        glVertex2f( e.x, e.y );
    }
    glEnd();

    glPopMatrix();

    // mode specific overlay (in screen space)
    float mx = 0, my = 0;
    if( world.me ) xf.ToScreen( mePos, mx, my );
    if( world.me && world.me->Alive() && sg_special[ mode ] )
    {
        if( mode == MODE_SUMO )
        {
            ZoneI const * z = PickZone( world, -1, mePos, true );
            if( z )
            {
                tCoord d = mePos - z->pos;
                float dist = d.Norm();
                float edge = z->radius - dist;
                tCoord ep = dist > .01 ? z->pos + d * ( z->radius / dist ) : z->pos + tCoord( z->radius, 0 );
                float ex, ey;
                xf.ToScreen( ep, ex, ey );
                Col c = edge < z->radius * .2 ? C_WARN : C_ACCENT;
                DashedLine( mx, my, ex, ey, c.A( .8 ), 1.5 * s );
                Text( mx + 14 * s, my + 8 * s, 13 * s, Fmt1( "EDGE ", edge ), c );
            }
        }
        else if( mode == MODE_RACE )
        {
            ZoneI const * z = PickZone( world, ZONE_WIN, mePos );
            if( z )
            {
                float gx, gy;
                xf.ToScreen( z->pos, gx, gy );
                DashedLine( mx, my, gx, gy, C_GOOD.A( .8 ), 1.5 * s );
                Text( mx + 14 * s, my + 8 * s, 13 * s, Fmt1( "GOAL ", ( z->pos - mePos ).Norm() ), C_GOOD );
            }
        }
        else if( mode == MODE_DM )
        {
            gCycle * best = NULL;
            float bestD = 1E30;
            for( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
            {
                ePlayerNetID * p = se_PlayerNetIDs( i );
                gCycle * c = dynamic_cast< gCycle * >( p->Object() );
                if( !c || c == world.me || !c->Alive() ) continue;
                if( world.team && p->CurrentTeam() == world.team ) continue;
                float d = ( tCoord( c->PredictPosition() ) - mePos ).Norm();
                if( d < bestD ) { bestD = d; best = c; }
            }
            if( best )
            {
                float bx, by;
                xf.ToScreen( best->PredictPosition(), bx, by );
                DashedLine( mx, my, bx, by, C_WARN.A( .75 ), 1.5 * s );
                Text( mx + 14 * s, my + 8 * s, 13 * s, Fmt1( "ENEMY ", bestD ), C_WARN );
            }
        }
    }

    // cycles
    for( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        ePlayerNetID * p = se_PlayerNetIDs( i );
        gCycle * c = dynamic_cast< gCycle * >( p->Object() );
        if( !c || !c->Alive() ) continue;
        float px, py, dx, dy;
        xf.ToScreen( c->PredictPosition(), px, py );
        xf.DirToScreen( c->Direction(), dx, dy );
        float n = sqrt( dx * dx + dy * dy );
        if( n < 1E-4 ) { dx = 0; dy = -1; } else { dx /= n; dy /= n; }
        Col col = Lift( c->color_ );
        float L = 9 * s, W = 5.5 * s;
        if( c == world.me ) Circle( px, py, 12 * s, C_TEXT.A( .85 ), 1.5 * s );
        glBegin( GL_TRIANGLES );
        col.Apply();
        glVertex2f( px + dx * L, py + dy * L );
        glVertex2f( px - dx * L * .6 - dy * W, py - dy * L * .6 + dx * W );
        glVertex2f( px - dx * L * .6 + dy * W, py - dy * L * .6 - dx * W );
        glEnd();
        if( sg_names[ mode ] )
            Text( px + 11 * s, py - 20 * s, 12 * s, p->GetName(), col.A( .95 ), 0, 160 * s );
    }

    glDisable( GL_SCISSOR_TEST );

    // caption
    if( title.size() > 0 )
    {
        Rect( x + 12 * s, y + 13 * s, 3 * s, 14 * s, titleColor );
        Text( x + 22 * s, y + 12 * s, 15 * s, title, titleColor );
    }
    else if( showCaption )
    {
        tString cap;
        cap << sg_viewName[ view ] << "   " << sg_rotName[ rot ] << " UP   " << zoom << "x";
        Text( x + 12 * s, y + 10 * s, 12 * s, cap, C_DIM );
    }
    AddHit( x, y, w, h, [](){} ); // clicks on the map do nothing (but are swallowed)
}

// the map area: one map, or for the fortress split view the two bases side by side
void DrawMapArea( float x, float y, float w, float h, World const & world, int mode, bool showCaption )
{
    if( sg_CurrentView( mode ) != VIEW_SPLIT )
    {
        DrawMap( x, y, w, h, world, mode, -1, sg_smooth, sg_lastViewTime, tString(), C_DIM, showCaption );
        return;
    }
    tCoord mePos = world.me ? tCoord( world.me->PredictPosition() ) : ( world.low + world.high ) * .5;
    ZoneI const * mine  = world.valid ? PickZone( world, ZONE_MINE,  mePos ) : NULL;
    ZoneI const * enemy = world.valid ? PickZone( world, ZONE_ENEMY, mePos ) : NULL;
    Col mineCol  = mine  ? Lift( mine->color )  : C_TEXT;
    Col enemyCol = enemy ? Lift( enemy->color ) : C_TEXT;
    float gap = 10 * s;
    float hw = ( w - gap ) * .5;
    DrawMap( x, y, hw, h, world, mode, VIEW_MYBASE, sg_smoothL, sg_lastViewTimeL, tString( "MY BASE" ), mineCol, showCaption );
    DrawMap( x + hw + gap, y, hw, h, world, mode, VIEW_ENEMYBASE, sg_smoothR, sg_lastViewTimeR, tString( "ENEMY BASE" ), enemyCol, showCaption );
}

// small corner button that switches between the full layout and map only
void MapOnlyButton( float right, float top )
{
    tString label( sg_companionMapOnly ? "SHOW PANELS" : "MAP ONLY" );
    float h = 26 * s;
    float w = TextWidth( label, 12 * s ) + 24 * s;
    float x = right - w - 10 * s, y = top + 10 * s;
    bool hov = Hover( x, y, w, h );
    Rect( x, y, w, h, hov ? C_ACCENT.A( .18 ) : C_BG.A( .85 ) );
    Frame( x, y, w, h, hov ? C_ACCENT : C_LINE );
    Text( x + w * .5, y + ( h - 12 * s ) * .5, 12 * s, label, hov ? C_ACCENT : C_DIM, 1 );
    AddHit( x, y, w, h, [](){ sg_companionMapOnly = !sg_companionMapOnly; } );
}

} // namespace

// ---------------------------------------------------------------------------
// the sidebar
// ---------------------------------------------------------------------------

namespace
{

tString MapTitle()
{
    // "author/category/name-1.0.aamap.xml" -> "name  by author"
    std::string f = sg_GetMapFile();
    std::string name = f, author;
    size_t slash = f.rfind( '/' );
    if( slash != std::string::npos ) name = f.substr( slash + 1 );
    size_t first = f.find( '/' );
    if( first != std::string::npos && first > 0 ) author = f.substr( 0, first );
    size_t ext = name.find( ".aamap" );
    if( ext != std::string::npos ) name = name.substr( 0, ext );
    size_t dash = name.rfind( '-' );
    if( dash != std::string::npos && dash > 0 ) name = name.substr( 0, dash );
    for( size_t i = 0; i < name.size(); ++i ) if( name[ i ] == '_' ) name[ i ] = ' ';
    tString out( name );
    if( author.size() > 0 ) out << "  by " << author;
    return out;
}

struct PlayerRow
{
    ePlayerNetID * p;
    bool alive;
};

void DrawHeader( float x, float y, float w, float h, int mode )
{
    Panel( x, y, w, h );
    tString server;
    if( sn_GetNetState() == nCLIENT )
        server = sg_serverName.size() > 0 ? sg_serverName : tString( "ONLINE" );
    else
        server = "LOCAL GAME";
    float badgeW = 120 * s;
    Text( x + 16 * s, y + 14 * s, 22 * s, server, C_TEXT, 0, w - badgeW - 40 * s );
    tString map = MapTitle();
    Text( x + 16 * s, y + 46 * s, 14 * s, map, C_DIM, 0, w - badgeW - 40 * s );

    // mode badge
    float bx = x + w - badgeW - 14 * s, by = y + 16 * s, bh = h - 32 * s;
    Frame( bx, by, badgeW, bh, C_ACCENT.A( .6 ) );
    Text( bx + badgeW * .5, by + 6 * s, 11 * s, tString( sg_modeOverride < 0 ? "AUTO MODE" : "MODE" ), C_DIM, 1 );
    Text( bx + badgeW * .5, by + 22 * s, 15 * s, tString( sg_modeLong[ mode ] ), C_ACCENT, 1, badgeW - 8 * s );
}

void DrawCounts( float x, float y, float w, float h )
{
    int humans = 0, bots = 0, spec = 0, alive = 0;
    for( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        ePlayerNetID * p = se_PlayerNetIDs( i );
        if( p->IsHuman() ) ++humans; else ++bots;
        if( !p->CurrentTeam() || p->IsSpectating() ) ++spec;
        gCycle * c = dynamic_cast< gCycle * >( p->Object() );
        if( c && c->Alive() ) ++alive;
    }
    char const * labels[] = { "PLAYERS", "ALIVE", "BOTS", "SPECTATING" };
    int values[] = { humans, alive, bots, spec };
    float cw = w / 4;
    for( int i = 0; i < 4; ++i )
    {
        float cx = x + i * cw;
        Rect( cx, y, cw - ( i < 3 ? 8 * s : 0 ), h, C_PANEL );
        Frame( cx, y, cw - ( i < 3 ? 8 * s : 0 ), h, C_LINE );
        tString v;
        v << values[ i ];
        Text( cx + 14 * s, y + 10 * s, 30 * s, v, i == 1 ? C_ACCENT : C_TEXT );
        Text( cx + 14 * s, y + h - 24 * s, 11 * s, tString( labels[ i ] ), C_DIM, 0, cw - 22 * s );
    }
}

void DrawControls( float x, float y, float w, float h, int mode )
{
    Panel( x, y, w, h );
    float ix = x + 16 * s, iw = w - 32 * s;
    float rowH = 30 * s, gap = 10 * s;
    float cy = y + 16 * s;

    // mode
    {
        std::vector< tString > items;
        tString autoLabel( "AUTO" );
        if( sg_modeOverride < 0 ) autoLabel << " " << sg_modeShort[ sg_detectedMode ];
        items.push_back( autoLabel );
        for( int m = 0; m < MODE_COUNT; ++m ) items.push_back( tString( sg_modeShort[ m ] ) );
        Segmented( ix, cy, iw, rowH, "MODE", items, sg_modeOverride + 1, []( int i ) { sg_modeOverride = i - 1; } );
        cy += rowH + gap;
    }
    // separator
    Rect( ix, cy, iw, 1, C_LINE );
    cy += gap;

    // view
    {
        std::vector< tString > items;
        for( int i = 0; i < sg_ViewCount( mode ); ++i ) items.push_back( tString( sg_viewName[ sg_views[ mode ][ i ] ] ) );
        int sel = sg_view[ mode ];
        if( sel < 0 || sel >= (int)items.size() ) sel = 0;
        Segmented( ix, cy, iw, rowH, "VIEW", items, sel, [ mode ]( int i ) { sg_view[ mode ] = i; } );
        cy += rowH + gap;
    }
    // zoom
    {
        std::vector< tString > items;
        for( int i = 0; i < sg_zoomCount; ++i ) { tString z; z << sg_zooms[ i ] << "x"; items.push_back( z ); }
        Segmented( ix, cy, iw, rowH, "ZOOM", items, sg_zoom[ mode ], [ mode ]( int i ) { sg_zoom[ mode ] = i; } );
        cy += rowH + gap;
    }
    // rotation
    {
        std::vector< tString > items;
        for( int i = 0; i < ROT_COUNT; ++i ) items.push_back( tString( sg_rotName[ i ] ) );
        Segmented( ix, cy, iw, rowH, "UP IS", items, sg_rot[ mode ], [ mode ]( int i ) { sg_rot[ mode ] = i; } );
        cy += rowH + gap;
    }
    // chips
    {
        float cx = ix;
        cx += Chip( cx, cy, rowH, "NAMES", sg_names[ mode ], [ mode ]() { sg_names[ mode ] = !sg_names[ mode ]; } ) + 8 * s;
        cx += Chip( cx, cy, rowH, "TRAILS", sg_trails[ mode ], [ mode ]() { sg_trails[ mode ] = !sg_trails[ mode ]; } ) + 8 * s;
        Chip( cx, cy, rowH, sg_specialName[ mode ], sg_special[ mode ], [ mode ]() { sg_special[ mode ] = !sg_special[ mode ]; } );
    }
}

float ControlsHeight()
{
    return 16 * s * 2 + 5 * 30 * s + 5 * 10 * s + 1 + 10 * s;
}

void DrawPlayers( float x, float y, float w, float h, World const & world )
{
    Panel( x, y, w, h );
    float ix = x + 16 * s, iw = w - 32 * s;
    float cy = y + 14 * s;
    float bottom = y + h - 12 * s;
    float rowH = 22 * s;

    Text( ix, cy, 12 * s, tString( "PLAYERS" ), C_DIM );
    Text( ix + iw, cy, 12 * s, tString( "PING     SCORE" ), C_FAINT, 2 );
    cy += 24 * s;

    ePlayerNetID * self = NULL;
    ePlayer * lp = ePlayer::PlayerConfig( 0 );
    if( lp && lp->netPlayer ) self = lp->netPlayer;

    int hidden = 0;
    auto playerRow = [ & ]( ePlayerNetID * p, bool dim )
    {
        if( cy + rowH > bottom ) { ++hidden; return; }
        gCycle * c = dynamic_cast< gCycle * >( p->Object() );
        bool alive = c && c->Alive();
        rColor pc;
        REAL r = 1, g = 1, b = 1;
        p->Color( r, g, b );
        pc = rColor( r, g, b );
        Col col = Lift( pc );
        if( p == self ) Rect( ix - 6 * s, cy - 2 * s, iw + 12 * s, rowH, C_ACCENT.A( .07 ) );
        float dotY = cy + rowH * .5 - 2 * s;
        if( alive ) Circle( ix + 4 * s, dotY, 3.5 * s, col, 1, true );
        else Circle( ix + 4 * s, dotY, 3.5 * s, C_FAINT, 1.2 * s );
        Text( ix + 16 * s, cy + 2 * s, 14 * s, p->GetName(), dim || !alive ? col.A( .55 ) : col, 0, iw - 150 * s );
        tString score, ping;
        score << p->TotalScore();
        ping << int( p->ping * 1000 );
        Text( ix + iw, cy + 2 * s, 14 * s, score, C_TEXT, 2 );
        Text( ix + iw - 70 * s, cy + 2 * s, 13 * s, ping, C_FAINT, 2 );
        cy += rowH;
    };

    // teams, with players
    for( int t = 0; t < eTeam::teams.Len(); ++t )
    {
        eTeam * team = eTeam::teams( t );
        if( !team || team->NumPlayers() == 0 ) continue;
        if( cy + rowH + 6 * s > bottom ) { hidden += team->NumPlayers(); continue; }
        Col tc = Lift( TeamColor( team ) );
        cy += 4 * s;
        Rect( ix - 6 * s, cy, 3 * s, rowH - 4 * s, tc );
        Text( ix + 4 * s, cy + 2 * s, 13 * s, team->Name(), tc, 0, iw - 170 * s );
        tString info;
        info << team->AlivePlayers() << "/" << team->NumPlayers() << " ALIVE";
        Text( ix + iw - 70 * s, cy + 3 * s, 11 * s, info, team == world.team ? C_ACCENT : C_DIM, 2 );
        tString sc;
        sc << team->Score();
        Text( ix + iw, cy + 2 * s, 14 * s, sc, tc, 2 );
        cy += rowH;
        for( int i = 0; i < team->NumPlayers(); ++i )
        {
            ePlayerNetID * p = team->Player( i );
            if( p ) playerRow( p, false );
        }
        cy += 4 * s;
    }

    // spectators / joining
    std::vector< ePlayerNetID * > specs;
    for( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        ePlayerNetID * p = se_PlayerNetIDs( i );
        if( !p->CurrentTeam() ) specs.push_back( p );
    }
    if( !specs.empty() )
    {
        if( cy + rowH * 2 <= bottom )
        {
            cy += 6 * s;
            Rect( ix, cy, iw, 1, C_LINE );
            cy += 8 * s;
            tString l;
            l << "SPECTATING  " << (int)specs.size();
            Text( ix, cy, 12 * s, l, C_DIM );
            cy += 20 * s;
            for( size_t i = 0; i < specs.size(); ++i ) playerRow( specs[ i ], true );
        }
        else hidden += specs.size();
    }

    if( hidden > 0 )
    {
        tString more;
        more << "+" << hidden << " MORE";
        Text( ix + iw, bottom - 14 * s, 12 * s, more, C_DIM, 2 );
    }
    if( se_PlayerNetIDs.Len() == 0 )
        Text( ix, cy, 14 * s, tString( "NO PLAYERS" ), C_FAINT );
}

void DrawUI()
{
    sg_hits.clear();
    s = std::max( .6f, std::min( 2.2f, std::min( sg_w, sg_h ) / 1000.0f ) );

    World world;
    GatherWorld( world );
    sg_detectedMode = DetectMode( world );
    int mode = sg_CurrentMode();

    glViewport( 0, 0, sg_w, sg_h );
    glDisable( GL_DEPTH_TEST );
    glDisable( GL_CULL_FACE );
    glDisable( GL_LIGHTING );
    glDisable( GL_FOG );
    glDisable( GL_ALPHA_TEST );
    glEnable( GL_BLEND );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    glEnable( GL_LINE_SMOOTH );
    glHint( GL_LINE_SMOOTH_HINT, GL_NICEST );
    glClearColor( C_BG.r, C_BG.g, C_BG.b, 1 );
    glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
    Ortho();

    if( sg_companionMapOnly )
    {
        // only the map; the corner button shows while the mouse is over this screen
        bool hovering = sg_mouseX >= 0 && sg_mouseY >= 0;
        float mm = 6 * s;
        DrawMapArea( mm, mm, sg_w - 2 * mm, sg_h - 2 * mm, world, mode, hovering );
        if( hovering ) MapOnlyButton( sg_w - mm, mm );
        RenderEnd( true );
        return;
    }

    float m = 22 * s;
    bool portrait = sg_h > sg_w * 1.1;
    float mapX, mapY, mapS, sx, sy, sw, sh;
    if( !portrait )
    {
        mapS = std::min( sg_h - 2 * m, sg_w * .60f );
        mapX = m; mapY = ( sg_h - mapS ) * .5;
        sx = mapX + mapS + m; sy = m; sw = sg_w - sx - m; sh = sg_h - 2 * m;
    }
    else
    {
        mapS = std::min( sg_w - 2 * m, sg_h * .55f );
        mapX = ( sg_w - mapS ) * .5; mapY = m;
        sx = m; sy = mapY + mapS + m; sw = sg_w - 2 * m; sh = sg_h - sy - m;
    }

    DrawMapArea( mapX, mapY, mapS, mapS, world, mode, true );
    MapOnlyButton( mapX + mapS, mapY );

    float headerH = 76 * s, countsH = 76 * s, gap = 12 * s;
    float cy = sy;
    DrawHeader( sx, cy, sw, headerH, mode ); cy += headerH + gap;
    DrawCounts( sx, cy, sw, countsH ); cy += countsH + gap;
    float ch = ControlsHeight();
    DrawControls( sx, cy, sw, ch, mode ); cy += ch + gap;
    if( sy + sh - cy > 60 * s )
        DrawPlayers( sx, cy, sw, sy + sh - cy, world );

    RenderEnd( true );
}

} // namespace

// ---------------------------------------------------------------------------
// window management
// ---------------------------------------------------------------------------

static void sg_RestoreMainContext()
{
    if( sr_screen && sr_glcontext )
        SDL_GL_MakeCurrent( sr_screen, sr_glcontext );
}

static bool sg_MainFullscreen()
{
    return sr_screen && ( SDL_GetWindowFlags( sr_screen ) & SDL_WINDOW_FULLSCREEN );
}

static void sg_DestroyCompanion()
{
    if( !sg_win ) return;
    gcr::Stop(); // the renderer lets go of the context first
    if( sg_ctx )
    {
        sg_RestoreMainContext();
        SDL_GL_DeleteContext( sg_ctx );
        sg_ctx = NULL;
    }
    SDL_DestroyWindow( sg_win );
    sg_win = NULL;
    sg_hits.clear();
    sg_smooth.valid = false;
    sg_RestoreMainContext();
    SDL_SetCursor( SDL_GetDefaultCursor() );
    if( sg_MainFullscreen() && sr_screen == sg_ownerWin )
    {
        SDL_ShowCursor( 0 );
        SDL_SetRelativeMouseMode( SDL_TRUE );
    }
    sg_ownerWin = NULL;
    sg_ownerCtx = NULL;
}

// the monitors as they are right now. On Windows, ask Windows: the SDL
// shipped with the game only reads the monitor list once at startup.
#ifdef WIN32
static BOOL CALLBACK sg_MonitorEnum( HMONITOR, HDC, LPRECT r, LPARAM list )
{
    SDL_Rect rect = { r->left, r->top, r->right - r->left, r->bottom - r->top };
    reinterpret_cast< std::vector< SDL_Rect > * >( list )->push_back( rect );
    return TRUE;
}
#endif

static void sg_Monitors( std::vector< SDL_Rect > & out )
{
    out.clear();
#ifdef WIN32
    EnumDisplayMonitors( NULL, NULL, &sg_MonitorEnum, reinterpret_cast< LPARAM >( &out ) );
    if( !out.empty() ) return;
#endif
    int n = SDL_GetNumVideoDisplays();
    for( int i = 0; i < n; ++i )
    {
        SDL_Rect r;
        if( SDL_GetDisplayBounds( i, &r ) == 0 ) out.push_back( r );
    }
}

static int sg_MonitorOf( std::vector< SDL_Rect > const & mons, SDL_Window * win )
{
    if( !win ) return -1;
    int x, y, w, h;
    SDL_GetWindowPosition( win, &x, &y );
    SDL_GetWindowSize( win, &w, &h );
    int cx = x + w / 2, cy = y + h / 2;
    for( size_t i = 0; i < mons.size(); ++i )
        if( cx >= mons[ i ].x && cx < mons[ i ].x + mons[ i ].w && cy >= mons[ i ].y && cy < mons[ i ].y + mons[ i ].h )
            return i;
    return -1;
}

static int sg_layoutFailures = 0;
static double sg_createdTime = 0;

static bool sg_CreateCompanion()
{
    std::vector< SDL_Rect > mons;
    sg_Monitors( mons );
    int displays = mons.size();
    int mainDisplay = sg_MonitorOf( mons, sr_screen );
    if( mainDisplay < 0 ) mainDisplay = 0;
    int display = -1;
    if( sg_companionDisplay >= 0 && sg_companionDisplay < displays )
        display = sg_companionDisplay;
    else
        for( int i = 0; i < displays; ++i )
            if( i != mainDisplay ) { display = i; break; }

    bool windowed = sg_companionWindowed || display < 0 || display == mainDisplay;
    if( display < 0 )
    {
        if( !sg_companionWindowed || displays == 0 ) return false; // only one monitor: stay off
        display = mainDisplay;
    }

    SDL_Rect bounds = mons[ display ];

    Uint32 flags = SDL_WINDOW_OPENGL;
    int x = bounds.x, y = bounds.y, w = bounds.w, h = bounds.h;
    if( windowed )
    {
        w = std::min( 1280, bounds.w - 80 );
        h = std::min( 760, bounds.h - 80 );
        x = bounds.x + ( bounds.w - w ) / 2;
        y = bounds.y + ( bounds.h - h ) / 2;
        flags |= SDL_WINDOW_RESIZABLE;
    }
    else
        flags |= SDL_WINDOW_BORDERLESS;
    sg_borderless = !windowed;
#ifdef WIN32
    flags |= SDL_WINDOW_HIDDEN;  // shown below without activating it
#else
    flags |= SDL_WINDOW_SHOWN;
#endif

    SDL_SetHint( SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0" );
    sg_suppressFocusUntil = tRealSysTimeFloat() + 1.5;

    sg_RestoreMainContext();
    // its own context: nothing is shared with the game's (more robust across drivers)
    SDL_GL_SetAttribute( SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0 );
    sg_win = SDL_CreateWindow( "Armagetron - Map", x, y, w, h, flags );
    if( !sg_win )
    {
        SDL_GL_SetAttribute( SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0 );
        return false;
    }
    sg_ctx = SDL_GL_CreateContext( sg_win );
    if( !sg_ctx )
    {
        SDL_DestroyWindow( sg_win );
        sg_win = NULL;
        sg_RestoreMainContext();
        return false;
    }
    SDL_GL_SetSwapInterval( 0 ); // never wait for vsync here; the game's frame rate comes first

#ifdef WIN32
    {
        SDL_SysWMinfo info;
        SDL_VERSION( &info.version );
        if( SDL_GetWindowWMInfo( sg_win, &info ) )
        {
            HWND hwnd = info.info.win.window;
            LONG ex = GetWindowLong( hwnd, GWL_EXSTYLE );
            SetWindowLong( hwnd, GWL_EXSTYLE, ex | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW );
            ShowWindow( hwnd, SW_SHOWNOACTIVATE );
        }
        else
            SDL_ShowWindow( sg_win );
    }
#endif

    sg_ownerWin = sr_screen;
    sg_ownerCtx = sr_glcontext;
    sg_createdTime = tRealSysTimeFloat();
    sg_RestoreMainContext();
    // the context is current nowhere now: hand it to the renderer
    gcr::Start( sg_win, sg_ctx, sr_screen, sr_glcontext, sg_companionThreaded );
    sg_wantFocusBack = true;

    if( sg_companionFreeMouse )
    {
        // let the mouse travel to the other monitor; hide it only over the game
        SDL_SetRelativeMouseMode( SDL_FALSE );
        SDL_ShowCursor( 1 );
        if( !sg_blankCursor )
        {
            Uint8 data = 0, mask = 0;
            sg_blankCursor = SDL_CreateCursor( &data, &mask, 8, 1, 0, 0 );
        }
        if( sg_MainFullscreen() && sg_blankCursor ) SDL_SetCursor( sg_blankCursor );
    }
    return true;
}

static void sg_DrawFrame();

// a held-back focus loss of the game window that didn't go to us is real
// (alt-tab etc.): give it to the game now
static void sg_CheckHeldFocusLoss()
{
    if( !sg_focusLossHeld ) return;
    if( tRealSysTimeFloat() - sg_heldFocusLossTime < .25 ) return;
    sg_focusLossHeld = false;
    if( sg_win && SDL_GetKeyboardFocus() == sg_win ) return; // went to us after all
    sg_mainFocusSwallowed = false;
    sg_passFocusEvent = true;
    SDL_PushEvent( &sg_heldFocusLoss );
}

static void sg_CompanionPostSwap()
{
    sg_CheckHeldFocusLoss();
    if( !sr_screen || !sr_glcontext ) return;

    // the game recreated its window or context: start over
    if( sg_win && ( sg_ownerWin != sr_screen || sg_ownerCtx != sr_glcontext ) )
        sg_DestroyCompanion();

    // COMPANION_THREADED changed: reopen with the new renderer
    static bool wasThreaded = sg_companionThreaded;
    if( sg_win && wasThreaded != sg_companionThreaded )
        sg_DestroyCompanion();
    wasThreaded = sg_companionThreaded;

    static bool wasEnabled = sg_companionEnabled;
    if( sg_companionEnabled && !wasEnabled )
    {
        // switched on by hand: try right away
        sg_retryTime = 0;
        sg_layoutFailures = 0;
    }
    wasEnabled = sg_companionEnabled;

    if( !sg_companionEnabled )
    {
        if( sg_win ) sg_DestroyCompanion();
        return;
    }

    double now = tRealSysTimeFloat();
    if( !sg_win )
    {
        if( now < sg_retryTime ) return;
        if( !sg_CreateCompanion() )
        {
            sg_retryTime = now + 3; // check again later (monitor plugged in?)
            return;
        }
    }

    // monitor unplugged, or the game moved onto our monitor: close (and reopen
    // on a free monitor, if there is one, a moment later)
    if( now > sg_layoutCheck )
    {
        sg_layoutCheck = now + 1;
        if( sg_borderless )
        {
            std::vector< SDL_Rect > mons;
            sg_Monitors( mons );
            int mine = sg_MonitorOf( mons, sg_win );
            int game = sg_MonitorOf( mons, sr_screen );
            if( mons.size() < 2 || mine < 0 || mine == game )
            {
                // back off, so a confused monitor setup can't make it flicker
                sg_DestroyCompanion();
                sg_layoutFailures++;
                sg_retryTime = now + std::min( 300.0, 2.0 * ( 1 << std::min( sg_layoutFailures, 8 ) ) );
                return;
            }
            if( now - sg_createdTime > 30 ) sg_layoutFailures = 0;
        }
    }

    if( sg_wantFocusBack )
    {
        sg_wantFocusBack = false;
        sg_suppressFocusUntil = now + .5;
        SDL_RaiseWindow( sr_screen );
    }

    int fps = std::max( 5, std::min( 240, sg_companionFps ) );
    if( now < sg_nextFrame ) return;
    sg_nextFrame = std::max( sg_nextFrame + 1.0 / fps, now - .1 );
    sg_DrawFrame();
}

// input on the window: redraw soon, even if the game itself is idling in a menu
static double sg_lastDraw = 0;
static bool   sg_forceDraw = false;
static void sg_CompanionInputFrame()
{
    if( !sg_win || !sr_screen || !sr_glcontext ) return;
    double now = tRealSysTimeFloat();
    int fps = std::max( 5, std::min( 240, sg_companionFps ) );
    if( !sg_forceDraw && now - sg_lastDraw < 1.0 / fps ) return; // the game's own frames will catch up
    sg_forceDraw = false;
    sg_DrawFrame();
}

static void sg_DrawFrame()
{
    double t0 = tRealSysTimeFloat();
    sg_lastDraw = t0;
    if( !gcr::Running() ) return;

    int pw = 0, ph = 0, ww = 1, wh = 1;
    SDL_GetWindowSize( sg_win, &ww, &wh );
#if SDL_VERSION_ATLEAST(2,0,1)
    SDL_GL_GetDrawableSize( sg_win, &pw, &ph );
#endif
    if( pw <= 0 || ph <= 0 ) { pw = ww; ph = wh; }
    sg_ptScale = ww > 0 ? float( pw ) / ww : 1;

    sg_w = pw;
    sg_h = ph;
    gcr::BeginFrame();
    DrawUI();
    gcr::EndFrame( pw, ph );
    gcr::AddRecordTime( float( ( tRealSysTimeFloat() - t0 ) * 1000 ) );
}

static struct gCompanionInstaller
{
    gCompanionInstaller() { sr_postSwapHook = &sg_CompanionPostSwap; }
} sg_companionInstaller;

void sg_CompanionNewRound()
{
    if( !sg_companionRoundReset ) return;
    // every mode: whole arena view, 1x zoom, no glide from the old view
    for( int m = 0; m < MODE_COUNT; ++m )
    {
        for( int i = 0; i < sg_ViewCount( m ); ++i )
            if( sg_views[ m ][ i ] == VIEW_ARENA ) { sg_view[ m ] = i; break; }
        sg_zoom[ m ] = 0;
    }
    sg_smooth.valid = sg_smoothL.valid = sg_smoothR.valid = false;
    sg_nextFrame = 0;
}

void sg_CompanionInit()
{
    sr_postSwapHook = &sg_CompanionPostSwap;
}

// ---------------------------------------------------------------------------
// events
// ---------------------------------------------------------------------------

bool sg_CompanionFilter( SDL_Event const * e )
{
    if( !sg_win ) return false;
    Uint32 cid = SDL_GetWindowID( sg_win );
    Uint32 mid = sr_screen ? SDL_GetWindowID( sr_screen ) : 0;
    double now = tRealSysTimeFloat();

    if( getenv( "COMPANION_DEBUG" ) && ( e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP ) )
        std::cerr << "companion: t=" << now << " button type=" << e->type << " win=" << e->button.windowID << " x=" << e->button.x << " y=" << e->button.y << "\n";
    if( getenv( "COMPANION_DEBUG" ) && e->type == SDL_MOUSEMOTION )
    {
        static double last = 0;
        if( now - last > .3 ) { last = now; std::cerr << "companion: t=" << now << " motion win=" << e->motion.windowID << " x=" << e->motion.x << " y=" << e->motion.y << "\n"; }
    }
    switch( e->type )
    {
    case SDL_MOUSEMOTION:
        if( e->motion.windowID == cid )
        {
            sg_mouseX = e->motion.x * sg_ptScale;
            sg_mouseY = e->motion.y * sg_ptScale;
            st_ToDoOnce( &sg_CompanionInputFrame );
            return true;
        }
        break;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        if( e->button.windowID == cid )
        {
            if( e->type == SDL_MOUSEBUTTONDOWN && e->button.button == SDL_BUTTON_LEFT )
            {
                float mx = e->button.x * sg_ptScale, my = e->button.y * sg_ptScale;
                sg_mouseX = mx; sg_mouseY = my;
                for( int i = int( sg_hits.size() ) - 1; i >= 0; --i )
                {
                    gCompanionHit const & h = sg_hits[ i ];
                    if( mx >= h.x && mx < h.x + h.w && my >= h.y && my < h.y + h.h )
                    {
                        h.act();
                        break;
                    }
                }
                sg_forceDraw = true; // redraw right away
                st_ToDoOnce( &sg_CompanionInputFrame );
            }
            sg_wantFocusBack = true;
            return true;
        }
        break;
#if SDL_VERSION_ATLEAST(2,0,0)
    case SDL_MOUSEWHEEL:
        if( e->wheel.windowID == cid )
        {
            if( e->wheel.y > 0 ) sg_KeyZoomIn( 1 );
            else if( e->wheel.y < 0 ) sg_KeyZoomOut( 1 );
            sg_forceDraw = true;
            st_ToDoOnce( &sg_CompanionInputFrame );
            return true;
        }
        break;
#endif
    case SDL_WINDOWEVENT:
        if( getenv( "COMPANION_DEBUG" ) )
            std::cerr << "companion: t=" << now << " win=" << e->window.windowID << " (main " << mid << ", comp " << cid << ") event=" << int( e->window.event )
                      << " kbfocus=" << ( SDL_GetKeyboardFocus() ? SDL_GetWindowID( SDL_GetKeyboardFocus() ) : 0 ) << "\n";
        if( e->window.windowID == cid )
        {
            switch( e->window.event )
            {
            case SDL_WINDOWEVENT_ENTER:
                SDL_SetCursor( SDL_GetDefaultCursor() );
                break;
            case SDL_WINDOWEVENT_LEAVE:
                sg_mouseX = sg_mouseY = -1;
                st_ToDoOnce( &sg_CompanionInputFrame );
                break;
            case SDL_WINDOWEVENT_CLOSE:
                sg_companionEnabled = false;
                break;
            case SDL_WINDOWEVENT_FOCUS_GAINED:
                sg_focusLossHeld = false; // the game lost focus to us: not a real loss
                sg_wantFocusBack = true;
                break;
            default:
                break;
            }
            return true;
        }
        if( e->window.windowID == mid )
        {
            if( e->window.event == SDL_WINDOWEVENT_ENTER && sg_companionFreeMouse && sg_MainFullscreen() && sg_blankCursor && !sg_KeyOverlayMoving() )
                SDL_SetCursor( sg_blankCursor );
            // Focus bouncing between the game and this window must not look
            // like alt-tab to the game: that pauses a local game, stops
            // rendering and reloads all textures. A focus loss is held back;
            // if this window got the focus it's dropped, otherwise it is
            // handed to the game a moment later (sg_CheckHeldFocusLoss).
            if( sg_passFocusEvent )
            {
                sg_passFocusEvent = false;
                return false;
            }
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
                    // the game never heard it lost focus
                    sg_mainFocusSwallowed = false;
                    return true;
                }
            }
        }
        break;
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        if( e->key.windowID == cid )
            sg_wantFocusBack = true; // keys still go to the game
        break;
    default:
        break;
    }
    return false;
}

#endif // DEDICATED
