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

// Key overlay (custom client).
//
// A small row of key caps drawn on the main screen. Each cap lights up while
// its key is held, read straight from SDL's keyboard state so it shows what
// you physically press, whatever the key is bound to. The position, size and
// opacity are saved settings; "move" mode frees the mouse so the overlay can
// be dragged, scrolled to resize and nudged with the arrow keys.

#include "aa_config.h"

#ifndef DEDICATED

#include "gKeyOverlay.h"

#include "rScreen.h"
#include "rGL.h"
#include "rRender.h"
#include "rFont.h"
#include "tConfiguration.h"
#include "tSysTime.h"
#include "tString.h"
#include "uInput.h"
#include "uMenu.h"

#include <vector>
#include <cmath>
#include <cctype>
#include <algorithm>

// raw text helpers added to rFont.cpp (no backdrop, caller sets the colour)
float sr_TextWidthRaw( char const * utf8, float height );
void  sr_TextBBoxRaw( char const * utf8, float height, float & l, float & b, float & r, float & t );
void  sr_DrawTextRaw( char const * utf8, float height, float x, float y );

// ---------------------------------------------------------------------------
// settings
// ---------------------------------------------------------------------------

bool  sg_keyOverlayEnabled = true;
float sg_keyOverlayX       = 0.5f;   // centre, fraction of screen width
float sg_keyOverlayY       = 0.85f;  // centre, fraction of screen height from the top
float sg_keyOverlaySize    = 1.0f;
float sg_keyOverlayOpacity = 1.0f;
bool  sg_keyOverlayInMenus = false;

// rows split by '/', keys by spaces, '|' adds a group gap.
// key:t = turn key (cyan), key:g = glance key (white), key:b = brake (amber)
static tString sg_keyOverlayLayout( "s:t d:t f:t | g:g h:g | j:t k:t l:t / b:g / space:b" );

static void sg_KeyOverlayLayoutChanged();

static tConfItem< bool >  sg_koe ( "KEY_OVERLAY_ENABLED",  sg_keyOverlayEnabled );
static tConfItem< float > sg_kox ( "KEY_OVERLAY_X",        sg_keyOverlayX );
static tConfItem< float > sg_koy ( "KEY_OVERLAY_Y",        sg_keyOverlayY );
static tConfItem< float > sg_kos ( "KEY_OVERLAY_SIZE",     sg_keyOverlaySize );
static tConfItem< float > sg_koo ( "KEY_OVERLAY_OPACITY",  sg_keyOverlayOpacity );
static tConfItem< bool >  sg_kom ( "KEY_OVERLAY_IN_MENUS", sg_keyOverlayInMenus );
static tConfItemLine      sg_kol ( "KEY_OVERLAY_LAYOUT",   sg_keyOverlayLayout, &sg_KeyOverlayLayoutChanged );

// ---------------------------------------------------------------------------
// layout
// ---------------------------------------------------------------------------

namespace
{
    enum Kind { KIND_TURN, KIND_GLANCE, KIND_BRAKE };

    struct Key
    {
        SDL_Scancode scancode;
        tString label;
        float width;      // in key units
        bool  space;      // draw the space bar glyph instead of a label
        Kind  kind;
        bool  groupGapBefore;
        float level;      // press highlight, 0..1
    };

    struct Row
    {
        std::vector< Key > keys;
    };

    std::vector< Row > sg_rows;
    bool sg_layoutDirty = true;

    struct Rect
    {
        float x, y, w, h; // pixels, y down
    };

    struct NamedKey
    {
        char const * name;
        char const * sdlName;
        char const * label;
        float width;
    };

    NamedKey const sg_namedKeys[] =
    {
        { "space",  "Space",       "",      4.6f },
        { "lshift", "Left Shift",  "SHIFT", 2.0f },
        { "rshift", "Right Shift", "SHIFT", 2.0f },
        { "shift",  "Left Shift",  "SHIFT", 2.0f },
        { "lctrl",  "Left Ctrl",   "CTRL",  1.6f },
        { "rctrl",  "Right Ctrl",  "CTRL",  1.6f },
        { "ctrl",   "Left Ctrl",   "CTRL",  1.6f },
        { "lalt",   "Left Alt",    "ALT",   1.4f },
        { "ralt",   "Right Alt",   "ALT",   1.4f },
        { "alt",    "Left Alt",    "ALT",   1.4f },
        { "tab",    "Tab",         "TAB",   1.5f },
        { "caps",   "CapsLock",    "CAPS",  1.8f },
        { "enter",  "Return",      "ENTER", 2.0f },
        { "up",     "Up",          "\xe2\x86\x91", 1.0f },
        { "down",   "Down",        "\xe2\x86\x93", 1.0f },
        { "left",   "Left",        "\xe2\x86\x90", 1.0f },
        { "right",  "Right",       "\xe2\x86\x92", 1.0f },
    };
}

static void sg_KeyOverlayLayoutChanged()
{
    sg_layoutDirty = true;
}

static void sg_BuildLayout()
{
    sg_layoutDirty = false;
    sg_rows.clear();

    std::string layout( sg_keyOverlayLayout.c_str() );
    Row row;
    bool gap = false;

    std::string token;
    auto flushToken = [&]()
    {
        if ( token.empty() )
            return;

        std::string name = token;
        Kind kind = KIND_TURN;
        size_t colon = name.find( ':' );
        if ( colon != std::string::npos )
        {
            char k = colon + 1 < name.size() ? tolower( name[colon+1] ) : 't';
            kind = k == 'g' ? KIND_GLANCE : ( k == 'b' ? KIND_BRAKE : KIND_TURN );
            name = name.substr( 0, colon );
        }
        std::string lower = name;
        for ( auto & c: lower ) c = tolower( c );

        Key key;
        key.kind = kind;
        key.groupGapBefore = gap && !row.keys.empty();
        key.level = 0;
        key.space = false;
        key.width = 1;
        key.scancode = SDL_SCANCODE_UNKNOWN;

        bool named = false;
        for ( auto const & n: sg_namedKeys )
        {
            if ( lower == n.name )
            {
                key.scancode = SDL_GetScancodeFromName( n.sdlName );
                key.label = n.label;
                key.width = n.width;
                key.space = lower == "space";
                named = true;
                break;
            }
        }
        if ( !named )
        {
            // a printable key: use the keyboard layout's key so "s" is wherever S is
            SDL_Keycode code = SDL_GetKeyFromName( name.c_str() );
            if ( code != SDLK_UNKNOWN )
                key.scancode = SDL_GetScancodeFromKey( code );
            if ( key.scancode == SDL_SCANCODE_UNKNOWN )
                key.scancode = SDL_GetScancodeFromName( name.c_str() );

            std::string upper = name;
            for ( auto & c: upper ) c = toupper( c );
            key.label = upper.c_str();
            if ( upper.size() > 1 )
                key.width = std::max( 1.0f, 0.42f * upper.size() + 0.3f );
        }

        row.keys.push_back( key );
        gap = false;
        token.clear();
    };

    for ( char c: layout )
    {
        if ( c == '/' )
        {
            flushToken();
            if ( !row.keys.empty() )
                sg_rows.push_back( row );
            row = Row();
            gap = false;
        }
        else if ( c == '|' )
        {
            flushToken();
            gap = true;
        }
        else if ( isspace( (unsigned char)c ) )
        {
            flushToken();
        }
        else
        {
            token += c;
        }
    }
    flushToken();
    if ( !row.keys.empty() )
        sg_rows.push_back( row );
}

// ---------------------------------------------------------------------------
// geometry
// ---------------------------------------------------------------------------

static float sg_CapSize()
{
    float cap = sr_screenHeight * 0.026f * sg_keyOverlaySize;
    if ( cap < 12 ) cap = 12;
    return floorf( cap + .5f );
}

static float sg_Gap( float cap )
{
    return std::max( 2.0f, floorf( cap * 0.14f + .5f ) );
}

static float sg_RowWidth( Row const & row, float cap, float gap )
{
    float w = 0;
    for ( size_t i = 0; i < row.keys.size(); ++i )
    {
        Key const & k = row.keys[i];
        if ( i > 0 )
            w += k.groupGapBefore ? floorf( cap * 0.5f + .5f ) : gap;
        w += floorf( k.width * cap + ( k.width - 1 ) * gap + .5f );
    }
    return w;
}

//! the overlay's bounding box in pixels for the current settings
static Rect sg_Bounds()
{
    float cap = sg_CapSize(), gap = sg_Gap( cap );
    float w = 0;
    for ( auto const & row: sg_rows )
        w = std::max( w, sg_RowWidth( row, cap, gap ) );
    float h = sg_rows.size() * cap + ( sg_rows.size() > 0 ? ( sg_rows.size() - 1 ) * gap : 0 );

    Rect r;
    r.w = w;
    r.h = h;
    r.x = floorf( sg_keyOverlayX * sr_screenWidth - w * .5f + .5f );
    r.y = floorf( sg_keyOverlayY * sr_screenHeight - h * .5f + .5f );
    return r;
}

static void sg_ClampPosition()
{
    if ( sr_screenWidth <= 0 || sr_screenHeight <= 0 )
        return;

    if ( sg_keyOverlaySize < 0.5f ) sg_keyOverlaySize = 0.5f;
    if ( sg_keyOverlaySize > 3.0f ) sg_keyOverlaySize = 3.0f;

    Rect r = sg_Bounds();
    float hw = std::min( .5f, r.w * .5f / sr_screenWidth );
    float hh = std::min( .5f, r.h * .5f / sr_screenHeight );
    sg_keyOverlayX = std::max( hw, std::min( 1 - hw, sg_keyOverlayX ) );
    sg_keyOverlayY = std::max( hh, std::min( 1 - hh, sg_keyOverlayY ) );
}

// ---------------------------------------------------------------------------
// drawing helpers (pixel coordinates, y down)
// ---------------------------------------------------------------------------

static inline float sg_GX( float px ){ return px * 2.0f / sr_screenWidth - 1.0f; }
static inline float sg_GY( float py ){ return 1.0f - py * 2.0f / sr_screenHeight; }

struct sgColor
{
    float r, g, b, a;
};

static sgColor sg_Mix( sgColor const & a, sgColor const & b, float t )
{
    return sgColor{ a.r + ( b.r - a.r ) * t, a.g + ( b.g - a.g ) * t,
                    a.b + ( b.b - a.b ) * t, a.a + ( b.a - a.a ) * t };
}

static void sg_Apply( sgColor const & c, float alpha )
{
    glColor4f( c.r, c.g, c.b, c.a * alpha );
}

//! outline of a rounded rectangle, clockwise on screen from the top-left corner
static void sg_RoundedPath( Rect const & r, float rad, std::vector< float > & pts )
{
    pts.clear();
    rad = std::min( rad, std::min( r.w, r.h ) * .5f );
    int const seg = 4;
    // corners in order top-left, top-right, bottom-right, bottom-left; each
    // arc turns 90 degrees clockwise on screen
    float const cx[4] = { r.x + rad, r.x + r.w - rad, r.x + r.w - rad, r.x + rad };
    float const cy[4] = { r.y + rad, r.y + rad,       r.y + r.h - rad, r.y + r.h - rad };
    float const a0[4] = { 180, 90, 0, -90 };
    for ( int c = 0; c < 4; ++c )
    {
        for ( int i = 0; i <= seg; ++i )
        {
            // angles go the other way because y points down
            float a = ( a0[c] - 90.0f * i / seg ) * 3.14159265f / 180.0f;
            pts.push_back( cx[c] + cosf( a ) * rad );
            pts.push_back( cy[c] - sinf( a ) * rad );
        }
    }
}

static void sg_FillRounded( Rect const & r, float rad )
{
    static std::vector< float > pts;
    sg_RoundedPath( r, rad, pts );
    BeginTriangleFan();
    glVertex2f( sg_GX( r.x + r.w * .5f ), sg_GY( r.y + r.h * .5f ) );
    for ( size_t i = 0; i < pts.size(); i += 2 )
        glVertex2f( sg_GX( pts[i] ), sg_GY( pts[i+1] ) );
    glVertex2f( sg_GX( pts[0] ), sg_GY( pts[1] ) );
    RenderEnd();
}

static void sg_StrokeRounded( Rect r, float rad )
{
    // half a pixel in so the hairline lands on pixel centres
    r.x += .5f; r.y += .5f; r.w -= 1; r.h -= 1;
    static std::vector< float > pts;
    sg_RoundedPath( r, rad, pts );
    BeginLineLoop();
    for ( size_t i = 0; i < pts.size(); i += 2 )
        glVertex2f( sg_GX( pts[i] ), sg_GY( pts[i+1] ) );
    RenderEnd();
}

static void sg_Line( float x1, float y1, float x2, float y2 )
{
    BeginLines();
    glVertex2f( sg_GX( x1 ), sg_GY( y1 ) );
    glVertex2f( sg_GX( x2 ), sg_GY( y2 ) );
    RenderEnd();
}

static void sg_TextCentered( char const * text, float heightPx, float cx, float cy )
{
    if ( !text || !*text )
        return;
    float h = heightPx * 2.0f / sr_screenHeight;
    float l, b, r, t;
    sr_TextBBoxRaw( text, h, l, b, r, t );
    // centre the ink box on (cx, cy)
    float gx = sg_GX( cx ) - ( l + r ) * .5f;
    float gy = sg_GY( cy ) - ( b + t ) * .5f;
    sr_DrawTextRaw( text, h, gx, gy );
    glDisable( GL_TEXTURE_2D );
}

// ---------------------------------------------------------------------------
// move mode state
// ---------------------------------------------------------------------------

static bool  sg_moving = false;
static bool  sg_dragging = false;
static float sg_dragDX = 0, sg_dragDY = 0;
static float sg_savedX, sg_savedY, sg_savedSize;
static bool  sg_savedRelative = false;
static int   sg_savedCursor = 1;
static SDL_Cursor * sg_savedCursorShape = NULL;

bool sg_KeyOverlayMoving()
{
    return sg_moving;
}

void sg_KeyOverlayStartMove()
{
    if ( sg_moving )
        return;
    sg_moving = true;
    sg_dragging = false;
    sg_savedX = sg_keyOverlayX;
    sg_savedY = sg_keyOverlayY;
    sg_savedSize = sg_keyOverlaySize;

    // free the mouse
    sg_savedRelative = SDL_GetRelativeMouseMode() == SDL_TRUE;
    sg_savedCursor = SDL_ShowCursor( SDL_QUERY );
    sg_savedCursorShape = SDL_GetCursor();
    SDL_SetRelativeMouseMode( SDL_FALSE );
    SDL_SetCursor( SDL_GetDefaultCursor() ); // the second-monitor code may have blanked it
    SDL_ShowCursor( SDL_ENABLE );
}

void sg_KeyOverlayEndMove( bool keep )
{
    if ( !sg_moving )
        return;
    sg_moving = false;
    sg_dragging = false;
    if ( !keep )
    {
        sg_keyOverlayX = sg_savedX;
        sg_keyOverlayY = sg_savedY;
        sg_keyOverlaySize = sg_savedSize;
    }
    sg_ClampPosition();

    SDL_SetRelativeMouseMode( sg_savedRelative ? SDL_TRUE : SDL_FALSE );
    if ( sg_savedCursorShape )
        SDL_SetCursor( sg_savedCursorShape );
    SDL_ShowCursor( sg_savedCursor );

    // remember right away, not only on quit
    st_SaveConfig();
}

//! mouse position in drawable pixels
static void sg_MouseToPixels( int x, int y, float & px, float & py )
{
    int ww = sr_screenWidth, wh = sr_screenHeight;
    if ( sr_screen )
        SDL_GetWindowSize( sr_screen, &ww, &wh );
    px = ww > 0 ? x * float( sr_screenWidth ) / ww : x;
    py = wh > 0 ? y * float( sr_screenHeight ) / wh : y;
}

//! resize in clean 0.1 steps, so the menu shows 1.3 rather than 1.36049
static void sg_StepSize( int dir )
{
    sg_keyOverlaySize = floorf( sg_keyOverlaySize * 10 + .5f ) / 10 + .1f * dir;
    sg_ClampPosition();
}

bool sg_KeyOverlayFilter( SDL_Event * e )
{
    if ( !sg_moving || !sr_screen )
        return false;

    Uint32 mainID = SDL_GetWindowID( sr_screen );

    switch ( e->type )
    {
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        if ( e->button.windowID != mainID )
            return false;
        if ( e->button.button == SDL_BUTTON_LEFT )
        {
            float px, py;
            sg_MouseToPixels( e->button.x, e->button.y, px, py );
            if ( e->type == SDL_MOUSEBUTTONDOWN )
            {
                Rect r = sg_Bounds();
                float cx = r.x + r.w * .5f, cy = r.y + r.h * .5f;
                bool inside = px >= r.x - 8 && px <= r.x + r.w + 8 && py >= r.y - 8 && py <= r.y + r.h + 8;
                // grab where clicked; a click outside brings the overlay to the cursor
                sg_dragDX = inside ? cx - px : 0;
                sg_dragDY = inside ? cy - py : 0;
                sg_dragging = true;
                sg_keyOverlayX = ( px + sg_dragDX ) / sr_screenWidth;
                sg_keyOverlayY = ( py + sg_dragDY ) / sr_screenHeight;
                sg_ClampPosition();
            }
            else
            {
                sg_dragging = false;
            }
        }
        else if ( e->type == SDL_MOUSEBUTTONDOWN && e->button.button == SDL_BUTTON_RIGHT )
        {
            // right click: done
            sg_KeyOverlayEndMove( true );
        }
        return true;

    case SDL_MOUSEMOTION:
        if ( e->motion.windowID != mainID )
            return false;
        if ( sg_dragging )
        {
            float px, py;
            sg_MouseToPixels( e->motion.x, e->motion.y, px, py );
            sg_keyOverlayX = ( px + sg_dragDX ) / sr_screenWidth;
            sg_keyOverlayY = ( py + sg_dragDY ) / sr_screenHeight;
            sg_ClampPosition();
        }
        return true;

    case SDL_MOUSEWHEEL:
        if ( e->wheel.windowID != mainID )
            return false;
        if ( e->wheel.y != 0 )
        {
            sg_StepSize( e->wheel.y > 0 ? 1 : -1 );
        }
        return true;

    case SDL_KEYDOWN:
    case SDL_KEYUP:
    {
        SDL_Keycode sym = e->key.keysym.sym;
        bool down = e->type == SDL_KEYDOWN;
        float step = ( e->key.keysym.mod & KMOD_SHIFT ) ? 10.0f : 1.0f;
        switch ( sym )
        {
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
            if ( down ) sg_KeyOverlayEndMove( true );
            return true;
        case SDLK_ESCAPE:
            if ( e->key.keysym.mod & KMOD_SHIFT )
                return false; // leave the quit shortcut alone
            if ( down ) sg_KeyOverlayEndMove( false );
            return true;
        case SDLK_LEFT:
            if ( down ) { sg_keyOverlayX -= step / sr_screenWidth; sg_ClampPosition(); }
            return true;
        case SDLK_RIGHT:
            if ( down ) { sg_keyOverlayX += step / sr_screenWidth; sg_ClampPosition(); }
            return true;
        case SDLK_UP:
            if ( down ) { sg_keyOverlayY -= step / sr_screenHeight; sg_ClampPosition(); }
            return true;
        case SDLK_DOWN:
            if ( down ) { sg_keyOverlayY += step / sr_screenHeight; sg_ClampPosition(); }
            return true;
        case SDLK_PLUS:
        case SDLK_EQUALS:
        case SDLK_KP_PLUS:
            if ( down ) sg_StepSize( 1 );
            return true;
        case SDLK_MINUS:
        case SDLK_KP_MINUS:
            if ( down ) sg_StepSize( -1 );
            return true;
        default:
            // everything else (the driving keys) keeps working, so you can
            // see the caps light up while placing the overlay
            return false;
        }
    }

    default:
        return false;
    }
}

// ---------------------------------------------------------------------------
// render
// ---------------------------------------------------------------------------

static sgColor const sg_tints[3] =
{
    { .25f, .86f, 1.0f, .95f }, // turn: the client's cyan accent
    { .90f, .94f, 1.0f, .92f }, // glance: soft white
    { 1.0f, .72f, .26f, .95f }, // brake: amber
};

void sg_KeyOverlayRender( bool onTop )
{
    if ( !sr_glOut || sr_screenWidth <= 0 || sr_screenHeight <= 0 )
        return;

    // in move mode it's drawn once, on top of everything (menus included);
    // otherwise once per game frame, under menus
    if ( onTop != sg_moving )
        return;
    if ( !sg_moving )
    {
        if ( !sg_keyOverlayEnabled )
            return;
        if ( uMenu::MenuActive() && !sg_keyOverlayInMenus )
            return;
    }

    if ( sg_layoutDirty )
        sg_BuildLayout();
    if ( sg_rows.empty() )
        return;

    sg_ClampPosition();

    // highlight levels: on at once, fade out over ~110 ms
    static double lastTime = tRealSysTimeFloat();
    double now = tRealSysTimeFloat();
    float dt = float( now - lastTime );
    if ( dt < 0 || dt > .5f ) dt = .5f;
    lastTime = now;

    int numKeys = 0;
    Uint8 const * state = SDL_GetKeyboardState( &numKeys );

    for ( auto & row: sg_rows )
        for ( auto & k: row.keys )
        {
            bool down = state && k.scancode > 0 && k.scancode < numKeys && state[ k.scancode ];
            if ( down )
                k.level = 1;
            else
                k.level = std::max( 0.0f, k.level - dt / .11f );
        }

    sr_ResetRenderState( true );
    glDisable( GL_TEXTURE_2D );
    glDisable( GL_DEPTH_TEST );
    glEnable( GL_BLEND );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    glDisable( GL_ALPHA_TEST );
    glLineWidth( 1 );

    float const alpha = std::max( .15f, std::min( 1.0f, sg_keyOverlayOpacity ) );
    float const cap = sg_CapSize();
    float const gap = sg_Gap( cap );
    float const rad = std::max( 2.0f, floorf( cap * .17f + .5f ) );
    Rect const bounds = sg_Bounds();

    sgColor const idleFill   = { .030f, .040f, .055f, .74f };
    sgColor const idleBorder = { 1, 1, 1, .22f };
    sgColor const idleText   = { 1, 1, 1, .85f };
    sgColor const darkText   = { .02f, .03f, .04f, 1 };

    float y = bounds.y;
    for ( auto & row: sg_rows )
    {
        float rw = sg_RowWidth( row, cap, gap );
        float x = floorf( bounds.x + ( bounds.w - rw ) * .5f + .5f );
        for ( size_t i = 0; i < row.keys.size(); ++i )
        {
            Key & k = row.keys[i];
            if ( i > 0 )
                x += k.groupGapBefore ? floorf( cap * .5f + .5f ) : gap;
            Rect r = { x, y, floorf( k.width * cap + ( k.width - 1 ) * gap + .5f ), cap };
            x += r.w;

            sgColor const & tint = sg_tints[ k.kind ];
            float lv = k.level;

            // soft glow behind a pressed key
            if ( lv > 0 )
            {
                Rect g = { r.x - 2, r.y - 2, r.w + 4, r.h + 4 };
                sgColor gc = tint; gc.a = .22f * lv;
                sg_Apply( gc, alpha );
                sg_FillRounded( g, rad + 2 );
            }

            sg_Apply( sg_Mix( idleFill, tint, lv ), alpha );
            sg_FillRounded( r, rad );

            sgColor border = sg_Mix( idleBorder, tint, lv );
            sg_Apply( border, alpha );
            sg_StrokeRounded( r, rad );

            sgColor tc = sg_Mix( idleText, darkText, lv );
            sg_Apply( tc, alpha );
            if ( k.space )
            {
                // a small open-top bracket, the usual space bar glyph
                float gw = floorf( cap * .62f + .5f ), gh = std::max( 2.0f, floorf( cap * .16f + .5f ) );
                float cx = floorf( r.x + r.w * .5f ) + .5f, cy = floorf( r.y + r.h * .5f + gh * .5f ) + .5f;
                float lx = cx - gw * .5f, rx = cx + gw * .5f;
                sg_Line( lx, cy - gh, lx, cy );
                sg_Line( lx, cy, rx, cy );
                sg_Line( rx, cy, rx, cy - gh );
            }
            else
            {
                int chars = 0;
                for ( char const * c = k.label.c_str(); *c; ++c )
                    if ( ( *c & 0xc0 ) != 0x80 ) ++chars;
                float th = chars > 1 ? cap * .36f : cap * .54f;
                sg_TextCentered( k.label.c_str(), th, r.x + r.w * .5f, r.y + r.h * .5f );
            }
        }
        y += cap + gap;
    }

    if ( sg_moving )
    {
        // dashed accent frame and a one-line hint
        sgColor const accent = { .25f, .86f, 1.0f, .9f };
        float const pad = std::max( 5.0f, floorf( cap * .3f ) );
        Rect f = { bounds.x - pad, bounds.y - pad, bounds.w + 2 * pad, bounds.h + 2 * pad };
        float l = f.x + .5f, t = f.y + .5f, rr = f.x + f.w - .5f, bb = f.y + f.h - .5f;
        float const dash = 6, space = 4;

        glColor4f( accent.r, accent.g, accent.b, .9f );
        for ( float p = l; p < rr; p += dash + space )
        {
            sg_Line( p, t, std::min( p + dash, rr ), t );
            sg_Line( p, bb, std::min( p + dash, rr ), bb );
        }
        for ( float p = t; p < bb; p += dash + space )
        {
            sg_Line( l, p, l, std::min( p + dash, bb ) );
            sg_Line( rr, p, rr, std::min( p + dash, bb ) );
        }

        char const * hint = "DRAG TO MOVE   \xc2\xb7   SCROLL TO RESIZE   \xc2\xb7   ENTER TO FINISH   \xc2\xb7   ESC TO CANCEL";
        float th = std::max( 11.0f, floorf( sr_screenHeight * .014f + .5f ) );
        float hy = bb + pad + th * .8f;
        if ( hy + th > sr_screenHeight )
            hy = t - pad - th * .8f;

        // plate behind the hint so it reads over anything
        float hw = sr_TextWidthRaw( hint, th * 2.0f / sr_screenHeight ) * sr_screenWidth * .5f;
        float cx = std::max( hw * .5f + 16, std::min( sr_screenWidth - hw * .5f - 16, ( l + rr ) * .5f ) );
        Rect plate = { floorf( cx - hw * .5f - 10 ), floorf( hy - th * .5f - 6 ), floorf( hw + 20 ), floorf( th + 12 ) };
        glColor4f( .027f, .035f, .047f, .85f );
        sg_FillRounded( plate, 4 );
        glColor4f( accent.r, accent.g, accent.b, .35f );
        sg_StrokeRounded( plate, 4 );

        glColor4f( accent.r, accent.g, accent.b, 1 );
        sg_TextCentered( hint, th, cx, hy );
    }

    RenderEnd();
    sr_ResetRenderState( true );
}

// in move mode the overlay is drawn right before the swap, above menus
extern void (*sr_preSwapHook)();
static void sg_KeyOverlayPreSwap()
{
    sg_KeyOverlayRender( true );
}
static struct sgKeyOverlayHookInstaller
{
    sgKeyOverlayHookInstaller()
    {
        sr_preSwapHook = &sg_KeyOverlayPreSwap;
    }
} sg_keyOverlayHookInstaller;

// ---------------------------------------------------------------------------
// hotkeys
// ---------------------------------------------------------------------------

static uActionGlobal sg_keyOverlayMoveAction( "KEY_OVERLAY_MOVE" );
static bool sg_KeyOverlayMoveFunc( REAL x )
{
    if ( x > 0 )
    {
        if ( sg_moving )
            sg_KeyOverlayEndMove( true );
        else
            sg_KeyOverlayStartMove();
    }
    return true;
}
static uActionGlobalFunc sg_keyOverlayMoveActionFunc( &sg_keyOverlayMoveAction, &sg_KeyOverlayMoveFunc );

static uActionGlobal sg_keyOverlayToggleAction( "KEY_OVERLAY_TOGGLE" );
static bool sg_KeyOverlayToggleFunc( REAL x )
{
    if ( x > 0 )
        sg_keyOverlayEnabled = !sg_keyOverlayEnabled;
    return true;
}
static uActionGlobalFunc sg_keyOverlayToggleActionFunc( &sg_keyOverlayToggleAction, &sg_KeyOverlayToggleFunc );

#endif
