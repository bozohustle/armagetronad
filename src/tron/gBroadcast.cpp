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

// Broadcast / observer suite. See gBroadcast.h and BROADCAST_GUIDE.md.
//
// The observer's main camera (local player 1) is driven from here while that
// player has no living cycle: sg_BroadcastPreRender() computes a pose for the
// selected shot and writes it into the camera right before it is drawn, using
// real time, so camera motion is as smooth as the frame rate. eCamera::Render()
// skips its own arena clamping while BroadcastControlled() is set.

#include "aa_config.h"
#include "gBroadcast.h"
#include "gBroadcastHttp.h"
#include "gMultiview.h"
#include "zone/zShape.h"
#include "gCycle.h"
#include "gGame.h"
#include "ePlayer.h"
#include "eTeam.h"
#include "eGrid.h"
#include "eCamera.h"
#include "eAdvWall.h"
#include "eTimer.h"
#include "rScreen.h"
#include "rGL.h"
#include "rRender.h"
#include "rViewport.h"
#include "rFont.h"
#include "rTexture.h"
#include "tConfiguration.h"
#include "tDirectories.h"
#include "tRectangle.h"
#include "tSysTime.h"
#include "tString.h"
#include "tColor.h"
#include "uInput.h"
#include "uMenu.h"

#include <vector>
#include <deque>
#include <string>
#include <sstream>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <cstring>
#include <cstdlib>
#include <functional>

float sr_TextWidthRaw( char const * utf8, float height );
void  sr_DrawTextRaw( char const * utf8, float height, float x, float y );

extern bool sr_hideConsoleText;
extern bool sr_hideCenterMessages;

// ===========================================================================
// settings
// ===========================================================================

// master switches
bool sg_bcCameras = true;        // broadcast cameras while spectating
bool sg_bcAuto = false;          // auto-director
static bool sg_bcAutoShots = true;      // auto-director also picks the shot type
bool sg_bcClean = false;         // clean feed: hide the game's HUD, chat, center messages
bool sg_bcGraphics = true;       // broadcast graphics package
bool sg_bcScoreBug = true;
bool sg_bcKillFeed = true;
bool sg_bcRoster = false;
static bool sg_bcBanner = true;
static int  sg_bcLowerThird = 1;        // 0 off, 1 on every cut, 2 always
bool sg_bcNames = true;          // name tags over cycles
static int  sg_bcOperator = 1;          // operator HUD: 0 never, 1 briefly after each action, 2 always
bool sg_bcSafeArea = false;
static tString sg_bcTitle( "" );
static tString sg_bcTeamNames( "" );    // optional "Name A;Name B;..." overrides for the team order

// camera feel
static int   sg_bcTransition = 1;       // 0 = hard cuts, 1 = smooth glide between shot types
float sg_bcTransitionTime = .9f;
bool  sg_bcCutOnSwitch = true;   // switching players is always a cut (TV convention)
float sg_bcFov = 75;
static float sg_bcSmooth = 1;           // multiplier for every follow stiffness
static float sg_bcChaseDist = 13, sg_bcChaseHeight = 4.5f;
static float sg_bcHighDist = 26, sg_bcHighHeight = 34;
static float sg_bcSideDist = 15, sg_bcSideHeight = 3;
static float sg_bcOrbitRadius = 24, sg_bcOrbitHeight = 10, sg_bcOrbitSpeed = .25f;
static float sg_bcActionAngle = 52;
static float sg_bcTacticalTilt = .18f;
static float sg_bcFreeSpeed = 45;
static float sg_bcMouseSens = .0035f;

// auto-director
static float sg_bcMinShot = 4, sg_bcMaxShot = 14, sg_bcResume = 10, sg_bcDeathHold = 1.6f;

// picture in picture
static int   sg_bcPip = 0;              // 0 off, 1 tactical map, 2 rival chase, 3 target POV
static int   sg_bcPipCorner = 1;        // 0 top left, 1 top right, 2 bottom left, 3 bottom right
static float sg_bcPipSize = .26f;

// data feed
int   sg_bcHttpPort = 8642;
static bool  sg_bcHttpLan = false;
bool  sg_bcTextFiles = false;

static tString sg_bcPreset[ 4 ];

static tConfItem< bool >  c01( "BROADCAST_CAMERAS", sg_bcCameras );
static tConfItem< bool >  c02( "BROADCAST_AUTO_DIRECTOR", sg_bcAuto );
static tConfItem< bool >  c03( "BROADCAST_DIRECTOR_PICKS_SHOTS", sg_bcAutoShots );
static tConfItem< bool >  c04( "BROADCAST_CLEAN_FEED", sg_bcClean );
static tConfItem< bool >  c05( "BROADCAST_GRAPHICS", sg_bcGraphics );
static tConfItem< bool >  c06( "BROADCAST_SCORE_BUG", sg_bcScoreBug );
static tConfItem< bool >  c07( "BROADCAST_KILL_FEED", sg_bcKillFeed );
static tConfItem< bool >  c08( "BROADCAST_ROSTER", sg_bcRoster );
static tConfItem< bool >  c09( "BROADCAST_ROUND_BANNER", sg_bcBanner );
static tConfItem< int >   c10( "BROADCAST_LOWER_THIRD", sg_bcLowerThird );
static tConfItem< bool >  c11( "BROADCAST_NAME_TAGS", sg_bcNames );
static tConfItem< int >   c12( "BROADCAST_OPERATOR_HUD", sg_bcOperator );
static tConfItem< bool >  c13( "BROADCAST_SAFE_AREA", sg_bcSafeArea );
static tConfItemLine      c14( "BROADCAST_TITLE", sg_bcTitle );
static tConfItemLine      c15( "BROADCAST_TEAM_NAMES", sg_bcTeamNames );
static tConfItem< int >   c16( "BROADCAST_TRANSITION", sg_bcTransition );
static tConfItem< float > c17( "BROADCAST_TRANSITION_TIME", sg_bcTransitionTime );
static tConfItem< bool >  c18( "BROADCAST_CUT_ON_SWITCH", sg_bcCutOnSwitch );
static tConfItem< float > c19( "BROADCAST_FOV", sg_bcFov );
static tConfItem< float > c20( "BROADCAST_SMOOTHING", sg_bcSmooth );
static tConfItem< float > c21( "BROADCAST_CHASE_DISTANCE", sg_bcChaseDist );
static tConfItem< float > c22( "BROADCAST_CHASE_HEIGHT", sg_bcChaseHeight );
static tConfItem< float > c23( "BROADCAST_HIGH_DISTANCE", sg_bcHighDist );
static tConfItem< float > c24( "BROADCAST_HIGH_HEIGHT", sg_bcHighHeight );
static tConfItem< float > c25( "BROADCAST_TRACKING_DISTANCE", sg_bcSideDist );
static tConfItem< float > c26( "BROADCAST_TRACKING_HEIGHT", sg_bcSideHeight );
static tConfItem< float > c27( "BROADCAST_ORBIT_RADIUS", sg_bcOrbitRadius );
static tConfItem< float > c28( "BROADCAST_ORBIT_HEIGHT", sg_bcOrbitHeight );
static tConfItem< float > c29( "BROADCAST_ORBIT_SPEED", sg_bcOrbitSpeed );
static tConfItem< float > c30( "BROADCAST_ACTION_ANGLE", sg_bcActionAngle );
static tConfItem< float > c31( "BROADCAST_TACTICAL_TILT", sg_bcTacticalTilt );
static tConfItem< float > c32( "BROADCAST_FREE_SPEED", sg_bcFreeSpeed );
static tConfItem< float > c33( "BROADCAST_MOUSE_SENSITIVITY", sg_bcMouseSens );
static tConfItem< float > c34( "BROADCAST_DIRECTOR_MIN_SHOT", sg_bcMinShot );
static tConfItem< float > c35( "BROADCAST_DIRECTOR_MAX_SHOT", sg_bcMaxShot );
static tConfItem< float > c36( "BROADCAST_DIRECTOR_RESUME", sg_bcResume );
static tConfItem< float > c37( "BROADCAST_DIRECTOR_DEATH_HOLD", sg_bcDeathHold );
static tConfItem< int >   c38( "BROADCAST_PIP", sg_bcPip );
static tConfItem< int >   c39( "BROADCAST_PIP_CORNER", sg_bcPipCorner );
static tConfItem< float > c40( "BROADCAST_PIP_SIZE", sg_bcPipSize );
static tConfItem< int >   c41( "BROADCAST_HTTP_PORT", sg_bcHttpPort );
static tConfItem< bool >  c42( "BROADCAST_HTTP_LAN", sg_bcHttpLan );
static tConfItem< bool >  c43( "BROADCAST_TEXT_FILES", sg_bcTextFiles );
static tConfItemLine      c44( "BROADCAST_PRESET_1", sg_bcPreset[ 0 ] );
static tConfItemLine      c45( "BROADCAST_PRESET_2", sg_bcPreset[ 1 ] );
static tConfItemLine      c46( "BROADCAST_PRESET_3", sg_bcPreset[ 2 ] );
static tConfItemLine      c47( "BROADCAST_PRESET_4", sg_bcPreset[ 3 ] );

// fortress, speed/rubber gauge
bool sg_bcGauge = true;                 // speed / rubber / brake gauge of the watched player
bool sg_bcFortress = true;              // fortress status under the score bug
static float sg_bcFortressHeight = 1;   // fortress camera height factor
static tConfItem< bool >  c48( "BROADCAST_GAUGE", sg_bcGauge );
static tConfItem< bool >  c49( "BROADCAST_FORTRESS_STATUS", sg_bcFortress );
static tConfItem< float > c50( "BROADCAST_FORTRESS_HEIGHT", sg_bcFortressHeight );

// multiview on a second monitor
bool sg_bcMultiview = false;
int  sg_bcMvDisplay = -1;               // monitor index, -1 = first monitor the game is not on
bool sg_bcMvWindowed = false;
float sg_bcMvFps = 20;                  // refreshes per second of each tile
int  sg_bcMvTileWidth = 640;            // pixels per tile (16:9)
static int sg_bcMvPerFrame = 2;         // most tiles rendered in one game frame
static int sg_bcNumberKeys = 2;         // number row: 0 follow slots, 1 take tiles, 2 take tiles while the multiview is open
static tString sg_bcMvTile[ 9 ] = {
    tString( "ACTION" ), tString( "TACTICAL" ), tString( "FORTRESS ZONE1" ),
    tString( "FORTRESS ZONE2" ), tString( "CHASE ATTACK1" ), tString( "CHASE ATTACK2" ),
    tString( "CHASE HOT1" ), tString( "HIGH HOT2" ), tString( "POV TARGET" ) };
static tConfItem< bool >  c51( "BROADCAST_MULTIVIEW", sg_bcMultiview );
static tConfItem< int >   c52( "BROADCAST_MULTIVIEW_DISPLAY", sg_bcMvDisplay );
static tConfItem< bool >  c53( "BROADCAST_MULTIVIEW_WINDOWED", sg_bcMvWindowed );
static tConfItem< float > c54( "BROADCAST_MULTIVIEW_FPS", sg_bcMvFps );
static tConfItem< int >   c55( "BROADCAST_MULTIVIEW_TILE_WIDTH", sg_bcMvTileWidth );
static tConfItem< int >   c56( "BROADCAST_MULTIVIEW_TILES_PER_FRAME", sg_bcMvPerFrame );
static tConfItem< int >   c57( "BROADCAST_NUMBER_KEYS", sg_bcNumberKeys );
static tConfItemLine      c58( "BROADCAST_MULTIVIEW_TILE_1", sg_bcMvTile[ 0 ] );
static tConfItemLine      c59( "BROADCAST_MULTIVIEW_TILE_2", sg_bcMvTile[ 1 ] );
static tConfItemLine      c60( "BROADCAST_MULTIVIEW_TILE_3", sg_bcMvTile[ 2 ] );
static tConfItemLine      c61( "BROADCAST_MULTIVIEW_TILE_4", sg_bcMvTile[ 3 ] );
static tConfItemLine      c62( "BROADCAST_MULTIVIEW_TILE_5", sg_bcMvTile[ 4 ] );
static tConfItemLine      c63( "BROADCAST_MULTIVIEW_TILE_6", sg_bcMvTile[ 5 ] );
static tConfItemLine      c64( "BROADCAST_MULTIVIEW_TILE_7", sg_bcMvTile[ 6 ] );
static tConfItemLine      c65( "BROADCAST_MULTIVIEW_TILE_8", sg_bcMvTile[ 7 ] );
static tConfItemLine      c66( "BROADCAST_MULTIVIEW_TILE_9", sg_bcMvTile[ 8 ] );

// widget layout: "x y scale" of each widget's anchor (fractions of the screen), empty = default place
enum WidgetId { W_SCOREBUG, W_FORTRESS, W_KILLFEED, W_LOWER, W_ROSTER, W_BANNER, W_GAUGE, W_PIP, W_COUNT };
static char const * const sg_widgetNames[ W_COUNT ] = { "SCORE BUG", "FORTRESS STATUS", "KILL FEED", "NAME CARD", "ROSTER", "ROUND BANNER", "SPEED / RUBBER", "PICTURE-IN-PICTURE" };
static tString sg_bcLayout[ W_COUNT ];
static tConfItemLine      c67( "BROADCAST_LAYOUT_SCOREBUG", sg_bcLayout[ W_SCOREBUG ] );
static tConfItemLine      c68( "BROADCAST_LAYOUT_FORTRESS", sg_bcLayout[ W_FORTRESS ] );
static tConfItemLine      c69( "BROADCAST_LAYOUT_KILLFEED", sg_bcLayout[ W_KILLFEED ] );
static tConfItemLine      c70( "BROADCAST_LAYOUT_NAMECARD", sg_bcLayout[ W_LOWER ] );
static tConfItemLine      c71( "BROADCAST_LAYOUT_ROSTER", sg_bcLayout[ W_ROSTER ] );
static tConfItemLine      c72( "BROADCAST_LAYOUT_BANNER", sg_bcLayout[ W_BANNER ] );
static tConfItemLine      c73( "BROADCAST_LAYOUT_GAUGE", sg_bcLayout[ W_GAUGE ] );
static tConfItemLine      c74( "BROADCAST_LAYOUT_PIP", sg_bcLayout[ W_PIP ] );

// v2.1: gauge contents
static tString sg_bcGaugeHide( "TACTICAL" );    // shots during which the gauge is hidden
bool sg_bcGaugeSpeed = true, sg_bcGaugeRubber = true, sg_bcGaugeBrake = true, sg_bcGaugeName = true;
static tConfItemLine      c75( "BROADCAST_GAUGE_HIDE_ON", sg_bcGaugeHide );
static tConfItem< bool >  c76( "BROADCAST_GAUGE_SPEED", sg_bcGaugeSpeed );
static tConfItem< bool >  c77( "BROADCAST_GAUGE_RUBBER", sg_bcGaugeRubber );
static tConfItem< bool >  c78( "BROADCAST_GAUGE_BRAKE", sg_bcGaugeBrake );
static tConfItem< bool >  c79( "BROADCAST_GAUGE_NAME", sg_bcGaugeName );

// v2.1: fortress camera
bool  sg_bcFortressFollow = false;      // false: a still, wide view of the whole base; true: frames the fight (v2.0)
static float sg_bcFortressDistance = 1.25f; // distance factor of the still view
static float sg_bcFortressAngle = 50;   // elevation in degrees
static tConfItem< bool >  c80( "BROADCAST_FORTRESS_FOLLOW", sg_bcFortressFollow );
static tConfItem< float > c81( "BROADCAST_FORTRESS_DISTANCE", sg_bcFortressDistance );
static tConfItem< float > c82( "BROADCAST_FORTRESS_ANGLE", sg_bcFortressAngle );

// v2.1: name tags, automatic camera changes
bool sg_bcNamesAlways = true;           // name tags never fade out and show in every camera
bool sg_bcCaptureCut = false;           // change cameras by themselves when a fortress is captured
bool sg_bcFollowOnDeath = true;         // when the watched player dies, move to the killer
static bool sg_bcFortressAlarm = true;  // auto-director cuts to a fortress that is about to fall
static tConfItem< bool >  c83( "BROADCAST_NAME_TAGS_ALWAYS", sg_bcNamesAlways );
static tConfItem< bool >  c84( "BROADCAST_CAPTURE_CUT", sg_bcCaptureCut );
static tConfItem< bool >  c85( "BROADCAST_FOLLOW_ON_DEATH", sg_bcFollowOnDeath );
static tConfItem< bool >  c86( "BROADCAST_DIRECTOR_FORTRESS_ALARM", sg_bcFortressAlarm );

// v2.1: picture in picture sources (same "SHOT SUBJECT" format as the multiview tiles)
static tString sg_bcPipSource( "TACTICAL" );                 // what the PiP shows
static tString sg_bcPipSubject( "RIVAL" );                   // who a player shot put in the PiP follows
static tString sg_bcPipCycle( "TACTICAL;CHASE RIVAL;POV TARGET;FORTRESS ZONE1;FORTRESS ZONE2;ACTION" );  // Shift+F7 steps through these
static tString sg_bcPipSizes( "0.2 0.26 0.34" );             // sizes the PiP size key steps through
static tConfItemLine      c87( "BROADCAST_PIP_SOURCE", sg_bcPipSource );
static tConfItemLine      c88( "BROADCAST_PIP_SUBJECT", sg_bcPipSubject );
static tConfItemLine      c89( "BROADCAST_PIP_CYCLE", sg_bcPipCycle );
static tConfItemLine      c90( "BROADCAST_PIP_SIZES", sg_bcPipSizes );

// v2.1: between rounds
bool sg_bcIntermission = true;
static bool sg_bcIntermissionStandings = true;
static tString sg_bcIntermissionTitle( "" );    // empty: BROADCAST_TITLE
static tString sg_bcIntermissionText( "" );     // an extra line (sponsor, socials, next match)
static tString sg_bcIntermissionImage( "" );    // a picture file in the data or settings folder, e.g. textures/logo.png
static tConfItem< bool >  c91( "BROADCAST_INTERMISSION", sg_bcIntermission );
static tConfItem< bool >  c92( "BROADCAST_INTERMISSION_STANDINGS", sg_bcIntermissionStandings );
static tConfItemLine      c93( "BROADCAST_INTERMISSION_TITLE", sg_bcIntermissionTitle );
static tConfItemLine      c94( "BROADCAST_INTERMISSION_TEXT", sg_bcIntermissionText );
static tConfItemLine      c95( "BROADCAST_INTERMISSION_IMAGE", sg_bcIntermissionImage );

// v2.1: team view on a third monitor: a wide shot of every player of one team
bool  sg_bcTeamView = false;
int   sg_bcTvDisplay = -1;
bool  sg_bcTvWindowed = false;
float sg_bcTvFps = 15;
static int   sg_bcTvTileWidth = 640;
static int   sg_bcTvPerFrame = 1;
static tString sg_bcTvShot( "HIGH" );
static float sg_bcTvZoom = 1.5f;         // distance factor: wider than the program's shot
static float sg_bcTvFov = 0;             // 0 = BROADCAST_FOV
static bool  sg_bcTvTakeShot = true;     // taking a tile also takes its shot (else only the player)
static int   sg_bcTvTeam = 0;            // which team is shown (in team order)
static tConfItem< bool >  c96( "BROADCAST_TEAMVIEW", sg_bcTeamView );
static tConfItem< int >   c97( "BROADCAST_TEAMVIEW_DISPLAY", sg_bcTvDisplay );
static tConfItem< bool >  c98( "BROADCAST_TEAMVIEW_WINDOWED", sg_bcTvWindowed );
static tConfItem< float > c99( "BROADCAST_TEAMVIEW_FPS", sg_bcTvFps );
static tConfItem< int >   c100( "BROADCAST_TEAMVIEW_TILE_WIDTH", sg_bcTvTileWidth );
static tConfItem< int >   c101( "BROADCAST_TEAMVIEW_TILES_PER_FRAME", sg_bcTvPerFrame );
static tConfItemLine      c102( "BROADCAST_TEAMVIEW_SHOT", sg_bcTvShot );
static tConfItem< float > c103( "BROADCAST_TEAMVIEW_ZOOM", sg_bcTvZoom );
static tConfItem< float > c104( "BROADCAST_TEAMVIEW_FOV", sg_bcTvFov );
static tConfItem< bool >  c105( "BROADCAST_TEAMVIEW_TAKE_SHOT", sg_bcTvTakeShot );
static tConfItem< int >   c106( "BROADCAST_TEAMVIEW_TEAM", sg_bcTvTeam );
static bool  sg_bcShiftPip = true;       // Shift + a shot key puts that shot in the PiP
static tConfItem< bool >  c107( "BROADCAST_PIP_SHIFT_KEYS", sg_bcShiftPip );

// ===========================================================================
// small helpers
// ===========================================================================

static inline float Clamp( float v, float lo, float hi ){ return v < lo ? lo : ( v > hi ? hi : v ); }
static Uint16 sg_keyMod = 0;   // modifier keys of the last key press
static inline int KeyMod(){ return sg_keyMod | SDL_GetModState(); }
static inline float Smoothstep( float t ){ t = Clamp( t, 0, 1 ); return t * t * ( 3 - 2 * t ); }
static inline float Approach( float k, float dt ){ return k <= 0 ? 1 : 1 - std::exp( -k * dt ); }

static double Now(){ return tRealSysTimeFloat(); }

static eCoord Normalized( eCoord v, eCoord fallback = eCoord( 1, 0 ) )
{
    REAL n = v.Norm();
    if( n < 1e-5 ) return fallback;
    return v * ( 1 / n );
}

static eCoord Rotate( eCoord v, float a )
{
    float c = std::cos( a ), s = std::sin( a );
    return eCoord( v.x * c - v.y * s, v.x * s + v.y * c );
}

struct Col
{
    float r, g, b, a;
    Col( float r_ = 1, float g_ = 1, float b_ = 1, float a_ = 1 ): r( r_ ), g( g_ ), b( b_ ), a( a_ ){}
    Col A( float x ) const { return Col( r, g, b, a * x ); }
    void Set( float alpha = 1 ) const { glColor4f( r, g, b, a * alpha ); }
};

// keep dark player colours readable on dark panels
static Col Lift( Col c )
{
    float lum = .3f * c.r + .59f * c.g + .11f * c.b;
    float t = lum < .5f ? ( .5f - lum ) / .5f * .7f : 0;
    return Col( c.r + ( 1 - c.r ) * t, c.g + ( 1 - c.g ) * t, c.b + ( 1 - c.b ) * t, c.a );
}

static Col TeamCol( eTeam const * t )
{
    if( !t ) return Col( .6f, .6f, .6f );
    return Col( t->R() / 15.f, t->G() / 15.f, t->B() / 15.f );
}

static Col PlayerCol( ePlayerNetID const * p )
{
    REAL r = 1, g = 1, b = 1;
    if( p ) p->Color( r, g, b );
    return Col( Clamp( r, 0, 1 ), Clamp( g, 0, 1 ), Clamp( b, 0, 1 ) );
}

static std::string Hex( Col c )
{
    char buf[ 16 ];
    snprintf( buf, sizeof( buf ), "#%02x%02x%02x", int( Clamp( c.r, 0, 1 ) * 255 ), int( Clamp( c.g, 0, 1 ) * 255 ), int( Clamp( c.b, 0, 1 ) * 255 ) );
    return buf;
}

static std::string JsonEscape( std::string const & s )
{
    std::string o;
    for( unsigned char c: s )
    {
        switch( c )
        {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\r': break;
        case '\t': o += ' '; break;
        default:
            if( c < 0x20 ) break;
            o += char( c );
        }
    }
    return o;
}

static std::string Upper( std::string s )
{
    for( char & c: s ) if( c >= 'a' && c <= 'z' ) c = c - 'a' + 'A';
    return s;
}

// ---------------------------------------------------------------------------
// 2D drawing in pixels (origin top left)
// ---------------------------------------------------------------------------

static float sg_ui = 1;   // pixels per 1080p pixel

static inline float GX( float px ){ return px * 2.0f / sr_screenWidth - 1.0f; }
static inline float GY( float py ){ return 1.0f - py * 2.0f / sr_screenHeight; }

// widget transform: everything a widget draws in its default pixel coordinates p
// lands at u + ( p - a ) * k on screen (the layout editor moves and scales widgets)
struct Xf { float ax = 0, ay = 0, ux = 0, uy = 0, k = 1; };
static Xf sg_xf;
static bool sg_bbOn = false;
static float sg_bb[ 4 ];   // screen bounding box of what was drawn since BeginBBox: x0 y0 x1 y1

static inline float TX( float x ){ return sg_xf.ux + ( x - sg_xf.ax ) * sg_xf.k; }
static inline float TY( float y ){ return sg_xf.uy + ( y - sg_xf.ay ) * sg_xf.k; }
static void Grow( float x, float y )
{
    if( !sg_bbOn ) return;
    sg_bb[ 0 ] = std::min( sg_bb[ 0 ], x ); sg_bb[ 1 ] = std::min( sg_bb[ 1 ], y );
    sg_bb[ 2 ] = std::max( sg_bb[ 2 ], x ); sg_bb[ 3 ] = std::max( sg_bb[ 3 ], y );
}
static void BeginBBox(){ sg_bbOn = true; sg_bb[ 0 ] = sg_bb[ 1 ] = 1e9f; sg_bb[ 2 ] = sg_bb[ 3 ] = -1e9f; }
static bool EndBBox(){ sg_bbOn = false; return sg_bb[ 2 ] >= sg_bb[ 0 ]; }

static void V( float x, float y ){ float sx = TX( x ), sy = TY( y ); Grow( sx, sy ); glVertex2f( GX( sx ), GY( sy ) ); }

static void Rect( float x, float y, float w, float h )
{
    BeginQuads();
    V( x, y ); V( x + w, y ); V( x + w, y + h ); V( x, y + h );
    RenderEnd();
}

static void RectGradH( float x, float y, float w, float h, Col a, Col b )
{
    BeginQuads();
    a.Set(); V( x, y );
    b.Set(); V( x + w, y );
    b.Set(); V( x + w, y + h );
    a.Set(); V( x, y + h );
    RenderEnd();
}

static void Frame( float x, float y, float w, float h, float t )
{
    Rect( x, y, w, t );
    Rect( x, y + h - t, w, t );
    Rect( x, y, t, h );
    Rect( x + w - t, y, t, h );
}

static void Line( float x1, float y1, float x2, float y2 )
{
    BeginLines();
    V( x1, y1 ); V( x2, y2 );
    RenderEnd();
}

// ring segment from angle a0 to a1 (radians, 0 = right, counter-clockwise on screen)
static void Arc( float cx, float cy, float r0, float r1, float a0, float a1, int seg = 40 )
{
    if( seg < 1 ) seg = 1;
    BeginQuads();
    for( int i = 0; i < seg; ++i )
    {
        float b0 = a0 + ( a1 - a0 ) * i / seg, b1 = a0 + ( a1 - a0 ) * ( i + 1 ) / seg;
        V( cx + std::cos( b0 ) * r0, cy - std::sin( b0 ) * r0 );
        V( cx + std::cos( b0 ) * r1, cy - std::sin( b0 ) * r1 );
        V( cx + std::cos( b1 ) * r1, cy - std::sin( b1 ) * r1 );
        V( cx + std::cos( b1 ) * r0, cy - std::sin( b1 ) * r0 );
    }
    RenderEnd();
}

static float TextW( std::string const & s, float px )
{
    return sr_TextWidthRaw( s.c_str(), px * 2.0f / sr_screenHeight ) * sr_screenWidth * .5f;
}

// align: 0 left, 1 centre, 2 right; y is the top of the line
static void Text( std::string const & s, float px, float x, float y, Col c, int align = 0, float maxW = 0 )
{
    std::string str = s;
    float w = TextW( str, px );
    if( maxW > 0 && w > maxW )
    {
        while( str.size() > 1 && TextW( str + "..", px ) > maxW ) str.erase( str.size() - 1 );
        str += "..";
        w = TextW( str, px );
    }
    if( align == 1 ) x -= w * .5f;
    else if( align == 2 ) x -= w;
    c.Set();
    float k = sg_xf.k;
    Grow( TX( x ), TY( y ) ); Grow( TX( x + w ), TY( y + px ) );
    sr_DrawTextRaw( str.c_str(), px * k * 2.0f / sr_screenHeight, GX( TX( x ) ), GY( TY( y ) + px * k * .8f ) );
    glDisable( GL_TEXTURE_2D );
}

static void Begin2D()
{
    sr_ResetRenderState( true );
    glDisable( GL_TEXTURE_2D );
    glDisable( GL_DEPTH_TEST );
    glEnable( GL_BLEND );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    glDisable( GL_ALPHA_TEST );
    glLineWidth( 1 );
}

// ---------------------------------------------------------------------------
// widget layout (positions saved in BROADCAST_LAYOUT_*, edited with the layout editor)
// ---------------------------------------------------------------------------

static bool sg_editing = false;           // layout editor open
static float sg_widgetBox[ W_COUNT ][ 4 ]; // last drawn screen box: x0 y0 x1 y1
static bool sg_widgetDrawn[ W_COUNT ];

static void DefaultAnchor( int w, float & ax, float & ay );

// user placement: anchor position (fraction of the screen) and scale
static bool Placement( int w, float & x, float & y, float & k )
{
    std::istringstream in( sg_bcLayout[ w ].c_str() );
    if( !( in >> x >> y ) ) return false;
    if( !( in >> k ) ) k = 1;
    k = Clamp( k, .3f, 3 );
    return true;
}

static void SetPlacement( int w, float x, float y, float k )
{
    char buf[ 64 ];
    snprintf( buf, sizeof( buf ), "%.4f %.4f %.2f", Clamp( x, -.2f, 1.2f ), Clamp( y, -.2f, 1.2f ), Clamp( k, .3f, 3 ) );
    sg_bcLayout[ w ] = buf;
}

static void BeginWidget( int w )
{
    float ax, ay;
    DefaultAnchor( w, ax, ay );
    sg_xf = Xf();
    sg_xf.ax = sg_xf.ux = ax;
    sg_xf.ay = sg_xf.uy = ay;
    float x, y, k;
    if( Placement( w, x, y, k ) )
    {
        sg_xf.ux = x * sr_screenWidth;
        sg_xf.uy = y * sr_screenHeight;
        sg_xf.k = k;
    }
    BeginBBox();
}

static void EndWidget( int w )
{
    sg_widgetDrawn[ w ] = EndBBox();
    for( int i = 0; i < 4; ++i ) sg_widgetBox[ w ][ i ] = sg_bb[ i ];
    sg_xf = Xf();
}

// broadcast palette
static Col const C_PANEL( .035f, .043f, .059f, .86f );
static Col const C_PANEL2( .07f, .082f, .105f, .92f );
static Col const C_TEXT( .95f, .97f, 1, 1 );
static Col const C_DIM( .6f, .66f, .74f, 1 );
static Col const C_ACCENT( .25f, .86f, 1, 1 );
static Col const C_RED( 1, .3f, .26f, 1 );

// ===========================================================================
// world snapshot
// ===========================================================================

struct Entry
{
    ePlayerNetID * p;
    gCycle * c;
    eTeam * team;
    bool alive;
    eCoord pos, dir;
    float speed;
    int slot;       // 1..n, stable order: by team, then join order
    Col col;
};

static std::vector< Entry > sg_world;
static bool sg_teamGame = false;
static tRectangle sg_bounds;
static bool sg_haveBounds = false;

static void BuildWorld()
{
    sg_world.clear();
    sg_haveBounds = false;
    if( se_rimWalls.Len() > 0 )
    {
        sg_bounds = eWallRim::GetBounds();
        sg_haveBounds = sg_bounds.GetHigh().x > sg_bounds.GetLow().x && sg_bounds.GetHigh().y > sg_bounds.GetLow().y;
    }

    // players in team order, spectators left out
    std::vector< ePlayerNetID * > order;
    for( int t = 0; t < eTeam::teams.Len(); ++t )
    {
        eTeam * team = eTeam::teams( t );
        for( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
            if( se_PlayerNetIDs( i )->CurrentTeam() == team ) order.push_back( se_PlayerNetIDs( i ) );
    }
    // players with a cycle but no team (should not happen, but be safe)
    for( int i = 0; i < se_PlayerNetIDs.Len(); ++i )
    {
        ePlayerNetID * p = se_PlayerNetIDs( i );
        if( !p->CurrentTeam() && p->Object() && std::find( order.begin(), order.end(), p ) == order.end() ) order.push_back( p );
    }

    sg_teamGame = false;
    for( int t = 0; t < eTeam::teams.Len(); ++t )
        if( eTeam::teams( t )->NumPlayers() > 1 ) sg_teamGame = true;

    int slot = 0;
    for( ePlayerNetID * p: order )
    {
        Entry e;
        e.p = p;
        e.c = dynamic_cast< gCycle * >( p->Object() );
        e.team = p->CurrentTeam();
        e.alive = e.c && e.c->Alive();
        e.pos = e.c ? eCoord( e.c->PredictPosition() ) : eCoord( 0, 0 );
        e.dir = e.c ? e.c->Direction() : eCoord( 1, 0 );
        e.speed = e.c ? e.c->Speed() : 0;
        e.slot = ++slot;
        e.col = e.c ? Col( e.c->color_.r_, e.c->color_.g_, e.c->color_.b_ ) : PlayerCol( p );
        sg_world.push_back( e );
    }
}

static Entry * Find( ePlayerNetID const * p )
{
    if( !p ) return 0;
    for( Entry & e: sg_world ) if( e.p == p ) return &e;
    return 0;
}

static int AliveCount()
{
    int n = 0;
    for( Entry const & e: sg_world ) if( e.alive ) ++n;
    return n;
}

static bool Enemies( Entry const & a, Entry const & b )
{
    if( &a == &b ) return false;
    if( !sg_teamGame ) return true;
    return a.team != b.team;
}

static Entry * NearestEnemy( Entry const & me, float * dist = 0 )
{
    Entry * best = 0;
    float bd = 1e9;
    for( Entry & e: sg_world )
    {
        if( !e.alive || !Enemies( me, e ) ) continue;
        float d = ( e.pos - me.pos ).Norm();
        if( d < bd ) { bd = d; best = &e; }
    }
    if( dist ) *dist = bd;
    return best;
}

static std::string TeamName( eTeam const * team )
{
    if( !team ) return "";
    // optional overrides by team order
    std::string over( sg_bcTeamNames.c_str() );
    if( !over.empty() )
    {
        int idx = 0;
        for( int t = 0; t < eTeam::teams.Len(); ++t ) if( eTeam::teams( t ) == team ) { idx = t; break; }
        std::stringstream ss( over );
        std::string item;
        int i = 0;
        while( std::getline( ss, item, ';' ) )
        {
            if( i == idx )
            {
                while( !item.empty() && item[ 0 ] == ' ' ) item.erase( 0, 1 );
                if( !item.empty() ) return item;
            }
            ++i;
        }
    }
    return std::string( tColoredString::RemoveColors( team->Name().c_str() ).c_str() );
}

static std::string PName( ePlayerNetID const * p )
{
    return p ? std::string( p->GetName().c_str() ) : std::string( "" );
}

// ---------------------------------------------------------------------------
// fortress zones
// ---------------------------------------------------------------------------

struct FZone
{
    zShape * shape;
    eCoord pos;
    float r;
    float rMax;            // largest radius seen this round (the zone shrinks when it collapses)
    Col col;
    eTeam * team;          // owner, 0 if not a fortress
    float conquest;        // 0..1, from the zone's spin (the server speeds it up while it is being taken)
    int enemiesIn, ownersIn;
    float threat;          // 0..1 how urgent this fortress is for the director
};

static std::vector< FZone > sg_zones;          // fortress zones only, in team order
static std::vector< std::pair< zShape *, eTeam * > > sg_zoneOwner;   // remembered for the round (a taken zone turns grey)
static bool sg_fortress = false;
static std::vector< std::pair< zShape *, float > > sg_zonePeak;      // highest conquest seen, for the capture event
static std::vector< std::pair< zShape *, float > > sg_zoneBase;      // slowest spin seen (the resting speed)
static std::vector< std::pair< zShape *, float > > sg_zoneRMax;      // largest radius seen

static eTeam * ZoneOwner( zShape * s )
{
    for( auto & z: sg_zoneOwner ) if( z.first == s ) return z.second;
    return 0;
}

static void BuildZones()
{
    sg_zones.clear();
    eGrid * grid = eGrid::CurrentGrid();
    if( !grid ) { sg_fortress = false; return; }
    tList< eGameObject > const & objects = grid->GameObjects();
    std::vector< FZone > unowned;
    for( int i = 0; i < objects.Len(); ++i )
    {
        zShape * shape = dynamic_cast< zShape * >( objects( i ) );
        if( !shape ) continue;
        rColor c = shape->getColor();
        if( c.a_ <= 0 ) continue;
        FZone z;
        z.shape = shape;
        bool circle = dynamic_cast< zShapeCircle * >( shape ) != NULL;
        z.pos = circle ? eCoord( shape->Position() ) : eCoord( shape->findCenter() );
        z.r = circle ? shape->calcBoundSq() : std::sqrt( std::fabs( shape->calcBoundSq() ) );
        if( !( z.r > 0 ) ) continue;
        {
            float * rm = 0;
            for( auto & b: sg_zoneRMax ) if( b.first == shape ) rm = &b.second;
            if( !rm ) { sg_zoneRMax.push_back( std::make_pair( shape, z.r ) ); rm = &sg_zoneRMax.back().second; }
            *rm = std::max( *rm, z.r );
            z.rMax = *rm;
        }
        z.col = Col( c.r_, c.g_, c.b_ );
        z.team = ZoneOwner( shape );
        if( !z.team )
        {
            // a zone in a team's colour is that team's fortress
            float best = .3f;
            for( int t = 0; t < eTeam::teams.Len(); ++t )
            {
                eTeam * team = eTeam::teams( t );
                if( team->NumPlayers() == 0 ) continue;
                Col tc = TeamCol( team );
                float d = std::fabs( z.col.r - tc.r ) + std::fabs( z.col.g - tc.g ) + std::fabs( z.col.b - tc.b );
                if( d < best ) { best = d; z.team = team; }
            }
            if( z.team ) sg_zoneOwner.push_back( std::make_pair( shape, z.team ) );
        }
        // the server spins a fortress at .3 + conquest^2 * 5.71 rad/s; measure from the slowest spin seen
        float omega = std::fabs( float( shape->GetRotationSpeed() ) );
        float * base = 0;
        for( auto & b: sg_zoneBase ) if( b.first == shape ) base = &b.second;
        if( !base ) { sg_zoneBase.push_back( std::make_pair( shape, std::min( omega, .3f ) ) ); base = &sg_zoneBase.back().second; }
        *base = std::min( *base, omega );
        z.conquest = Clamp( std::sqrt( std::max( 0.0f, omega - std::max( *base, .3f ) ) / 5.712f ), 0, 1 );
        if( z.conquest < .03f ) z.conquest = 0;
        z.enemiesIn = z.ownersIn = 0;
        z.threat = 0;
        if( z.team ) sg_zones.push_back( z );
        else
        {
            // not team coloured: win zones (green) and death zones (red) are not fortresses
            bool win = z.col.g > .6f && z.col.r < .45f && z.col.b < .45f;
            bool death = z.col.r > .6f && z.col.g < .4f && z.col.b < .4f;
            if( !win && !death ) unowned.push_back( z );
        }
    }
    // servers that recolour their zones: give each remaining zone to the team whose players are closest
    if( sg_zones.empty() && unowned.size() >= 2 && se_GameTime() < 8 )
    {
        for( FZone & z: unowned )
        {
            eTeam * best = 0;
            float bd = 1e9;
            for( Entry const & e: sg_world )
            {
                if( !e.team || !e.c ) continue;
                float d = ( e.pos - z.pos ).Norm();
                if( d < bd ) { bd = d; best = e.team; }
            }
            if( best ) { z.team = best; sg_zoneOwner.push_back( std::make_pair( z.shape, best ) ); sg_zones.push_back( z ); }
        }
    }
    // team order
    std::stable_sort( sg_zones.begin(), sg_zones.end(), []( FZone const & a, FZone const & b )
    {
        int ia = 0, ib = 0;
        for( int t = 0; t < eTeam::teams.Len(); ++t ) { if( eTeam::teams( t ) == a.team ) ia = t; if( eTeam::teams( t ) == b.team ) ib = t; }
        return ia < ib;
    } );
    for( FZone & z: sg_zones )
    {
        for( Entry const & e: sg_world )
        {
            if( !e.alive || se_GameTime() < .5f ) continue;     // everyone is still on the spawn line
            if( ( e.pos - z.pos ).Norm() > z.r ) continue;
            if( e.team == z.team ) ++z.ownersIn; else ++z.enemiesIn;
        }
        z.threat = Clamp( z.conquest * 1.2f + ( z.enemiesIn > 0 ? .35f : 0 ), 0, 1 );
    }
    sg_fortress = !sg_zones.empty();
}

static FZone * ZoneAt( int i )
{
    if( sg_zones.empty() ) return 0;
    int n = int( sg_zones.size() );
    return &sg_zones[ ( i % n + n ) % n ];
}

static int MostThreatened()
{
    int best = 0;
    float bt = -1;
    for( size_t i = 0; i < sg_zones.size(); ++i ) if( sg_zones[ i ].threat > bt ) { bt = sg_zones[ i ].threat; best = int( i ); }
    return best;
}

// distance from e to the nearest enemy fortress, in fortress radii (large if none)
static float AttackDepth( Entry const & e, int * zone = 0 )
{
    float best = 1e9;
    for( size_t i = 0; i < sg_zones.size(); ++i )
    {
        FZone const & z = sg_zones[ i ];
        if( z.team == e.team ) continue;
        float d = ( e.pos - z.pos ).Norm() / std::max( 1.0f, z.r );
        if( d < best ) { best = d; if( zone ) *zone = int( i ); }
    }
    return best;
}

// distance to the own fortress in radii, if enemies are in or near it (large otherwise)
static float DefendDepth( Entry const & e, int * zone = 0 )
{
    float best = 1e9;
    for( size_t i = 0; i < sg_zones.size(); ++i )
    {
        FZone const & z = sg_zones[ i ];
        if( z.team != e.team || z.enemiesIn == 0 ) continue;
        float d = ( e.pos - z.pos ).Norm() / std::max( 1.0f, z.r );
        if( d < best ) { best = d; if( zone ) *zone = int( i ); }
    }
    return best;
}

// ===========================================================================
// shots and camera rigs
// ===========================================================================

enum Shot { S_CHASE, S_HIGH, S_POV, S_SIDE, S_ORBIT, S_DUEL, S_ACTION, S_TACTICAL, S_FIXED, S_FREE, S_FORTRESS, S_COUNT };
static char const * const sg_shotNames[ S_COUNT ] = { "CHASE", "HIGH CHASE", "POV", "TRACKING", "ORBIT", "DUEL", "ACTION", "TACTICAL", "FIXED", "FREE", "FORTRESS" };

struct Pose
{
    eCoord eye;
    float eyeZ;
    eCoord look;
    float lookZ;
    float fov;
};

static Pose Lerp( Pose const & a, Pose const & b, float t )
{
    Pose r;
    r.eye = a.eye + ( b.eye - a.eye ) * t;
    r.eyeZ = a.eyeZ + ( b.eyeZ - a.eyeZ ) * t;
    r.look = a.look + ( b.look - a.look ) * t;
    r.lookZ = a.lookZ + ( b.lookZ - a.lookZ ) * t;
    r.fov = a.fov + ( b.fov - a.fov ) * t;
    return r;
}

struct Rig
{
    Pose cur;
    bool have = false;
    eCoord dirSmooth = eCoord( 1, 0 );
    ePlayerNetID * dirOwner = 0;
    float orbit = 0;
    float actionYaw = -1.2f;
    float duelSide = 1;
    eCoord lastDir = eCoord( 0, 1 );
    int zone = 0;            // fortress shot: which fortress
    int fixed = -1;          // fixed shot: which camera (-1 = the operator's choice)
    float zoomMul = 1;       // extra distance factor (team view: wider shots)
    float fov = 0;           // lens override, 0 = BROADCAST_FOV
};

static Rig sg_main, sg_pipRig;

// per-shot operator adjustments (zoom = distance factor, lift = height factor)
static float sg_zoom[ S_COUNT ], sg_lift[ S_COUNT ];
static struct ZoomInit { ZoomInit(){ for( int i = 0; i < S_COUNT; ++i ) sg_zoom[ i ] = sg_lift[ i ] = 1; } } sg_zoomInit;

// free camera
static eCoord sg_freePos( 0, 0 );
static float sg_freeZ = 40, sg_freeYaw = 0, sg_freePitch = -.6f, sg_freeSpeedMul = 1;
static bool sg_freeInit = false;
static bool sg_hold[ 6 ];   // up, down, left, right, raise, lower
static bool sg_mouseLook = false;

// fixed shots
static int sg_fixedIndex = 0;
static int sg_presetSaveSlot = 0;

static float VerticalFov( float fov )
{
    float aspect = sr_screenHeight > 0 ? float( sr_screenWidth ) / sr_screenHeight : 1.7778f;
    if( aspect > 5.0f / 3.0f ) aspect = 5.0f / 3.0f;
    return 2 * std::atan( std::tan( fov * M_PI / 360 ) / aspect );
}

static eCoord ArenaCenter()
{
    if( sg_haveBounds ) return ( sg_bounds.GetLow() + sg_bounds.GetHigh() ) * .5;
    if( sg_world.empty() ) return eCoord( 0, 0 );
    eCoord c( 0, 0 );
    for( Entry const & e: sg_world ) c = c + e.pos;
    return c * ( 1.0 / sg_world.size() );
}

static float ArenaSpan()
{
    if( sg_haveBounds )
    {
        eCoord d = sg_bounds.GetHigh() - sg_bounds.GetLow();
        return std::max( d.x, d.y );
    }
    return 300;
}

// keep low cameras inside the rim walls so they don't look at the back of a wall
// (rim walls are drawn up to the sky height, so a camera outside them only sees their back)
static void KeepInside( eCoord & eye, float z )
{
    (void)z;
    if( !sg_haveBounds ) return;
    eCoord lo = sg_bounds.GetLow() + eCoord( 3, 3 ), hi = sg_bounds.GetHigh() - eCoord( 3, 3 );
    if( lo.x < hi.x ) eye.x = Clamp( eye.x, lo.x, hi.x );
    if( lo.y < hi.y ) eye.y = Clamp( eye.y, lo.y, hi.y );
}

// the fixed shots: 4 high corners, centre high, then the saved presets
struct Fixed { Pose pose; std::string name; };
static std::vector< Fixed > FixedShots()
{
    std::vector< Fixed > out;
    eCoord c = ArenaCenter();
    float span = ArenaSpan();
    eCoord lo = sg_haveBounds ? sg_bounds.GetLow() : c - eCoord( span * .5, span * .5 );
    eCoord hi = sg_haveBounds ? sg_bounds.GetHigh() : c + eCoord( span * .5, span * .5 );
    eCoord corners[ 4 ] = { eCoord( lo.x, lo.y ), eCoord( hi.x, lo.y ), eCoord( hi.x, hi.y ), eCoord( lo.x, hi.y ) };
    char const * names[ 4 ] = { "CORNER SW", "CORNER SE", "CORNER NE", "CORNER NW" };
    for( int i = 0; i < 4; ++i )
    {
        Fixed f;
        f.pose.eye = c + ( corners[ i ] - c ) * .94;
        f.pose.eyeZ = span * .38f;
        f.pose.look = c;
        f.pose.lookZ = 0;
        f.pose.fov = sg_bcFov;
        f.name = names[ i ];
        out.push_back( f );
    }
    {
        Fixed f;
        f.pose.eye = c - eCoord( 0, span * .46 );
        f.pose.eyeZ = span * .62f;
        f.pose.look = c + eCoord( 0, span * .05 );
        f.pose.lookZ = 0;
        f.pose.fov = sg_bcFov;
        f.name = "WIDE SOUTH";
        out.push_back( f );
    }
    for( int i = 0; i < 4; ++i )
    {
        std::istringstream s( sg_bcPreset[ i ].c_str() );
        Fixed f;
        float ex, ey, lx, ly;
        if( s >> ex >> ey >> f.pose.eyeZ >> lx >> ly >> f.pose.lookZ >> f.pose.fov )
        {
            f.pose.eye = eCoord( ex, ey );
            f.pose.look = eCoord( lx, ly );
            char buf[ 32 ];
            snprintf( buf, sizeof( buf ), "PRESET %d", i + 1 );
            f.name = buf;
            out.push_back( f );
        }
    }
    return out;
}

// desired pose for a shot. Returns false if the shot needs a target that is missing.
// stiffness: how fast the rig follows (per second), 0 = locked
static bool DesiredPose( Rig & rig, Shot shot, Entry * t, float dt, Pose & out, float & stiffness )
{
    out.fov = rig.fov > 0 ? rig.fov : sg_bcFov;
    float zoom = sg_zoom[ shot ] * ( rig.zoomMul > 0 ? rig.zoomMul : 1 ), lift = sg_lift[ shot ];

    // smoothed travel direction of the target (turns are 90 degrees; this makes cameras swing)
    if( t )
    {
        if( rig.dirOwner != t->p ) { rig.dirSmooth = t->dir; rig.dirOwner = t->p; }
        float k = shot == S_POV ? 14 : 3.2f;
        rig.dirSmooth = Normalized( rig.dirSmooth + ( t->dir - rig.dirSmooth ) * Approach( k * sg_bcSmooth, dt ), t->dir );
    }

    switch( shot )
    {
    case S_CHASE:
    {
        if( !t ) return false;
        float dist = ( sg_bcChaseDist + t->speed * .08f ) * zoom;
        out.eye = t->pos - rig.dirSmooth * dist;
        out.eyeZ = sg_bcChaseHeight * lift;
        out.look = t->pos + rig.dirSmooth * ( 5 + t->speed * .1f );
        out.lookZ = .6f;
        KeepInside( out.eye, out.eyeZ );
        stiffness = 7;
        return true;
    }
    case S_HIGH:
    {
        if( !t ) return false;
        out.eye = t->pos - rig.dirSmooth * ( sg_bcHighDist * zoom );
        out.eyeZ = sg_bcHighHeight * lift * zoom;
        out.look = t->pos + rig.dirSmooth * 8;
        out.lookZ = 0;
        KeepInside( out.eye, out.eyeZ );
        stiffness = 4;
        return true;
    }
    case S_POV:
    {
        if( !t || !t->c ) return false;
        out.eye = t->pos - rig.dirSmooth * ( .4f * zoom );
        out.eyeZ = std::max( .3f, float( t->c->CamZ() ) ) * lift;
        out.look = out.eye + rig.dirSmooth * 12;
        out.lookZ = out.eyeZ - .55f;
        stiffness = 0;
        return true;
    }
    case S_SIDE:
    {
        if( !t ) return false;
        eCoord side( -rig.dirSmooth.y, rig.dirSmooth.x );
        out.eye = t->pos + side * ( sg_bcSideDist * zoom ) - rig.dirSmooth * 3;
        out.eyeZ = sg_bcSideHeight * lift;
        out.look = t->pos + rig.dirSmooth * ( 3 + t->speed * .08f );
        out.lookZ = .7f;
        KeepInside( out.eye, out.eyeZ );
        stiffness = 4;
        return true;
    }
    case S_ORBIT:
    {
        if( !t ) return false;
        rig.orbit += sg_bcOrbitSpeed * dt;
        eCoord off( std::cos( rig.orbit ), std::sin( rig.orbit ) );
        out.eye = t->pos + off * ( sg_bcOrbitRadius * zoom );
        out.eyeZ = sg_bcOrbitHeight * lift;
        out.look = t->pos;
        out.lookZ = .8f;
        KeepInside( out.eye, out.eyeZ );
        stiffness = 5;
        return true;
    }
    case S_DUEL:
    {
        if( !t ) return false;
        float d = 0;
        Entry * r = t->alive ? NearestEnemy( *t, &d ) : 0;
        if( !r || d > 160 )
        {
            // nobody close: behave like a raised chase
            out.eye = t->pos - rig.dirSmooth * ( 18 * zoom );
            out.eyeZ = 9 * lift;
            out.look = t->pos + rig.dirSmooth * 6;
            out.lookZ = 0;
            KeepInside( out.eye, out.eyeZ );
            stiffness = 4;
            return true;
        }
        eCoord mid = ( t->pos + r->pos ) * .5;
        eCoord ab = r->pos - t->pos;
        eCoord n = Normalized( eCoord( -ab.y, ab.x ), eCoord( 0, 1 ) );
        // stay on the side we are already on
        if( rig.have && eCoord::F( rig.cur.eye - mid, n ) * rig.duelSide < 0 && ( rig.cur.eye - mid ).Norm() > 1 )
            rig.duelSide = -rig.duelSide;
        float dist = std::max( 16.0f, d * .85f + 10 ) * zoom;
        out.eye = mid + n * ( dist * rig.duelSide );
        out.eyeZ = dist * .5f * lift;
        KeepInside( out.eye, out.eyeZ );
        out.look = mid;
        out.lookZ = 0;
        stiffness = 2.5f;
        return true;
    }
    case S_ACTION:
    {
        // frame every living cycle
        eCoord lo( 1e9, 1e9 ), hi( -1e9, -1e9 );
        int n = 0;
        for( Entry const & e: sg_world )
        {
            if( !e.alive ) continue;
            lo.x = std::min( lo.x, e.pos.x ); lo.y = std::min( lo.y, e.pos.y );
            hi.x = std::max( hi.x, e.pos.x ); hi.y = std::max( hi.y, e.pos.y );
            ++n;
        }
        if( n == 0 )
        {
            if( !t ) { lo = hi = ArenaCenter(); }
            else { lo = hi = t->pos; }
        }
        eCoord c = ( lo + hi ) * .5;
        float radius = std::max( 22.0f, float( ( hi - lo ).Norm() * .5f ) + 12 );
        float vf = VerticalFov( out.fov );
        float dist = radius / std::tan( vf * .5f ) * 1.05f * zoom;
        float el = Clamp( sg_bcActionAngle * lift, 15, 89 ) * M_PI / 180;
        rig.actionYaw += .03f * dt;
        eCoord back( std::cos( rig.actionYaw ), std::sin( rig.actionYaw ) );
        out.eye = c - back * ( dist * std::cos( el ) );
        out.eyeZ = dist * std::sin( el );
        // inside the rim; climb to keep the same distance (steeper view)
        {
            eCoord before = out.eye;
            KeepInside( out.eye, out.eyeZ );
            if( ( before - out.eye ).NormSquared() > 1e-4 )
            {
                float hz = ( out.eye - c ).Norm();
                out.eyeZ = std::sqrt( std::max( dist * dist - hz * hz, out.eyeZ * out.eyeZ ) );
            }
        }
        out.look = c;
        out.lookZ = 0;
        stiffness = 1.6f;
        return true;
    }
    case S_TACTICAL:
    {
        eCoord c = ArenaCenter();
        float span = ArenaSpan() * 1.06f * zoom;
        float vf = VerticalFov( out.fov );
        float h = span * .5f / std::tan( vf * .5f );
        float tilt = Clamp( sg_bcTacticalTilt * lift, 0, .8f );
        out.eye = c - eCoord( 0, h * std::max( tilt, .012f ) );
        out.eyeZ = h;
        out.look = c;
        out.lookZ = 0;
        stiffness = 3;
        return true;
    }
    case S_FIXED:
    {
        std::vector< Fixed > f = FixedShots();
        if( f.empty() ) return false;
        int n = int( f.size() );
        int idx;
        if( rig.fixed >= 0 ) idx = rig.fixed % n;
        else idx = sg_fixedIndex = ( sg_fixedIndex % n + n ) % n;
        out = f[ idx ].pose;
        out.fov = out.fov / std::max( .2f, zoom );
        stiffness = 0;
        return true;
    }
    case S_FREE:
    {
        float sp = sg_bcFreeSpeed * sg_freeSpeedMul;
        eCoord fwd( std::cos( sg_freeYaw ), std::sin( sg_freeYaw ) );
        eCoord right( fwd.y, -fwd.x );
        if( sg_hold[ 0 ] ) sg_freePos = sg_freePos + fwd * ( sp * dt );
        if( sg_hold[ 1 ] ) sg_freePos = sg_freePos - fwd * ( sp * dt );
        if( sg_hold[ 2 ] ) sg_freePos = sg_freePos - right * ( sp * dt );
        if( sg_hold[ 3 ] ) sg_freePos = sg_freePos + right * ( sp * dt );
        if( sg_hold[ 4 ] ) sg_freeZ += sp * .6f * dt;
        if( sg_hold[ 5 ] ) sg_freeZ -= sp * .6f * dt;
        sg_freeZ = Clamp( sg_freeZ, .5f, 4000 );
        sg_freePitch = Clamp( sg_freePitch, -1.55f, 1.2f );
        out.eye = sg_freePos;
        out.eyeZ = sg_freeZ;
        out.look = sg_freePos + fwd * ( std::cos( sg_freePitch ) * 10 );
        out.lookZ = sg_freeZ + std::sin( sg_freePitch ) * 10;
        out.fov = sg_bcFov / std::max( .2f, zoom );
        stiffness = 0;
        return true;
    }
    case S_FORTRESS:
    {
        FZone * z = ZoneAt( rig.zone );
        if( !z ) return DesiredPose( rig, S_ACTION, t, dt, out, stiffness );
        // from the zone towards the other fortresses (or the arena middle): the side attackers come from
        eCoord away( 0, 0 );
        int others = 0;
        for( FZone const & o: sg_zones ) if( &o != z && ( o.pos - z->pos ).NormSquared() > 1 ) { away = away + ( o.pos - z->pos ); ++others; }
        eCoord in = others ? Normalized( away, eCoord( 0, 1 ) ) : Normalized( ( sg_haveBounds ? ArenaCenter() : eCoord( 0, 0 ) ) - z->pos, eCoord( 0, 1 ) );
        float vf = VerticalFov( out.fov );
        float el;
        float dist;
        if( !sg_bcFortressFollow )
        {
            // a still, wide view of the whole base and its approaches: nothing moves but the cycles
            float R = std::max( z->r, z->rMax );
            float reach = R * 1.9f + 14;
            dist = reach / std::tan( vf * .5f ) * zoom * Clamp( sg_bcFortressDistance, .2f, 10 );
            el = Clamp( sg_bcFortressAngle * sg_bcFortressHeight * lift, 12, 89 ) * M_PI / 180;
            out.look = z->pos + in * ( R * .3f );
            stiffness = 3;
        }
        else
        {
            // v2.0: raised, framing the zone and the cycles fighting over it
            float reach = z->r * 1.15f + 6;
            for( Entry const & e: sg_world )
            {
                if( !e.alive ) continue;
                float d = ( e.pos - z->pos ).Norm();
                if( d > z->r * 3.2f + 30 ) continue;
                reach = std::max( reach, d + 6 );
            }
            dist = reach / std::tan( vf * .5f ) * .95f * zoom;
            el = Clamp( 38 * sg_bcFortressHeight * lift, 12, 85 ) * M_PI / 180;
            out.look = z->pos + in * ( reach * .18f );
            stiffness = 1.8f;
        }
        out.lookZ = 0;
        out.eye = out.look + in * ( dist * std::cos( el ) );
        out.eyeZ = dist * std::sin( el );
        eCoord before = out.eye;
        KeepInside( out.eye, out.eyeZ );
        if( ( before - out.eye ).NormSquared() > 1e-4 )
        {
            float hz = ( out.eye - out.look ).Norm();
            out.eyeZ = std::sqrt( std::max( dist * dist - hz * hz, out.eyeZ * out.eyeZ ) );
        }
        return true;
    }
    default:
        return false;
    }
}

// follows the desired pose; snap = cut
static void Follow( Rig & rig, Pose const & des, float stiffness, float dt, bool snap )
{
    if( !rig.have || snap || stiffness <= 0 )
    {
        rig.cur = des;
        rig.have = true;
        return;
    }
    float k = Approach( stiffness * sg_bcSmooth, dt );
    float kLook = Approach( stiffness * sg_bcSmooth * 1.6f, dt );
    rig.cur.eye = rig.cur.eye + ( des.eye - rig.cur.eye ) * k;
    rig.cur.eyeZ += ( des.eyeZ - rig.cur.eyeZ ) * k;
    rig.cur.look = rig.cur.look + ( des.look - rig.cur.look ) * kLook;
    rig.cur.lookZ += ( des.lookZ - rig.cur.lookZ ) * kLook;
    rig.cur.fov += ( des.fov - rig.cur.fov ) * k;
}

// writes a pose into a camera
static void Apply( eCamera * cam, Pose const & p, Rig & rig )
{
    eCoord h = p.look - p.eye;
    float dz = p.lookZ - p.eyeZ;
    float hn = h.Norm();
    eCoord dir = hn > 1e-4 ? h * ( 1 / hn ) : rig.lastDir;
    // the camera code limits the slope to 100:1; keep a minimal horizontal component
    float minH = std::fabs( dz ) / 95.0f;
    if( hn < minH ) hn = minH;
    if( hn < 1e-3 ) hn = 1e-3;
    rig.lastDir = dir;
    cam->SetCameraPos( p.eye );
    cam->SetCameraZ( p.eyeZ );
    cam->SetCameraDir( dir );
    cam->SetCameraRise( dz / hn );
    cam->SetCameraFOV( Clamp( p.fov, 10, 150 ) );
    cam->SetCameraTop( eCoord( 0, 0 ) );
    cam->SetBroadcastControlled( true );
}

// ===========================================================================
// director state
// ===========================================================================

static ePlayerNetID * sg_target = 0;
static int    sg_shot = S_CHASE;
static double sg_shotStart = 0;          // time of the last cut
static double sg_manualUntil = 0;        // auto-director paused until
static double sg_targetDeadSince = -1;
static double sg_lowerThirdStart = -100;
static bool   sg_active = false;         // cameras drove the main camera this frame
static double sg_lastActiveTime = -1000;   // when the cameras last ran
static float  sg_nativeFov = -1;

// transition (glide between shot types)
static Pose   sg_transFrom;
static double sg_transStart = -1;
static float  sg_transDur = 0;
static bool   sg_pendingCut = true;

// operator HUD
static double sg_opFlash = -100;
static std::string sg_opMessage;
static double sg_opMessageTime = -100;
static bool sg_help = false;

static void Flash( std::string const & msg = "" )
{
    sg_opFlash = Now();
    if( !msg.empty() ) { sg_opMessage = msg; sg_opMessageTime = sg_opFlash; }
}

// events (kill feed, data feed)
struct Event
{
    double wall;     // real time
    double game;     // game time
    std::string type, killer, victim, text;
    Col kc, vc;
    bool known;
};
static std::deque< Event > sg_events;
static int sg_eventSerial = 0;
static int sg_markerCount = 0;

static void PushEvent( Event const & e )
{
    sg_events.push_back( e );
    ++sg_eventSerial;
    while( sg_events.size() > 60 ) sg_events.pop_front();
}

struct Track { ePlayerNetID * p; gCycle * c; bool alive; double lastKill; };
static std::vector< Track > sg_track;
static int  sg_roundSerial = 0;
static bool sg_roundDecided = false;
static double sg_captureTime = -100;     // when a fortress last fell (real time)
static bool sg_decidedByCapture = false; // the round was decided by a capture
static eTeam * sg_winnerTeam = 0;
static double sg_bannerStart = -100;
static std::string sg_bannerText;
static Col sg_bannerCol;
static int sg_roundParticipants = 0;

static Track * TrackFor( ePlayerNetID * p )
{
    for( Track & t: sg_track ) if( t.p == p ) return &t;
    Track t;
    t.p = p; t.c = 0; t.alive = false; t.lastKill = -100;
    sg_track.push_back( t );
    return &sg_track.back();
}

static ePlayerNetID * sg_lastKiller = 0;

static void DetectEvents()
{
    double now = Now();
    // forget players that left
    sg_track.erase( std::remove_if( sg_track.begin(), sg_track.end(), []( Track const & t ){ return !Find( t.p ); } ), sg_track.end() );

    for( Entry & e: sg_world )
    {
        Track * tr = TrackFor( e.p );
        if( e.c != tr->c )
        {
            // new cycle (new round): no event
            tr->c = e.c;
            tr->alive = e.alive;
            continue;
        }
        if( tr->alive && !e.alive && e.c )
        {
            Event ev;
            ev.wall = now;
            ev.game = se_GameTime();
            ev.type = "kill";
            ev.victim = PName( e.p );
            ev.vc = e.col;
            ev.known = false;
            eGameObject const * k = e.c->Killer();
            if( k && k != e.c )
            {
                for( Entry & o: sg_world )
                {
                    if( o.c && static_cast< eGameObject const * >( o.c ) == k )
                    {
                        ev.killer = PName( o.p );
                        ev.kc = o.col;
                        ev.known = true;
                        TrackFor( o.p )->lastKill = now;
                        sg_lastKiller = o.p;
                    }
                }
            }
            if( !ev.known ) ev.type = "death";
            ev.text = ev.known ? ev.killer + " derezzed " + ev.victim : ev.victim + " derezzed";
            PushEvent( ev );
        }
        tr->alive = e.alive;
    }
}

static void DetectRound()
{
    // a new round: every participant alive again and the game clock near zero
    static double lastGameTime = 1e9;
    double gt = se_GameTime();
    if( gt < lastGameTime - 1 || ( gt < 0 && lastGameTime >= 0 ) )
    {
        // clock went backwards: new round
        sg_roundDecided = false;
        sg_winnerTeam = 0;
        sg_zoneOwner.clear();
        sg_zonePeak.clear();
        sg_zoneBase.clear();
        sg_zoneRMax.clear();
        sg_captureTime = -100;
        sg_decidedByCapture = false;
        sg_bannerStart = -100;      // last round's banner is over
        ++sg_roundSerial;
        Event ev;
        ev.wall = Now(); ev.game = gt; ev.type = "round_start"; ev.known = false;
        ev.text = "round start";
        PushEvent( ev );
    }
    lastGameTime = gt;

    if( gt < 1 )
    {
        sg_roundParticipants = 0;
        for( Entry const & e: sg_world ) if( e.c ) ++sg_roundParticipants;
        return;
    }
    if( sg_roundDecided || sg_roundParticipants < 2 ) return;

    // decided when every survivor is on one team (or one survivor in FFA)
    std::vector< eTeam * > aliveTeams;
    Entry * last = 0;
    int alive = 0;
    for( Entry & e: sg_world )
    {
        if( !e.alive ) continue;
        ++alive;
        last = &e;
        if( std::find( aliveTeams.begin(), aliveTeams.end(), e.team ) == aliveTeams.end() ) aliveTeams.push_back( e.team );
    }
    bool decided = sg_teamGame ? aliveTeams.size() <= 1 : alive <= 1;
    if( !decided ) return;
    sg_roundDecided = true;
    if( alive == 0 ) return;

    sg_winnerTeam = last->team;
    if( sg_teamGame && last->team )
    {
        sg_bannerText = Upper( TeamName( last->team ) ) + " WINS THE ROUND";
        sg_bannerCol = TeamCol( last->team );
    }
    else
    {
        sg_bannerText = Upper( PName( last->p ) ) + " WINS THE ROUND";
        sg_bannerCol = last->col;
    }
    sg_bannerStart = Now();
    Event ev;
    ev.wall = Now(); ev.game = gt; ev.type = "round_end"; ev.known = false;
    ev.text = sg_bannerText;
    ev.victim = sg_teamGame && last->team ? TeamName( last->team ) : PName( last->p );
    PushEvent( ev );
}

// a fortress is taken: event, banner, round decided
static void DetectFortress()
{
    for( FZone & z: sg_zones )
    {
        float * peak = 0;
        for( auto & pk: sg_zonePeak ) if( pk.first == z.shape ) peak = &pk.second;
        if( !peak ) { sg_zonePeak.push_back( std::make_pair( z.shape, 0.0f ) ); peak = &sg_zonePeak.back().second; }
        bool grey = std::fabs( z.col.r - .5f ) < .04f && std::fabs( z.col.g - .5f ) < .04f && std::fabs( z.col.b - .5f ) < .04f;
        bool taken = ( z.conquest >= .97f || grey ) && *peak < .97f && *peak > .15f;
        *peak = std::max( *peak, grey ? 1.0f : z.conquest );
        if( !taken || se_GameTime() < 1 ) continue;
        // the attackers: the team with most players inside, else any enemy team still alive
        eTeam * att = 0;
        int best = 0;
        for( int t = 0; t < eTeam::teams.Len(); ++t )
        {
            eTeam * team = eTeam::teams( t );
            if( team == z.team ) continue;
            int n = 0;
            for( Entry const & e: sg_world ) if( e.alive && e.team == team && ( e.pos - z.pos ).Norm() < z.r * 1.5f ) ++n;
            if( n > best || ( !att && team->AlivePlayers() > 0 ) ) { if( n > best ) best = n; att = team; }
        }
        sg_bannerText = att ? Upper( TeamName( att ) ) + " TAKES " + Upper( TeamName( z.team ) ) + "'S FORTRESS"
                            : Upper( TeamName( z.team ) ) + "'S FORTRESS FALLS";
        sg_bannerCol = att ? TeamCol( att ) : z.col;
        sg_bannerStart = Now();
        Event ev;
        ev.wall = Now(); ev.game = se_GameTime(); ev.type = "fortress_taken"; ev.known = att != 0;
        ev.killer = att ? TeamName( att ) : "";
        ev.kc = att ? TeamCol( att ) : Col();
        ev.victim = TeamName( z.team );
        ev.vc = TeamCol( z.team );
        ev.text = sg_bannerText;
        PushEvent( ev );
        // a team with more than one fortress is not beaten until its last one falls
        bool more = false;
        for( FZone const & o: sg_zones )
        {
            if( &o == &z || o.team != z.team ) continue;
            bool otaken = false;
            for( auto & pk: sg_zonePeak ) if( pk.first == o.shape && pk.second >= .97f ) otaken = true;
            if( !otaken ) more = true;
        }
        sg_captureTime = Now();
        if( !sg_roundDecided && att && !more )
        {
            sg_decidedByCapture = true;
            sg_roundDecided = true;
            sg_winnerTeam = att;
        }
    }
}

// ---------------------------------------------------------------------------
// target / shot changes
// ---------------------------------------------------------------------------

static void StartTransition()
{
    if( sg_bcTransition && sg_main.have && sg_transDur >= 0 )
    {
        sg_transFrom = sg_main.cur;
        sg_transStart = Now();
        sg_transDur = std::max( .05f, sg_bcTransitionTime );
    }
}

static void SetTarget( ePlayerNetID * p, bool fromOperator )
{
    if( p == sg_target ) return;
    sg_target = p;
    sg_targetDeadSince = -1;
    sg_shotStart = Now();
    sg_lowerThirdStart = Now();
    if( sg_bcCutOnSwitch || !sg_bcTransition ) { sg_pendingCut = true; sg_transStart = -1; }
    else StartTransition();
    if( fromOperator && sg_bcAuto ) sg_manualUntil = Now() + sg_bcResume;
    Entry * e = Find( p );
    if( fromOperator ) Flash( e ? "TARGET " + std::to_string( e->slot ) + "  " + PName( p ) : "" );
}

static void SetShot( int shot, bool fromOperator )
{
    if( shot < 0 || shot >= S_COUNT ) return;
    bool same = shot == sg_shot;
    if( shot == S_FREE && ( !same || !sg_freeInit ) )
    {
        // start the free camera where the current camera is
        if( sg_main.have )
        {
            sg_freePos = sg_main.cur.eye;
            sg_freeZ = sg_main.cur.eyeZ;
            eCoord h = sg_main.cur.look - sg_main.cur.eye;
            if( h.Norm() > 1e-3 ) sg_freeYaw = std::atan2( h.y, h.x );
            sg_freePitch = std::atan2( sg_main.cur.lookZ - sg_main.cur.eyeZ, std::max( 1e-3f, float( h.Norm() ) ) );
        }
        sg_freeInit = true;
    }
    if( !same )
    {
        sg_main.zoomMul = 1;   // a team view take's wide lens ends with the shot
        sg_main.fov = 0;
        // fixed cameras and the free camera are cut to; everything else glides if enabled
        if( shot == S_FIXED || sg_shot == S_FIXED || !sg_bcTransition ) { sg_pendingCut = true; sg_transStart = -1; }
        else StartTransition();
    }
    sg_shot = shot;
    sg_shotStart = Now();
    if( fromOperator )
    {
        if( sg_bcAuto ) sg_manualUntil = Now() + sg_bcResume;
        Flash( std::string( "SHOT " ) + sg_shotNames[ shot ] );
    }
}

// next living player in slot order (d = +1 / -1)
static ePlayerNetID * Step( int d )
{
    if( sg_world.empty() ) return 0;
    int n = int( sg_world.size() );
    int cur = -1;
    for( int i = 0; i < n; ++i ) if( sg_world[ i ].p == sg_target ) cur = i;
    for( int k = 1; k <= n; ++k )
    {
        int i = ( ( cur < 0 ? ( d > 0 ? -1 : 0 ) : cur ) + d * k + n * 4 ) % n;
        if( sg_world[ i ].alive ) return sg_world[ i ].p;
    }
    // nobody alive: any with a cycle
    for( int k = 1; k <= n; ++k )
    {
        int i = ( ( cur < 0 ? 0 : cur ) + d * k + n * 4 ) % n;
        if( sg_world[ i ].c ) return sg_world[ i ].p;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// auto-director
// ---------------------------------------------------------------------------

static float Interest( Entry & e, double now )
{
    if( !e.alive ) return -1e9;
    float s = 0;
    float d = 1e9;
    NearestEnemy( e, &d );
    s += Clamp( 1 - d / 70.0f, 0, 1 ) * 3.2f;                      // close to an opponent
    if( e.c )
    {
        float space = e.c->GetMaxSpaceAhead( 40 );
        s += Clamp( 1 - space / 22.0f, 0, 1 ) * 1.6f;              // tight space: grinding, about to crash
    }
    float avg = 0; int n = 0;
    for( Entry const & o: sg_world ) if( o.alive ) { avg += o.speed; ++n; }
    if( n > 0 && avg > 0 ) { avg /= n; s += Clamp( e.speed / avg - 1, 0, 1 ) * 1.2f; }   // boosting
    Track * tr = TrackFor( e.p );
    s += Clamp( 1 - float( now - tr->lastKill ) / 6.0f, 0, 1 ) * 2.5f;   // just got a kill
    // last one alive on a team: clutch
    if( sg_teamGame && e.team && e.team->NumPlayers() > 1 && e.team->AlivePlayers() == 1 ) s += 1.5f;
    // score leader
    int best = -1000000;
    for( Entry const & o: sg_world ) best = std::max( best, o.p->Score() );
    if( e.p->Score() == best && best > 0 ) s += .4f;
    if( sg_fortress )
    {
        int zi = -1;
        float ad = AttackDepth( e, &zi );
        if( ad < 1 && zi >= 0 ) s += 3.0f + 3.0f * sg_zones[ zi ].conquest;   // inside an enemy fortress: taking it
        else if( ad < 4 ) s += ( 1 - ( ad - 1 ) / 3 ) * 1.4f;                // on an attack run
        float dd = DefendDepth( e );
        if( dd < 3 ) s += .6f + 2.4f * Clamp( 1 - dd / 3, 0, 1 );          // defending against intruders
    }
    if( e.p == sg_target ) s += 1.1f;                               // hysteresis
    return s;
}

static int PickShotFor( Entry & e, double now )
{
    static int last = S_CHASE;
    float d = 1e9;
    NearestEnemy( e, &d );
    std::vector< int > pool;
    int alive = AliveCount();
    if( sg_fortress )
    {
        int za = -1, zd = -1;
        float ad = AttackDepth( e, &za ), dd = DefendDepth( e, &zd );
        int zi = ad < 1.6f ? za : ( dd < 2 ? zd : -1 );
        if( zi >= 0 )
        {
            sg_main.zone = zi;
            pool = { S_FORTRESS, S_CHASE, S_FORTRESS, S_HIGH };
            int pick = pool[ ( int( now * 7.3 ) + int( pool.size() ) ) % pool.size() ];
            if( pick == last ) pick = pool[ ( int( now * 7.3 ) + 1 ) % pool.size() ];
            last = pick;
            return pick;
        }
    }
    if( alive == 2 && d < 120 ) { pool = { S_DUEL, S_DUEL, S_CHASE, S_SIDE }; }
    else if( d < 30 ) { pool = { S_DUEL, S_CHASE, S_SIDE, S_CHASE }; }
    else { pool = { S_CHASE, S_CHASE, S_HIGH, S_SIDE, S_ORBIT }; }
    // occasionally a wide shot to re-establish the whole picture
    static double lastWide = -100;
    if( alive >= 3 && now - lastWide > 35 ) { lastWide = now; last = S_ACTION; return S_ACTION; }
    int pick = pool[ ( int( now * 7.3 ) + int( pool.size() ) ) % pool.size() ];
    if( pick == last && pool.size() > 1 ) pick = pool[ ( int( now * 7.3 ) + 1 ) % pool.size() ];
    last = pick;
    return pick;
}

static void Director()
{
    double now = Now();
    if( now < sg_manualUntil ) return;
    double gt = se_GameTime();

    // establishing shot at the start of the round
    if( gt < 1.5 )
    {
        if( sg_bcAutoShots && sg_shot != S_TACTICAL && sg_shot != S_ACTION ) SetShot( S_ACTION, false );
        if( !Find( sg_target ) || !Find( sg_target )->c )
        {
            ePlayerNetID * p = Step( 1 );
            if( p ) SetTarget( p, false );
        }
        return;
    }

    Entry * cur = Find( sg_target );
    double held = now - sg_shotStart;

    // a fortress just fell: keep the camera where it is (BROADCAST_CAPTURE_CUT 0)
    if( !sg_bcCaptureCut && ( sg_decidedByCapture || now - sg_captureTime < 6 ) ) return;

    // round decided: hold on the winner
    if( sg_roundDecided )
    {
        for( Entry & e: sg_world ) if( e.alive && ( !sg_winnerTeam || e.team == sg_winnerTeam ) )
        {
            if( e.p != sg_target ) SetTarget( e.p, false );
            if( sg_bcAutoShots && sg_shot != S_ORBIT ) SetShot( S_ORBIT, false );
            return;
        }
        return;
    }

    // target died: hold on the wreck, then go to the killer or the best player
    if( cur && !cur->alive )
    {
        if( sg_targetDeadSince < 0 ) sg_targetDeadSince = now;
        if( now - sg_targetDeadSince < sg_bcDeathHold ) return;
        ePlayerNetID * next = 0;
        Entry * k = Find( sg_lastKiller );
        if( k && k->alive && now - TrackFor( k->p )->lastKill < sg_bcDeathHold + 2 ) next = k->p;
        if( !next )
        {
            float bs = -1e9;
            for( Entry & e: sg_world ) { float s = Interest( e, now ); if( s > bs ) { bs = s; next = e.p; } }
        }
        if( next ) { SetTarget( next, false ); if( sg_bcAutoShots ) SetShot( PickShotFor( *Find( next ), now ), false ); }
        return;
    }

    // fortress alarm: a fortress is being taken, go there
    if( sg_fortress && sg_bcAutoShots && sg_bcFortressAlarm )
    {
        static double lastAlarm = -100;
        int zi = MostThreatened();
        FZone & z = sg_zones[ zi ];
        if( z.conquest > .45f && z.enemiesIn > 0 && ( sg_shot != S_FORTRESS || sg_main.zone != zi ) && held > sg_bcMinShot * .5f && now - lastAlarm > 8 )
        {
            lastAlarm = now;
            sg_main.zone = zi;
            Entry * att = 0;
            float bs = -1e9;
            for( Entry & e: sg_world )
            {
                if( !e.alive || e.team == z.team || ( e.pos - z.pos ).Norm() > z.r * 1.2f ) continue;
                float sc = Interest( e, now );
                if( sc > bs ) { bs = sc; att = &e; }
            }
            if( att ) SetTarget( att->p, false );
            SetShot( S_FORTRESS, false );
            return;
        }
        // nothing happening at the fortress any more: move on
        if( sg_shot == S_FORTRESS && held > 7 && cur )
        {
            FZone * zz = ZoneAt( sg_main.zone );
            if( !zz || zz->threat < .2f ) { SetShot( PickShotFor( *cur, now ), false ); return; }
        }
    }

    // wide shots don't last long
    if( ( sg_shot == S_ACTION || sg_shot == S_TACTICAL ) && held > 5 && sg_bcAutoShots && cur )
    {
        SetShot( PickShotFor( *cur, now ), false );
        return;
    }

    if( held < sg_bcMinShot && cur ) return;

    // most interesting player
    Entry * best = 0;
    float bs = -1e9;
    for( Entry & e: sg_world )
    {
        float s = Interest( e, now );
        if( held > sg_bcMaxShot && e.p == sg_target ) s -= 2.5f;     // variety
        if( s > bs ) { bs = s; best = &e; }
    }
    if( !best ) return;
    float cs = cur ? Interest( *cur, now ) : -1e9;
    if( best->p != sg_target && ( bs > cs + 1.0f || held > sg_bcMaxShot || !cur ) )
    {
        SetTarget( best->p, false );
        if( sg_bcAutoShots ) SetShot( PickShotFor( *best, now ), false );
    }
    else if( held > sg_bcMaxShot && sg_bcAutoShots && cur )
    {
        // same player, new angle
        SetShot( PickShotFor( *cur, now ), false );
    }
}

// ===========================================================================
// data feed
// ===========================================================================

static std::string sg_docroot;
static int sg_httpPortRunning = -1;
static bool sg_httpLanRunning = false;

static void ManageHttp()
{
    if( sg_bcHttpPort == sg_httpPortRunning && sg_bcHttpLan == sg_httpLanRunning ) return;
    sg_httpPortRunning = sg_bcHttpPort;
    sg_httpLanRunning = sg_bcHttpLan;
    if( sg_docroot.empty() )
    {
        tString path = tDirectories::Data().GetReadPath( "broadcast/overlay.html" );
        std::string p( path.c_str() );
        size_t slash = p.find_last_of( "/\\" );
        sg_docroot = slash == std::string::npos ? std::string( "broadcast" ) : p.substr( 0, slash );
    }
    if( sg_bcHttpPort > 0 )
    {
        if( gbh::Start( sg_bcHttpPort, sg_bcHttpLan, sg_docroot ) )
            con << "Broadcast data feed: http://127.0.0.1:" << sg_bcHttpPort << "/overlay\n";
        else
            con << "Broadcast data feed: could not open port " << sg_bcHttpPort << "\n";
    }
    else gbh::Stop();
}

static std::string RoundClock()
{
    double gt = se_GameTime();
    if( gt < 0 ) return "0:00";
    int s = int( gt );
    char buf[ 16 ];
    snprintf( buf, sizeof( buf ), "%d:%02d", s / 60, s % 60 );
    return buf;
}

static std::string Title()
{
    std::string t( sg_bcTitle.c_str() );
    return t.empty() ? std::string( "LIVE" ) : t;
}

static void WriteTextFile( char const * name, std::string const & value )
{
    static std::vector< std::pair< std::string, std::string > > last;
    for( auto & l: last ) if( l.first == name ) { if( l.second == value ) return; l.second = value; goto write; }
    last.push_back( std::make_pair( std::string( name ), value ) );
write:
    std::ofstream o;
    std::string file = std::string( "broadcast/" ) + name;
    if( tDirectories::Var().Open( o, file.c_str() ) ) o << value;
}

static void PublishData()
{
    static double lastState = -1, lastText = -1;
    static int lastSerial = -1;
    double now = Now();
    bool httpOn = gbh::Running();

    if( httpOn && now - lastState > .1 )
    {
        lastState = now;
        std::ostringstream j;
        Entry * t = Find( sg_target );
        j << "{\"title\":\"" << JsonEscape( Title() ) << "\",\"gameTime\":" << se_GameTime()
          << ",\"clock\":\"" << RoundClock() << "\",\"round\":" << sg_roundSerial
          << ",\"mode\":\"" << ( sg_teamGame ? "team" : "ffa" ) << "\",\"alive\":" << AliveCount()
          << ",\"roundDecided\":" << ( sg_roundDecided ? "true" : "false" )
          << ",\"camera\":{\"active\":" << ( sg_active ? "true" : "false" ) << ",\"shot\":\"" << sg_shotNames[ sg_shot ]
          << "\",\"auto\":" << ( sg_bcAuto ? "true" : "false" ) << ",\"target\":"
          << ( t ? "\"" + JsonEscape( PName( t->p ) ) + "\"" : std::string( "null" ) )
          << ",\"targetSlot\":" << ( t ? t->slot : 0 ) << "}";
        if( sg_haveBounds )
            j << ",\"arena\":{\"minX\":" << sg_bounds.GetLow().x << ",\"minY\":" << sg_bounds.GetLow().y
              << ",\"maxX\":" << sg_bounds.GetHigh().x << ",\"maxY\":" << sg_bounds.GetHigh().y << "}";
        j << ",\"teams\":[";
        bool first = true;
        for( int i = 0; i < eTeam::teams.Len(); ++i )
        {
            eTeam * team = eTeam::teams( i );
            if( team->NumPlayers() == 0 ) continue;
            if( !first ) j << ',';
            first = false;
            j << "{\"name\":\"" << JsonEscape( TeamName( team ) ) << "\",\"color\":\"" << Hex( TeamCol( team ) )
              << "\",\"score\":" << team->Score() << ",\"players\":" << team->NumPlayers() << ",\"alive\":" << team->AlivePlayers() << "}";
        }
        j << "],\"fortress\":" << ( sg_fortress ? "true" : "false" ) << ",\"zones\":[";
        first = true;
        for( FZone const & z: sg_zones )
        {
            if( !first ) j << ',';
            first = false;
            j << "{\"team\":\"" << JsonEscape( TeamName( z.team ) ) << "\",\"color\":\"" << Hex( TeamCol( z.team ) )
              << "\",\"x\":" << z.pos.x << ",\"y\":" << z.pos.y << ",\"radius\":" << z.r
              << ",\"conquest\":" << z.conquest << ",\"enemiesInside\":" << z.enemiesIn << ",\"ownersInside\":" << z.ownersIn << "}";
        }
        j << "],\"players\":[";
        first = true;
        for( Entry & e: sg_world )
        {
            if( !first ) j << ',';
            first = false;
            j << "{\"slot\":" << e.slot << ",\"name\":\"" << JsonEscape( PName( e.p ) ) << "\",\"team\":\""
              << JsonEscape( TeamName( e.team ) ) << "\",\"color\":\"" << Hex( e.col ) << "\",\"teamColor\":\"" << Hex( TeamCol( e.team ) )
              << "\",\"score\":" << e.p->Score() << ",\"alive\":" << ( e.alive ? "true" : "false" )
              << ",\"human\":" << ( e.p->IsHuman() ? "true" : "false" ) << ",\"ping\":" << int( e.p->ping * 1000 )
              << ",\"speed\":" << e.speed << ",\"x\":" << e.pos.x << ",\"y\":" << e.pos.y
              << ",\"dirX\":" << e.dir.x << ",\"dirY\":" << e.dir.y << ",\"watched\":" << ( e.p == sg_target ? "true" : "false" ) << "}";
        }
        j << "]}";
        gbh::SetState( j.str() );
    }

    if( httpOn && sg_eventSerial != lastSerial )
    {
        lastSerial = sg_eventSerial;
        std::ostringstream j;
        j << "{\"serial\":" << sg_eventSerial << ",\"events\":[";
        bool first = true;
        double nowWall = Now();
        long long unixMs = (long long)time( 0 ) * 1000;
        for( Event const & e: sg_events )
        {
            if( !first ) j << ',';
            first = false;
            j << "{\"type\":\"" << e.type << "\",\"ageSeconds\":" << ( nowWall - e.wall ) << ",\"unixMs\":" << ( unixMs - (long long)( ( nowWall - e.wall ) * 1000 ) )
              << ",\"gameTime\":" << e.game << ",\"killer\":\"" << JsonEscape( e.killer ) << "\",\"killerColor\":\"" << Hex( e.kc )
              << "\",\"victim\":\"" << JsonEscape( e.victim ) << "\",\"victimColor\":\"" << Hex( e.vc ) << "\",\"text\":\"" << JsonEscape( e.text ) << "\"}";
        }
        j << "]}";
        gbh::SetEvents( j.str() );
    }

    if( sg_bcTextFiles && now - lastText > .5 )
    {
        lastText = now;
        WriteTextFile( "title.txt", Title() );
        WriteTextFile( "clock.txt", RoundClock() );
        Entry * t = Find( sg_target );
        WriteTextFile( "target.txt", t ? PName( t->p ) : "" );
        WriteTextFile( "shot.txt", sg_shotNames[ sg_shot ] );
        WriteTextFile( "alive.txt", std::to_string( AliveCount() ) );
        int n = 0;
        for( int i = 0; i < eTeam::teams.Len() && n < 4; ++i )
        {
            eTeam * team = eTeam::teams( i );
            if( team->NumPlayers() == 0 ) continue;
            ++n;
            std::string base = "team" + std::to_string( n );
            WriteTextFile( ( base + "_name.txt" ).c_str(), TeamName( team ) );
            WriteTextFile( ( base + "_score.txt" ).c_str(), std::to_string( team->Score() ) );
            int pct = 0;
            for( FZone const & z: sg_zones ) if( z.team == team ) pct = std::max( pct, int( z.conquest * 100 + .5f ) );
            WriteTextFile( ( base + "_fortress.txt" ).c_str(), sg_fortress ? std::to_string( pct ) + "%" : std::string( "" ) );
        }
        // leader
        Entry * lead = 0;
        for( Entry & e: sg_world ) if( !lead || e.p->Score() > lead->p->Score() ) lead = &e;
        WriteTextFile( "leader.txt", lead ? PName( lead->p ) + " " + std::to_string( lead->p->Score() ) : "" );
    }
}

static void Marker()
{
    ++sg_markerCount;
    Entry * t = Find( sg_target );
    std::ofstream o;
    if( tDirectories::Var().Open( o, "broadcast/markers.csv", std::ios::app ) )
    {
        time_t tt = time( 0 );
        char buf[ 64 ];
        strftime( buf, sizeof( buf ), "%Y-%m-%d %H:%M:%S", localtime( &tt ) );
        o << buf << ',' << sg_roundSerial << ',' << RoundClock() << ',' << ( t ? PName( t->p ) : "" ) << ',' << sg_shotNames[ sg_shot ] << '\n';
    }
    Event ev;
    ev.wall = Now(); ev.game = se_GameTime(); ev.type = "marker"; ev.known = false;
    ev.text = "marker " + std::to_string( sg_markerCount );
    ev.victim = t ? PName( t->p ) : "";
    PushEvent( ev );
    Flash( "MARKER " + std::to_string( sg_markerCount ) + "  saved to broadcast/markers.csv" );
}

// ===========================================================================
// per-frame camera
// ===========================================================================

static bool ObserverMode( ePlayer * lp )
{
    if( !lp || !lp->cam ) return false;
    // never while the observer drives a living cycle of their own: those cameras would be an unfair advantage
    if( lp->netPlayer && lp->netPlayer->Object() && lp->netPlayer->Object()->Alive() ) return false;
    return true;
}

static void PresentersFrame( eGrid * grid, float dt );

void sg_BroadcastPreRender( eGrid * grid )
{
    static double last = -1;
    double now = Now();
    float dt = last < 0 ? 0 : float( now - last );
    last = now;
    dt = Clamp( dt, 0, .1f );

    sg_ui = std::max( .5f, sr_screenHeight / 1080.0f );
    sr_hideConsoleText = sg_bcClean;
    sr_hideCenterMessages = sg_bcClean;

    ManageHttp();
    BuildWorld();
    BuildZones();
    DetectEvents();
    DetectRound();
    DetectFortress();
    PublishData();

    ePlayer * lp = ePlayer::PlayerConfig( 0 );
    eCamera * cam = lp ? static_cast< eCamera * >( lp->cam ) : 0;
    bool wanted = sg_bcCameras && ObserverMode( lp );

    if( !wanted )
    {
        if( sg_active && cam )
        {
            cam->SetBroadcastControlled( false );
            if( sg_nativeFov > 0 ) cam->SetCameraFOV( sg_nativeFov );
        }
        sg_active = false;
        sg_main.have = false;
        sg_pendingCut = true;
        PresentersFrame( grid, dt );
        return;
    }
    if( !sg_active )
    {
        sg_nativeFov = cam->CameraFOV();
        sg_pendingCut = true;
    }
    sg_active = true;
    sg_lastActiveTime = now;

    // target upkeep
    if( sg_bcAuto ) Director();
    Entry * t = Find( sg_target );
    if( !t || !t->c )
    {
        ePlayerNetID * p = Step( 1 );
        if( p ) SetTarget( p, false );
        t = Find( sg_target );
    }
    else if( !t->alive && !sg_bcAuto && sg_bcFollowOnDeath && ( sg_bcCaptureCut || ( !sg_decidedByCapture && now - sg_captureTime > 6 ) ) )
    {
        // manual operation: after a moment, follow whoever killed them, else the next player
        if( sg_targetDeadSince < 0 ) sg_targetDeadSince = now;
        if( now - sg_targetDeadSince > 2.5 && AliveCount() > 0 )
        {
            Entry * k = Find( sg_lastKiller );
            ePlayerNetID * next = k && k->alive && now - TrackFor( k->p )->lastKill < 5 ? k->p : Step( 1 );
            if( next ) SetTarget( next, false );
            t = Find( sg_target );
        }
    }

    if( t && t->c ) cam->SetCenter( t->c );

    Pose des;
    float stiff = 0;
    Shot shot = Shot( sg_shot );
    if( !DesiredPose( sg_main, shot, t, dt, des, stiff ) )
    {
        // no target: fall back to the tactical view
        DesiredPose( sg_main, S_TACTICAL, t, dt, des, stiff );
    }
    Follow( sg_main, des, stiff, dt, sg_pendingCut );
    sg_pendingCut = false;

    Pose out = sg_main.cur;
    if( sg_transStart >= 0 )
    {
        float k = float( ( now - sg_transStart ) / std::max( .01f, sg_transDur ) );
        if( k >= 1 ) sg_transStart = -1;
        else out = Lerp( sg_transFrom, out, Smoothstep( k ) );
    }
    Apply( cam, out, sg_main );
    PresentersFrame( grid, dt );
}

// ===========================================================================
// multiview: nine live shots on a second monitor, click or press a number to take one
// ===========================================================================

struct Tile
{
    int shot = S_CHASE;
    std::string rule;          // TARGET, HOT1.., ATTACK1.., RIVAL, LEADER, SLOT1.., ZONE1..
    int ruleN = 1;
    tString spec;              // the setting the tile was parsed from
    Rig rig;
    eCamera * cam = 0;
    rViewport * vp = 0;
    ePlayerNetID * subject = 0;
    double subjectSince = -100;
    double deadSince = -1;
    double lastRender = -100;
};
static Tile sg_tiles[ 9 ];

// our extra cameras are flagged as main cameras (so name tags render in them), but they were
// registered as sub cameras: the flag decides which list the destructor removes them from
static void DeleteCam( eCamera *& cam )
{
    if( !cam ) return;
    eCamera * c = cam;
    cam = 0;
    c->SetCameraMain( false );
    delete c;
}
static int sg_lastTake = -1;
static float sg_mvTw = 0, sg_mvTh = 0;

static int ShotByName( std::string n )
{
    n = Upper( n );
    if( n == "CHASE" ) return S_CHASE;
    if( n == "HIGH" || n == "HIGHCHASE" || n == "HIGH_CHASE" ) return S_HIGH;
    if( n == "POV" ) return S_POV;
    if( n == "TRACKING" || n == "SIDE" ) return S_SIDE;
    if( n == "ORBIT" ) return S_ORBIT;
    if( n == "DUEL" ) return S_DUEL;
    if( n == "ACTION" || n == "WIDE" ) return S_ACTION;
    if( n == "TACTICAL" || n == "MAP" ) return S_TACTICAL;
    if( n == "FIXED" ) return S_FIXED;
    if( n == "FREE" ) return S_FREE;
    if( n == "FORTRESS" || n == "BASE" ) return S_FORTRESS;
    return -1;
}

static void ParseTile( Tile & t )
{
    std::istringstream in( t.spec.c_str() );
    std::string a, b;
    in >> a >> b;
    int shot = ShotByName( a );
    t.shot = shot < 0 ? S_CHASE : shot;
    b = Upper( b );
    t.rule = "TARGET";
    t.ruleN = 1;
    t.rig.fixed = -1;
    static char const * const rules[] = { "TARGET", "HOT", "ATTACK", "RIVAL", "LEADER", "SLOT", "ZONE", "CAM" };
    for( char const * r: rules )
    {
        size_t len = strlen( r );
        if( b.compare( 0, len, r ) == 0 )
        {
            t.rule = r;
            int n = atoi( b.c_str() + len );
            t.ruleN = n > 0 ? n : 1;
            break;
        }
    }
    if( t.shot == S_FORTRESS ) t.rig.zone = t.rule == "ZONE" ? t.ruleN - 1 : 0;
    if( t.shot == S_FIXED ) t.rig.fixed = ( t.rule == "CAM" || t.rule == "SLOT" ) ? t.ruleN - 1 : 0;
}

static std::string TileShotName( Tile const & t )
{
    if( t.shot == S_FORTRESS )
    {
        FZone * z = ZoneAt( t.rig.zone );
        return z ? Upper( TeamName( z->team ) ) + " FORTRESS" : std::string( "FORTRESS" );
    }
    if( t.shot == S_FIXED )
    {
        std::vector< Fixed > f = FixedShots();
        if( !f.empty() ) return f[ ( t.rig.fixed < 0 ? 0 : t.rig.fixed ) % f.size() ].name;
    }
    return sg_shotNames[ t.shot ];
}

static bool ShotNeedsSubject( int shot )
{
    return shot != S_ACTION && shot != S_TACTICAL && shot != S_FIXED && shot != S_FREE && shot != S_FORTRESS;
}

// who a tile should be watching now
static ePlayerNetID * ResolveSubject( Tile & t, std::vector< Entry * > const & hot, double now )
{
    if( t.rule == "TARGET" ) return sg_target;
    if( t.rule == "SLOT" )
    {
        for( Entry & e: sg_world ) if( e.slot == t.ruleN ) return e.p;
        return 0;
    }
    if( t.rule == "LEADER" )
    {
        Entry * lead = 0;
        for( Entry & e: sg_world ) if( e.alive && ( !lead || e.p->Score() > lead->p->Score() ) ) lead = &e;
        return lead ? lead->p : 0;
    }
    if( t.rule == "RIVAL" )
    {
        Entry * tg = Find( sg_target );
        Entry * r = tg && tg->alive ? NearestEnemy( *tg ) : 0;
        return r ? r->p : ( hot.size() > 1 ? hot[ 1 ]->p : 0 );
    }

    // ranked choices keep their player for a while, so the tile doesn't flicker
    Entry * cur = Find( t.subject );
    if( cur && cur->alive && now - t.subjectSince < 4 ) return t.subject;
    if( cur && !cur->alive )
    {
        if( t.deadSince < 0 ) t.deadSince = now;
        if( now - t.deadSince < 1.5 ) return t.subject;   // hold on the crash a moment
    }

    if( t.rule == "ATTACK" && sg_fortress )
    {
        // the k-th team's player deepest into an enemy fortress
        std::vector< eTeam * > teams;
        for( int i = 0; i < eTeam::teams.Len(); ++i ) if( eTeam::teams( i )->NumPlayers() > 0 ) teams.push_back( eTeam::teams( i ) );
        if( t.ruleN - 1 < int( teams.size() ) )
        {
            eTeam * team = teams[ t.ruleN - 1 ];
            Entry * best = 0;
            float bd = 1e9;
            for( Entry & e: sg_world )
            {
                if( !e.alive || e.team != team ) continue;
                float d = AttackDepth( e );
                if( e.p == t.subject ) d -= .4f;   // stickiness
                if( d < bd ) { bd = d; best = &e; }
            }
            if( best ) return best->p;
        }
    }
    int k = t.rule == "ATTACK" ? t.ruleN + 1 : t.ruleN;   // without fortresses, ATTACKn is the next hottest
    if( k - 1 < int( hot.size() ) ) return hot[ k - 1 ]->p;
    return hot.empty() ? 0 : hot.back()->p;
}

static bool TileOnAir( Tile const & t )
{
    if( !sg_active || t.shot != sg_shot ) return false;
    if( t.shot == S_FORTRESS ) return sg_main.zone == t.rig.zone;
    if( t.shot == S_FIXED ) return t.rig.fixed < 0 || sg_fixedIndex == t.rig.fixed;
    if( !ShotNeedsSubject( t.shot ) ) return true;
    return t.subject == sg_target;
}

static void TakeTile( int i )
{
    if( i < 0 || i >= 9 ) return;
    Tile & t = sg_tiles[ i ];
    if( !sg_active ) { Flash( "CAMERAS ARE NOT ON AIR" ); return; }
    if( t.subject && Find( t.subject ) ) SetTarget( t.subject, true );
    SetShot( t.shot, true );
    if( t.shot == S_FORTRESS ) sg_main.zone = t.rig.zone;
    if( t.shot == S_FIXED && t.rig.fixed >= 0 ) sg_fixedIndex = t.rig.fixed;
    if( t.rig.have )
    {
        // continue exactly where the tile's camera is: a clean cut
        sg_main = t.rig;
        sg_main.fixed = -1;
        sg_pendingCut = false;
        sg_transStart = -1;
    }
    sg_lastTake = i;
    Entry * e = Find( t.subject );
    Flash( "TAKE " + std::to_string( i + 1 ) + "  " + TileShotName( t ) + ( e && ShotNeedsSubject( t.shot ) ? "  " + Upper( PName( e->p ) ) : std::string() ) );
}

static void MultiviewEndRound()
{
    for( Tile & t: sg_tiles )
    {
        DeleteCam( t.cam );
        t.rig.have = false;
        t.subject = 0;
    }
}

static void DrawTileLabel( Tile const & t, int i, float x, float y, float w, float h )
{
    float k = h / 360.0f;
    bool air = TileOnAir( t );
    Entry * e = Find( t.subject );
    // number
    ( air ? C_RED : Col( .05f, .06f, .08f, .9f ) ).Set();
    Rect( x, y, 46 * k, 40 * k );
    Text( std::to_string( i + 1 ), 30 * k, x + 23 * k, y + 5 * k, C_TEXT, 1 );
    // shot and subject
    std::string line = TileShotName( t );
    if( e && ShotNeedsSubject( t.shot ) ) line += "  " + Upper( PName( e->p ) );
    float lw = TextW( line, 19 * k ) + 20 * k;
    C_PANEL.Set();
    Rect( x + 46 * k, y, lw, 40 * k );
    if( e && ShotNeedsSubject( t.shot ) )
    {
        Lift( sg_teamGame && e->team ? TeamCol( e->team ) : e->col ).Set();
        Rect( x + 46 * k, y + 36 * k, lw, 4 * k );
    }
    Text( line, 19 * k, x + 56 * k, y + 10 * k, e && !e->alive && ShotNeedsSubject( t.shot ) ? C_DIM : C_TEXT );
    if( air )
    {
        C_RED.Set();
        Frame( x, y, w, h, 6 * k );
        float tw = TextW( "ON AIR", 18 * k ) + 20 * k;
        Rect( x + w - tw - 6 * k, y + 6 * k, tw, 32 * k );
        Text( "ON AIR", 18 * k, x + w - 16 * k, y + 13 * k, C_TEXT, 2 );
    }
    else
    {
        Col( 1, 1, 1, .25f ).Set();
        Frame( x, y, w, h, 2 * k );
    }
}

// draws one camera into the bottom left of the back buffer, then the label, and copies it
// into a presenter window's canvas at ox, oy (canvas pixels, bottom-up)
static void RenderTileToCanvas( int view, eGrid * grid, ePlayer * lp, eCamera *& cam, rViewport *& vp, Rig & rig,
                                Entry * subject, float tw, float th, int ox, int oy, int cw,
                                std::function< void( float, float, float, float ) > const & label )
{
    if( !vp ) vp = new rViewport( 0, 0, 1, 1 );
    *vp = rViewport( 0, 0, tw / sr_screenWidth, th / sr_screenHeight );
    if( !cam )
    {
        cam = new eCamera( grid, vp, lp->netPlayer, lp, CAMERA_FREE, false );
        cam->SetCameraMain( true );   // name tags render in it
    }
    if( subject && subject->c ) cam->SetCenter( subject->c );
    else for( Entry & e: sg_world ) if( e.c ) { cam->SetCenter( e.c ); break; }
    if( !cam->Center() ) return;
    Apply( cam, rig.cur, rig );

    sr_ResetRenderState( false );
    glEnable( GL_SCISSOR_TEST );
    glScissor( 0, 0, GLsizei( tw ), GLsizei( th ) );
    glClearColor( 0, 0, 0, 1 );
    glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
    vp->Select();
    glMatrixMode( GL_PROJECTION );
    glPushMatrix();
    glMatrixMode( GL_MODELVIEW );
    glPushMatrix();
    cam->Render();
    glMatrixMode( GL_MODELVIEW );
    glPopMatrix();
    glMatrixMode( GL_PROJECTION );
    glPopMatrix();
    glMatrixMode( GL_MODELVIEW );
    sr_ResetRenderState( true );
    Begin2D();
    glEnable( GL_SCISSOR_TEST );
    glScissor( 0, 0, GLsizei( tw ), GLsizei( th ) );
    label( 0, sr_screenHeight - th, tw, th );
    glDisable( GL_SCISSOR_TEST );

    glFinish();
    glPixelStorei( GL_PACK_ALIGNMENT, 1 );
    glPixelStorei( GL_PACK_ROW_LENGTH, cw );
    unsigned char * canvas = gmv::LockCanvas( view );
    if( canvas ) glReadPixels( 0, 0, GLsizei( tw ), GLsizei( th ), GL_RGBA, GL_UNSIGNED_BYTE, canvas + ( size_t( oy ) * cw + ox ) * 4 );
    gmv::UnlockCanvas( view, ox, oy, int( tw ), int( th ) );
    glPixelStorei( GL_PACK_ROW_LENGTH, 0 );
    glPixelStorei( GL_PACK_ALIGNMENT, 4 );
}

// living players, most interesting first
static std::vector< Entry * > HotList( double now )
{
    std::vector< std::pair< float, Entry * > > scored;
    for( Entry & e: sg_world ) if( e.alive ) scored.push_back( std::make_pair( Interest( e, now ), &e ) );
    std::stable_sort( scored.begin(), scored.end(), []( std::pair< float, Entry * > const & a, std::pair< float, Entry * > const & b ){ return a.first > b.first; } );
    std::vector< Entry * > hot;
    for( auto & p: scored ) hot.push_back( p.second );
    return hot;
}

static bool MultiviewFrame( eGrid * grid, float dt )
{
    // window
    if( gmv::Stale( gmv::VIEW_MULTI ) ) gmv::Close( gmv::VIEW_MULTI );
    static double retry = 0;
    double now = Now();
    if( sg_bcMultiview && !gmv::IsOpen( gmv::VIEW_MULTI ) && now > retry )
    {
        if( !gmv::Open( gmv::VIEW_MULTI, sg_bcMvDisplay, sg_bcMvWindowed, "Armagetron Broadcast - Multiview" ) )
        {
            retry = now + 3;
            static bool told = false;
            if( !told ) { told = true; con << "Multiview: could not open a window on another monitor.\n"; }
        }
        else for( Tile & t: sg_tiles ) t.lastRender = -100;
    }
    if( !sg_bcMultiview && gmv::IsOpen( gmv::VIEW_MULTI ) ) gmv::Close( gmv::VIEW_MULTI );
    if( !gmv::IsOpen( gmv::VIEW_MULTI ) || !grid || !sr_glOut ) return false;

    ePlayer * lp = ePlayer::PlayerConfig( 0 );
    if( !lp || !lp->cam || !ObserverMode( lp ) ) return false;    // observers only

    // tile size and canvas
    float tw = std::min( float( std::max( 160, sg_bcMvTileWidth ) ), float( sr_screenWidth ) );
    float th = std::floor( tw * 9 / 16 );
    if( th > sr_screenHeight ) { th = float( sr_screenHeight ); tw = std::floor( th * 16 / 9 ); }
    tw = std::floor( tw / 2 ) * 2; th = std::floor( th / 2 ) * 2;
    if( tw < 32 || th < 18 ) return false;
    if( tw != sg_mvTw || th != sg_mvTh ) { sg_mvTw = tw; sg_mvTh = th; gmv::SetCanvasSize( gmv::VIEW_MULTI, int( tw ) * 3, int( th ) * 3 ); }
    int cw = int( tw ) * 3;

    // specs
    for( int i = 0; i < 9; ++i )
        if( !( sg_tiles[ i ].spec == sg_bcMvTile[ i ] ) ) { sg_tiles[ i ].spec = sg_bcMvTile[ i ]; ParseTile( sg_tiles[ i ] ); sg_tiles[ i ].rig.have = false; }

    // who is hot
    std::vector< Entry * > hot = HotList( now );

    // every tile's camera moves every frame (smooth), only some are drawn
    for( Tile & t: sg_tiles )
    {
        ePlayerNetID * want = ResolveSubject( t, hot, now );
        if( want != t.subject ) { t.subject = want; t.subjectSince = now; t.deadSince = -1; t.rig.have = false; }
        Entry * se = Find( t.subject );
        if( se && se->alive ) t.deadSince = -1;
        if( t.shot == S_FORTRESS && t.rule != "ZONE" ) t.rig.zone = MostThreatened();
        Pose des;
        float stiff = 0;
        if( !DesiredPose( t.rig, Shot( t.shot ), se, dt, des, stiff ) )
            DesiredPose( t.rig, S_TACTICAL, se, dt, des, stiff );
        Follow( t.rig, des, stiff, dt, !t.rig.have );
    }

    float interval = 1.0f / Clamp( sg_bcMvFps, 1, 120 );
    int budget = Clamp( sg_bcMvPerFrame, 1, 9 );
    bool any = false;
    for( int n = 0; n < budget; ++n )
    {
        // the tile that waited longest
        int pick = -1;
        double oldest = now - interval;
        for( int i = 0; i < 9; ++i ) if( sg_tiles[ i ].lastRender < oldest ) { oldest = sg_tiles[ i ].lastRender; pick = i; }
        if( pick < 0 ) break;
        Tile & t = sg_tiles[ pick ];
        t.lastRender = now;
        any = true;

        Entry * se = Find( t.subject );
        if( !se || !se->c ) se = Find( sg_target );
        int col = pick % 3, row = pick / 3;
        int ox = col * int( tw ), oy = ( 2 - row ) * int( th );
        RenderTileToCanvas( gmv::VIEW_MULTI, grid, lp, t.cam, t.vp, t.rig, se, tw, th, ox, oy, cw,
                            [ & ]( float x, float y, float w, float h ){ DrawTileLabel( t, pick, x, y, w, h ); } );
    }
    return any;
}

// ===========================================================================
// picture in picture: any shot, any subject, or a multiview tile
// ===========================================================================

static eCamera * sg_pipCam = 0;
static rViewport * sg_pipViewport = 0;
static float sg_pipRect[ 4 ];   // x, y, w, h in pixels (top left origin)
static Tile sg_pipTile;         // the parsed BROADCAST_PIP_SOURCE (its camera lives in sg_pipRig)
static int sg_pipFromTile = -1; // the source is multiview tile n (0-8)

// the setting word for each shot
static char const * const sg_shotTokens[ S_COUNT ] = { "CHASE", "HIGH", "POV", "TRACKING", "ORBIT", "DUEL", "ACTION", "TACTICAL", "FIXED", "FREE", "FORTRESS" };

static void PipParse()
{
    // v2.0 profiles: BROADCAST_PIP 2 = rival chase, 3 = target POV
    if( sg_bcPip == 2 ) sg_bcPipSource = "CHASE RIVAL";
    if( sg_bcPip == 3 ) sg_bcPipSource = "POV TARGET";
    if( sg_bcPip > 1 ) sg_bcPip = 1;
    std::string src = Upper( std::string( sg_bcPipSource.c_str() ) );
    size_t b = src.find_first_not_of( ' ' );
    src = b == std::string::npos ? std::string() : src.substr( b );
    int tile = -1;
    tString spec = sg_bcPipSource;
    if( src.compare( 0, 4, "TILE" ) == 0 )
    {
        tile = atoi( src.c_str() + 4 ) - 1;
        if( tile < 0 || tile > 8 ) tile = 0;
        spec = sg_bcMvTile[ tile ];
    }
    if( src.empty() ) spec = "TACTICAL";
    if( !( sg_pipTile.spec == spec ) || tile != sg_pipFromTile )
    {
        sg_pipTile.spec = spec;
        ParseTile( sg_pipTile );
        sg_pipFromTile = tile;
        sg_pipTile.subject = 0;
        sg_pipRig.have = false;
    }
}

static std::string PipLabel()
{
    PipParse();
    std::string l = TileShotName( sg_pipTile );
    if( sg_pipFromTile >= 0 ) l = "TILE " + std::to_string( sg_pipFromTile + 1 ) + "  " + l;
    return l;
}

static void PipSet( std::string const & spec )
{
    sg_bcPipSource = spec.c_str();
    sg_bcPip = 1;
    PipParse();
    Flash( "PIP  " + PipLabel() );
}

// the subject rule a player shot in the PiP should use
static std::string PipSubjectRule()
{
    PipParse();
    if( sg_pipFromTile < 0 && ShotNeedsSubject( sg_pipTile.shot ) )
    {
        std::string r = sg_pipTile.rule;
        if( r == "TARGET" || r == "RIVAL" || r == "LEADER" ) return r;
        return r + std::to_string( sg_pipTile.ruleN );
    }
    std::string r( sg_bcPipSubject.c_str() );
    return r.empty() ? std::string( "RIVAL" ) : r;
}

// puts a shot in the PiP (and turns it on); the same shot again turns the PiP off
static void PipShot( int shot )
{
    if( shot < 0 || shot >= S_COUNT || shot == S_FREE ) return;
    PipParse();
    bool on = sg_bcPip != 0;
    bool same = on && sg_pipFromTile < 0 && sg_pipTile.shot == shot;
    std::string spec = sg_shotTokens[ shot ];
    if( shot == S_FORTRESS )
    {
        if( !sg_fortress ) { Flash( "NO FORTRESS IN THIS ARENA" ); return; }
        int n = int( sg_zones.size() );
        int z = same && sg_pipTile.rule == "ZONE" ? sg_pipTile.ruleN % n : MostThreatened();
        spec += " ZONE" + std::to_string( z + 1 );
    }
    else if( shot == S_FIXED )
    {
        int n = std::max( 1, int( FixedShots().size() ) );
        int c = same && sg_pipTile.rule == "CAM" ? sg_pipTile.ruleN % n : 0;
        spec += " CAM" + std::to_string( c + 1 );
    }
    else
    {
        if( same ) { sg_bcPip = 0; Flash( "PIP OFF" ); return; }
        if( ShotNeedsSubject( shot ) ) spec += " " + PipSubjectRule();
    }
    PipSet( spec );
}

// mirrors multiview tile i in the PiP
static void PipTile( int i )
{
    if( i < 0 || i > 8 ) return;
    PipParse();
    if( sg_bcPip && sg_pipFromTile == i ) { sg_bcPip = 0; Flash( "PIP OFF" ); return; }
    PipSet( "TILE " + std::to_string( i + 1 ) );
    if( sg_tiles[ i ].rig.have ) { sg_pipRig = sg_tiles[ i ].rig; sg_pipTile.subject = sg_tiles[ i ].subject; sg_pipTile.subjectSince = sg_tiles[ i ].subjectSince; }
}

// the PiP follows the next / previous player
static void PipPlayer( int d )
{
    PipParse();
    if( sg_world.empty() ) return;
    ePlayerNetID * cur = sg_pipTile.subject ? sg_pipTile.subject : sg_target;
    int n = int( sg_world.size() ), at = -1;
    for( int i = 0; i < n; ++i ) if( sg_world[ i ].p == cur ) at = i;
    Entry * pick = 0;
    for( int k = 1; k <= n && !pick; ++k )
    {
        int i = ( ( at < 0 ? ( d > 0 ? -1 : 0 ) : at ) + d * k + n * 4 ) % n;
        if( sg_world[ i ].alive ) pick = &sg_world[ i ];
    }
    if( !pick ) return;
    int shot = sg_pipFromTile < 0 && ShotNeedsSubject( sg_pipTile.shot ) ? sg_pipTile.shot : S_CHASE;
    PipSet( std::string( sg_shotTokens[ shot ] ) + " SLOT" + std::to_string( pick->slot ) );
}

static std::vector< std::string > SplitList( tString const & list )
{
    std::vector< std::string > out;
    std::string cur;
    for( char const * c = list.c_str(); ; ++c )
    {
        if( !*c || *c == ';' || *c == ',' )
        {
            size_t b = cur.find_first_not_of( ' ' ), e = cur.find_last_not_of( ' ' );
            if( b != std::string::npos ) out.push_back( cur.substr( b, e - b + 1 ) );
            cur.clear();
            if( !*c ) break;
        }
        else cur += *c;
    }
    return out;
}

// steps through BROADCAST_PIP_CYCLE
static void PipCycle( int d )
{
    std::vector< std::string > list = SplitList( sg_bcPipCycle );
    if( list.empty() ) return;
    std::string cur = Upper( std::string( sg_bcPipSource.c_str() ) );
    int n = int( list.size() ), at = -1;
    for( int i = 0; i < n; ++i ) if( Upper( list[ i ] ) == cur ) at = i;
    int next = sg_bcPip ? ( ( at < 0 ? ( d > 0 ? -1 : 0 ) : at ) + d + n ) % n : ( at < 0 ? 0 : at );
    PipSet( list[ next ] );
}

static void PipToggle()
{
    if( KeyMod() & KMOD_SHIFT ) { PipCycle( 1 ); return; }
    sg_bcPip = sg_bcPip ? 0 : 1;
    sg_pipRig.have = false;
    Flash( sg_bcPip ? "PIP ON  " + PipLabel() : std::string( "PIP OFF" ) );
}

static void PipSize()
{
    std::istringstream in( sg_bcPipSizes.c_str() );
    std::vector< float > sizes;
    float v;
    while( in >> v ) if( v > .05f && v < .9f ) sizes.push_back( v );
    if( sizes.empty() ) sizes = { .2f, .26f, .34f };
    float next = sizes[ 0 ];
    for( float s: sizes ) if( s > sg_bcPipSize + .005f ) { next = s; break; }
    sg_bcPipSize = next;
    Flash( "PIP SIZE " + std::to_string( int( next * 100 + .5f ) ) + "% OF THE SCREEN WIDTH" );
}

// the PiP's camera goes on air and the program's camera goes into the PiP
static void PipSwap()
{
    if( !sg_bcPip ) { Flash( "PIP IS OFF" ); return; }
    if( !sg_active ) { Flash( "CAMERAS ARE NOT ON AIR" ); return; }
    PipParse();
    Entry * tg = Find( sg_target );
    std::string prog = sg_shotTokens[ sg_shot ];
    if( sg_shot == S_FORTRESS ) prog += " ZONE" + std::to_string( sg_main.zone + 1 );
    else if( sg_shot == S_FIXED ) prog += " CAM" + std::to_string( sg_fixedIndex + 1 );
    else if( ShotNeedsSubject( sg_shot ) && tg ) prog += " SLOT" + std::to_string( tg->slot );
    if( sg_shot == S_FREE ) prog = "TACTICAL";
    Rig progRig = sg_main;

    int shot = sg_pipTile.shot;
    ePlayerNetID * subject = sg_pipTile.subject;
    Rig pipRig = sg_pipRig;
    if( subject && Find( subject ) ) SetTarget( subject, true );
    SetShot( shot, true );
    if( shot == S_FORTRESS ) sg_main.zone = pipRig.zone;
    if( shot == S_FIXED && pipRig.fixed >= 0 ) sg_fixedIndex = pipRig.fixed;
    if( pipRig.have )
    {
        sg_main = pipRig;
        sg_main.fixed = -1;
        sg_pendingCut = false;
        sg_transStart = -1;
    }
    PipSet( prog );
    sg_pipRig = progRig;
    Flash( "SWAP: PROGRAM " + std::string( sg_shotNames[ sg_shot ] ) + ",  PIP " + PipLabel() );
}

// default picture-in-picture rectangle: x, y (top left), w, h in pixels
static void PipDefaultRect( float r[ 4 ] )
{
    float w = Clamp( sg_bcPipSize, .1f, .5f ) * sr_screenWidth;
    float h = w * 9.0f / 16.0f;
    float m = 24 * sg_ui;
    float x = ( sg_bcPipCorner == 0 || sg_bcPipCorner == 2 ) ? m : sr_screenWidth - m - w;
    float y = ( sg_bcPipCorner == 0 || sg_bcPipCorner == 1 ) ? m : sr_screenHeight - m - h;
    // stay clear of the kill feed / score bug at the top
    if( sg_bcPipCorner <= 1 ) y += 70 * sg_ui;
    r[ 0 ] = x; r[ 1 ] = y; r[ 2 ] = w; r[ 3 ] = h;
}

void sg_BroadcastRenderPiP( eGrid * grid )
{
    static double last = -1;
    double now = Now();
    float dt = last < 0 ? 0 : Clamp( float( now - last ), 0, .1f );
    last = now;

    if( !sg_bcPip || !grid || !sr_glOut || sr_screenWidth <= 0 ) return;
    ePlayer * lp = ePlayer::PlayerConfig( 0 );
    if( !lp || !lp->cam ) return;
    // PiP is an observer tool too
    if( lp->netPlayer && lp->netPlayer->Object() && lp->netPlayer->Object()->Alive() ) return;

    PipParse();
    std::vector< Entry * > hot = HotList( now );
    ePlayerNetID * want = ResolveSubject( sg_pipTile, hot, now );
    if( want != sg_pipTile.subject ) { sg_pipTile.subject = want; sg_pipTile.subjectSince = now; sg_pipTile.deadSince = -1; sg_pipRig.have = false; }
    Entry * subject = Find( sg_pipTile.subject );
    if( subject && subject->alive ) sg_pipTile.deadSince = -1;
    Shot shot = Shot( sg_pipTile.shot );
    sg_pipRig.fixed = sg_pipTile.rig.fixed;
    if( shot == S_FORTRESS ) sg_pipRig.zone = sg_pipTile.rule == "ZONE" ? sg_pipTile.rig.zone : MostThreatened();
    if( ShotNeedsSubject( shot ) && !subject ) shot = S_TACTICAL;
    Entry * t = Find( sg_target );

    float r[ 4 ];
    PipDefaultRect( r );
    float x = r[ 0 ], y = r[ 1 ], w = r[ 2 ], h = r[ 3 ];
    {
        float px, py, k;
        if( Placement( W_PIP, px, py, k ) ) { x = px * sr_screenWidth; y = py * sr_screenHeight; w *= k; h *= k; }
    }
    sg_widgetBox[ W_PIP ][ 0 ] = x; sg_widgetBox[ W_PIP ][ 1 ] = y; sg_widgetBox[ W_PIP ][ 2 ] = x + w; sg_widgetBox[ W_PIP ][ 3 ] = y + h;
    sg_widgetDrawn[ W_PIP ] = true;
    sg_pipRect[ 0 ] = x; sg_pipRect[ 1 ] = y; sg_pipRect[ 2 ] = w; sg_pipRect[ 3 ] = h;

    if( !sg_pipViewport ) sg_pipViewport = new rViewport( 0, 0, 1, 1 );
    *sg_pipViewport = rViewport( x / sr_screenWidth, 1 - ( y + h ) / sr_screenHeight, w / sr_screenWidth, h / sr_screenHeight );

    if( !sg_pipCam )
    {
        sg_pipCam = new eCamera( grid, sg_pipViewport, lp->netPlayer, lp, CAMERA_FREE, false );
        sg_pipCam->SetCameraMain( true );   // name tags render in it
        sg_pipRig.have = false;
    }
    if( subject && subject->c ) sg_pipCam->SetCenter( subject->c );
    else if( t && t->c ) sg_pipCam->SetCenter( t->c );
    else
    {
        for( Entry & e: sg_world ) if( e.c ) { sg_pipCam->SetCenter( e.c ); break; }
    }
    if( !sg_pipCam->Center() ) return;

    Pose des;
    float stiff = 0;
    if( !DesiredPose( sg_pipRig, shot, ShotNeedsSubject( shot ) ? subject : t, dt, des, stiff ) )
        if( !DesiredPose( sg_pipRig, S_TACTICAL, t, dt, des, stiff ) ) return;
    Follow( sg_pipRig, des, stiff, dt, !sg_pipRig.have );
    Apply( sg_pipCam, sg_pipRig.cur, sg_pipRig );

    // clear the PiP area, then draw the world from the PiP camera
    sr_ResetRenderState( false );
    glEnable( GL_SCISSOR_TEST );
    glScissor( GLint( x ), GLint( sr_screenHeight - y - h ), GLsizei( w ), GLsizei( h ) );
    glClearColor( 0, 0, 0, 1 );
    glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
    sg_pipViewport->Select();
    glMatrixMode( GL_PROJECTION );
    glPushMatrix();
    glMatrixMode( GL_MODELVIEW );
    glPushMatrix();
    sg_pipCam->Render();
    glMatrixMode( GL_MODELVIEW );
    glPopMatrix();
    glMatrixMode( GL_PROJECTION );
    glPopMatrix();
    glMatrixMode( GL_MODELVIEW );
    glDisable( GL_SCISSOR_TEST );
    sr_ResetRenderState( true );

    // frame and label
    Begin2D();
    bool player = ShotNeedsSubject( shot ) && subject;
    Col frame = player ? Lift( sg_teamGame && subject->team ? TeamCol( subject->team ) : subject->col ) : C_ACCENT;
    frame.Set();
    Frame( x - 2 * sg_ui, y - 2 * sg_ui, w + 4 * sg_ui, h + 4 * sg_ui, 2 * sg_ui );
    std::string label = player ? Upper( PName( subject->p ) ) + "  " + sg_shotNames[ shot ] : TileShotName( sg_pipTile );
    if( shot == S_TACTICAL && sg_pipTile.shot != S_TACTICAL ) label = "MAP";
    float lp_ = 15 * sg_ui;
    float lw = TextW( label, lp_ ) + 16 * sg_ui;
    C_PANEL.Set();
    Rect( x, y + h - 24 * sg_ui, lw, 24 * sg_ui );
    Text( label, lp_, x + 8 * sg_ui, y + h - 20 * sg_ui, C_TEXT );
}

// ===========================================================================
// team view: a wide shot of every player of one team, on a third monitor
// ===========================================================================

struct TvTile
{
    Rig rig;
    eCamera * cam = 0;
    rViewport * vp = 0;
    ePlayerNetID * p = 0;
    double lastRender = -100;
};
static TvTile sg_tv[ 9 ];
static float sg_tvTw = 0, sg_tvTh = 0;
static int sg_tvHead = 0, sg_tvRows = 2;
static eTeam * sg_tvTeamShown = 0;
static double sg_tvHeadDrawn = -100;

static std::vector< eTeam * > ActiveTeams()
{
    std::vector< eTeam * > out;
    for( int i = 0; i < eTeam::teams.Len(); ++i ) if( eTeam::teams( i )->NumPlayers() > 0 ) out.push_back( eTeam::teams( i ) );
    // the game keeps its teams sorted by score; the team view wants an order that stays put
    std::stable_sort( out.begin(), out.end(), []( eTeam * a, eTeam * b ){ return TeamName( a ) < TeamName( b ); } );
    return out;
}

static eTeam * TvTeam()
{
    std::vector< eTeam * > teams = ActiveTeams();
    if( teams.empty() ) return 0;
    int n = int( teams.size() );
    return teams[ ( sg_bcTvTeam % n + n ) % n ];
}

// the shown team's players in slot order (FFA: everybody)
static std::vector< Entry * > TvPlayers()
{
    std::vector< Entry * > out;
    eTeam * team = TvTeam();
    for( Entry & e: sg_world ) if( !sg_teamGame || e.team == team ) out.push_back( &e );
    if( out.size() > 9 ) out.resize( 9 );
    return out;
}

static int TvShot()
{
    std::istringstream in( sg_bcTvShot.c_str() );
    std::string w;
    in >> w;
    int s = ShotByName( w );
    return s < 0 || !ShotNeedsSubject( s ) ? S_HIGH : s;
}

static void TvNextTeam( int d )
{
    std::vector< eTeam * > teams = ActiveTeams();
    int n = std::max( 1, int( teams.size() ) );
    sg_bcTvTeam = ( ( sg_bcTvTeam + d ) % n + n ) % n;
    eTeam * t = TvTeam();
    Flash( "TEAM VIEW: " + ( t ? Upper( TeamName( t ) ) : std::string( "-" ) ) );
}

// takes player i of the team view: that player, with the team view's wide shot
static void TakeTv( int i )
{
    if( i < 0 || i > 8 ) return;
    if( !sg_active ) { Flash( "CAMERAS ARE NOT ON AIR" ); return; }
    std::vector< Entry * > players = TvPlayers();
    if( i >= int( players.size() ) ) { Flash( "TEAM VIEW: NO PLAYER " + std::to_string( i + 1 ) ); return; }
    Entry * e = players[ i ];
    SetTarget( e->p, true );
    if( sg_bcTvTakeShot )
    {
        SetShot( TvShot(), true );
        TvTile & tv = sg_tv[ i ];
        if( tv.p == e->p && tv.rig.have )
        {
            sg_main = tv.rig;   // a clean cut to exactly that picture, wide lens included
            sg_main.fixed = -1;
            sg_pendingCut = false;
            sg_transStart = -1;
        }
        else
        {
            sg_main.zoomMul = sg_bcTvZoom;
            sg_main.fov = sg_bcTvFov;
        }
    }
    Flash( "TEAM VIEW " + std::to_string( i + 1 ) + "  " + Upper( PName( e->p ) ) );
}

static void DrawTvLabel( int i, Entry * e, float x, float y, float w, float h )
{
    float k = h / 360.0f;
    bool air = e && sg_active && e->p == sg_target;
    ( air ? C_RED : Col( .05f, .06f, .08f, .9f ) ).Set();
    Rect( x, y, 46 * k, 40 * k );
    Text( std::to_string( i + 1 ), 30 * k, x + 23 * k, y + 5 * k, C_TEXT, 1 );
    std::string line = e ? Upper( PName( e->p ) ) : std::string( "NO PLAYER" );
    if( e && !e->alive ) line += "  DEREZZED";
    float lw = TextW( line, 19 * k ) + 20 * k;
    C_PANEL.Set();
    Rect( x + 46 * k, y, lw, 40 * k );
    if( e )
    {
        Lift( sg_teamGame && e->team ? TeamCol( e->team ) : e->col ).Set();
        Rect( x + 46 * k, y + 36 * k, lw, 4 * k );
    }
    Text( line, 19 * k, x + 56 * k, y + 10 * k, e && e->alive ? C_TEXT : C_DIM );
    if( e && e->c )
    {
        std::string sp = std::to_string( int( e->speed + .5f ) ) + " SPEED";
        float sw = TextW( sp, 16 * k ) + 18 * k;
        C_PANEL.Set();
        Rect( x, y + h - 34 * k, sw, 34 * k );
        Text( sp, 16 * k, x + 9 * k, y + h - 27 * k, C_DIM );
    }
    if( air )
    {
        C_RED.Set();
        Frame( x, y, w, h, 6 * k );
        float tw = TextW( "ON AIR", 18 * k ) + 20 * k;
        Rect( x + w - tw - 6 * k, y + 6 * k, tw, 32 * k );
        Text( "ON AIR", 18 * k, x + w - 16 * k, y + 13 * k, C_TEXT, 2 );
    }
    else
    {
        Col( 1, 1, 1, .25f ).Set();
        Frame( x, y, w, h, 2 * k );
    }
}

static void DrawTvHeader( float x, float y, float w, float h )
{
    eTeam * team = TvTeam();
    Col tc = team ? Lift( TeamCol( team ) ) : C_ACCENT;
    Col( .03f, .035f, .05f, 1 ).Set();
    Rect( x, y, w, h );
    tc.Set();
    Rect( x, y + h - 4 * ( h / 60 ), w, 4 * ( h / 60 ) );
    Rect( x, y, 12 * ( h / 60 ), h );
    float k = h / 60;
    std::string name = team ? Upper( TeamName( team ) ) : std::string( sg_teamGame ? "NO TEAM" : "ALL PLAYERS" );
    if( !sg_teamGame ) name = "ALL PLAYERS";
    Text( name, 30 * k, x + 30 * k, y + 12 * k, tc );
    std::string info;
    if( team && sg_teamGame )
    {
        info = std::to_string( team->AlivePlayers() ) + " / " + std::to_string( team->NumPlayers() ) + " ALIVE     SCORE " + std::to_string( team->Score() );
        for( FZone const & z: sg_zones ) if( z.team == team ) info += "     FORTRESS " + std::to_string( int( z.conquest * 100 + .5f ) ) + "% TAKEN";
    }
    Text( info, 20 * k, x + 30 * k + TextW( name, 30 * k ) + 40 * k, y + 20 * k, C_TEXT );
    Text( ".  NEXT TEAM     ALT + 1-9 OR CLICK: TAKE", 16 * k, x + w - 20 * k, y + 22 * k, C_DIM, 2 );
}

static bool TeamViewFrame( eGrid * grid, float dt )
{
    if( gmv::Stale( gmv::VIEW_TEAM ) ) gmv::Close( gmv::VIEW_TEAM );
    static double retry = 0;
    double now = Now();
    if( sg_bcTeamView && !gmv::IsOpen( gmv::VIEW_TEAM ) && now > retry )
    {
        if( !gmv::Open( gmv::VIEW_TEAM, sg_bcTvDisplay, sg_bcTvWindowed, "Armagetron Broadcast - Team View" ) )
        {
            retry = now + 3;
            static bool told = false;
            if( !told ) { told = true; con << "Team view: could not open a window on another monitor.\n"; }
        }
        else { for( TvTile & t: sg_tv ) t.lastRender = -100; sg_tvHeadDrawn = -100; }
    }
    if( !sg_bcTeamView && gmv::IsOpen( gmv::VIEW_TEAM ) ) gmv::Close( gmv::VIEW_TEAM );
    if( !gmv::IsOpen( gmv::VIEW_TEAM ) || !grid || !sr_glOut ) return false;

    ePlayer * lp = ePlayer::PlayerConfig( 0 );
    if( !lp || !lp->cam || !ObserverMode( lp ) ) return false;

    std::vector< Entry * > players = TvPlayers();
    int rows = players.size() > 6 ? 3 : 2;

    // tile size and canvas: 3 columns, a header strip on top
    float tw = std::min( float( std::max( 160, sg_bcTvTileWidth ) ), float( sr_screenWidth ) );
    float th = std::floor( tw * 9 / 16 );
    if( th > sr_screenHeight ) { th = float( sr_screenHeight ); tw = std::floor( th * 16 / 9 ); }
    tw = std::floor( tw / 2 ) * 2; th = std::floor( th / 2 ) * 2;
    if( tw < 32 || th < 18 ) return false;
    int head = std::max( 16, int( th * .16f ) );
    if( tw != sg_tvTw || th != sg_tvTh || rows != sg_tvRows || head != sg_tvHead )
    {
        sg_tvTw = tw; sg_tvTh = th; sg_tvRows = rows; sg_tvHead = head;
        gmv::SetCanvasSize( gmv::VIEW_TEAM, int( tw ) * 3, int( th ) * rows + head );
        for( TvTile & t: sg_tv ) t.lastRender = -100;
        sg_tvHeadDrawn = -100;
    }
    int cw = int( tw ) * 3;

    eTeam * team = TvTeam();
    if( team != sg_tvTeamShown )
    {
        sg_tvTeamShown = team;
        for( TvTile & t: sg_tv ) { t.p = 0; t.rig.have = false; t.lastRender = -100; }
        sg_tvHeadDrawn = -100;
    }

    // every camera moves every frame
    int shot = TvShot();
    for( int i = 0; i < 3 * rows; ++i )
    {
        TvTile & t = sg_tv[ i ];
        Entry * e = i < int( players.size() ) ? players[ i ] : 0;
        ePlayerNetID * p = e ? e->p : 0;
        if( p != t.p ) { t.p = p; t.rig.have = false; t.lastRender = -100; }
        if( !e ) continue;
        t.rig.zoomMul = Clamp( sg_bcTvZoom, .2f, 6 );
        t.rig.fov = sg_bcTvFov;
        Pose des;
        float stiff = 0;
        if( DesiredPose( t.rig, Shot( shot ), e, dt, des, stiff ) ) Follow( t.rig, des, stiff, dt, !t.rig.have );
    }

    bool any = false;
    // header strip, drawn in screen-wide pieces
    if( now - sg_tvHeadDrawn > .5 )
    {
        sg_tvHeadDrawn = now;
        any = true;
        int seg = std::min( cw, sr_screenWidth );
        for( int sx = 0; sx < cw; sx += seg )
        {
            int sw = std::min( seg, cw - sx );
            sr_ResetRenderState( true );
            glViewport( 0, 0, sr_screenWidth, sr_screenHeight );
            Begin2D();
            glEnable( GL_SCISSOR_TEST );
            glScissor( 0, 0, sw, head );
            glClearColor( 0, 0, 0, 1 );
            glClear( GL_COLOR_BUFFER_BIT );
            DrawTvHeader( float( -sx ), float( sr_screenHeight - head ), float( cw ), float( head ) );
            glDisable( GL_SCISSOR_TEST );
            glFinish();
            glPixelStorei( GL_PACK_ALIGNMENT, 1 );
            glPixelStorei( GL_PACK_ROW_LENGTH, cw );
            unsigned char * canvas = gmv::LockCanvas( gmv::VIEW_TEAM );
            int oy = int( th ) * rows;
            if( canvas ) glReadPixels( 0, 0, sw, head, GL_RGBA, GL_UNSIGNED_BYTE, canvas + ( size_t( oy ) * cw + sx ) * 4 );
            gmv::UnlockCanvas( gmv::VIEW_TEAM, sx, oy, sw, head );
            glPixelStorei( GL_PACK_ROW_LENGTH, 0 );
            glPixelStorei( GL_PACK_ALIGNMENT, 4 );
        }
    }

    float interval = 1.0f / Clamp( sg_bcTvFps, 1, 120 );
    int budget = Clamp( sg_bcTvPerFrame, 1, 9 );
    for( int n = 0; n < budget; ++n )
    {
        int pick = -1;
        double oldest = now - interval;
        for( int i = 0; i < 3 * rows; ++i ) if( sg_tv[ i ].lastRender < oldest ) { oldest = sg_tv[ i ].lastRender; pick = i; }
        if( pick < 0 ) break;
        TvTile & t = sg_tv[ pick ];
        t.lastRender = now;
        any = true;
        Entry * e = Find( t.p );
        int col = pick % 3, row = pick / 3;
        int ox = col * int( tw ), oy = ( rows - 1 - row ) * int( th );
        if( e && t.rig.have )
            RenderTileToCanvas( gmv::VIEW_TEAM, grid, lp, t.cam, t.vp, t.rig, e, tw, th, ox, oy, cw,
                                [ & ]( float x, float y, float w, float h ){ DrawTvLabel( pick, e, x, y, w, h ); } );
        else
        {
            // empty slot: a dark card
            t.lastRender = now + 1;
            sr_ResetRenderState( true );
            glViewport( 0, 0, sr_screenWidth, sr_screenHeight );
            Begin2D();
            glEnable( GL_SCISSOR_TEST );
            glScissor( 0, 0, GLsizei( tw ), GLsizei( th ) );
            glClearColor( .02f, .025f, .03f, 1 );
            glClear( GL_COLOR_BUFFER_BIT );
            DrawTvLabel( pick, 0, 0, sr_screenHeight - th, tw, th );
            glDisable( GL_SCISSOR_TEST );
            glFinish();
            glPixelStorei( GL_PACK_ALIGNMENT, 1 );
            glPixelStorei( GL_PACK_ROW_LENGTH, cw );
            unsigned char * canvas = gmv::LockCanvas( gmv::VIEW_TEAM );
            if( canvas ) glReadPixels( 0, 0, GLsizei( tw ), GLsizei( th ), GL_RGBA, GL_UNSIGNED_BYTE, canvas + ( size_t( oy ) * cw + ox ) * 4 );
            gmv::UnlockCanvas( gmv::VIEW_TEAM, ox, oy, int( tw ), int( th ) );
            glPixelStorei( GL_PACK_ROW_LENGTH, 0 );
            glPixelStorei( GL_PACK_ALIGNMENT, 4 );
        }
    }
    return any;
}

// clicks on the team view: the header switches teams, a tile is taken
static void TeamViewClick( float cx, float cy )
{
    if( sg_tvTw <= 0 ) return;
    if( cy < sg_tvHead ) { TvNextTeam( 1 ); return; }
    int col = Clamp( int( cx / sg_tvTw ), 0, 2 ), row = Clamp( int( ( cy - sg_tvHead ) / sg_tvTh ), 0, sg_tvRows - 1 );
    TakeTv( row * 3 + col );
}

// both presenter windows, once per frame
static void PresentersFrame( eGrid * grid, float dt )
{
    gmv::Update();
    bool any = MultiviewFrame( grid, dt );
    if( TeamViewFrame( grid, dt ) ) any = true;
    if( any )
    {
        // the game's own frame starts from a clean buffer
        glDisable( GL_SCISSOR_TEST );
        glClearColor( 0, 0, 0, 1 );
        glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
        sr_ResetRenderState( false );
    }
}

// ---------------------------------------------------------------------------
// round start / end
// ---------------------------------------------------------------------------

void sg_BroadcastNewRound()
{
    sg_pipRig.have = false;
    sg_main.have = false;
    sg_pendingCut = true;
    sg_transStart = -1;
}

void sg_BroadcastEndRound()
{
    MultiviewEndRound();
    for( TvTile & t: sg_tv )
    {
        DeleteCam( t.cam );
        t.rig.have = false;
        t.p = 0;
    }
    DeleteCam( sg_pipCam );
    if( sg_active )
    {
        ePlayer * lp = ePlayer::PlayerConfig( 0 );
        if( lp && lp->cam ) lp->cam->SetBroadcastControlled( false );
    }
}


// ===========================================================================
// broadcast graphics
// ===========================================================================

static void DrawScoreBug()
{
    float s = sg_ui;
    float cy = 22 * s;
    float h = 46 * s;
    float cw = 150 * s;
    float cx = sr_screenWidth * .5f - cw * .5f;

    std::vector< eTeam * > teams;
    for( int i = 0; i < eTeam::teams.Len(); ++i ) if( eTeam::teams( i )->NumPlayers() > 0 ) teams.push_back( eTeam::teams( i ) );

    // centre: title and clock
    C_PANEL2.Set();
    Rect( cx, cy, cw, h );
    C_ACCENT.Set();
    Rect( cx, cy + h - 3 * s, cw, 3 * s );
    Text( Upper( Title() ), 13 * s, cx + cw * .5f, cy + 5 * s, C_DIM, 1, cw - 12 * s );
    double gt = se_GameTime();
    std::string clock = gt < 0 ? std::string( "GET READY" ) : RoundClock();
    Text( clock, ( gt < 0 ? 15 : 21 ) * s, cx + cw * .5f, cy + ( gt < 0 ? 22 : 18 ) * s, C_TEXT, 1 );

    if( sg_teamGame && teams.size() >= 2 )
    {
        // the first two teams flank the clock; more teams follow in a row below
        for( int side = 0; side < 2; ++side )
        {
            eTeam * team = teams[ side ];
            Col tc = TeamCol( team );
            float tw = 300 * s;
            float x = side == 0 ? cx - tw : cx + cw;
            C_PANEL.Set();
            Rect( x, cy, tw, h );
            tc.Set();
            if( side == 0 ) Rect( x, cy, 8 * s, h ); else Rect( x + tw - 8 * s, cy, 8 * s, h );
            // score box
            float sw = 62 * s;
            float sx = side == 0 ? x + tw - sw : x;
            RectGradH( sx, cy, sw, h, tc.A( side == 0 ? .25f : .55f ), tc.A( side == 0 ? .55f : .25f ) );
            Text( std::to_string( team->Score() ), 28 * s, sx + sw * .5f, cy + 9 * s, C_TEXT, 1 );
            // name and alive pips
            std::string name = Upper( TeamName( team ) );
            float nx = side == 0 ? x + 18 * s : x + sw + 12 * s;
            Text( name, 18 * s, nx, cy + 6 * s, C_TEXT, 0, tw - sw - 34 * s );
            int np = team->NumPlayers(), na = team->AlivePlayers();
            for( int i = 0; i < np && i < 12; ++i )
            {
                ( i < na ? Lift( tc ) : C_DIM.A( .35f ) ).Set();
                Rect( nx + i * 14 * s, cy + 31 * s, 10 * s, 6 * s );
            }
        }
        if( teams.size() > 2 )
        {
            float x = sr_screenWidth * .5f, y = cy + h + 6 * s;
            float pw = 150 * s;
            float total = pw * ( teams.size() - 2 );
            x -= total * .5f;
            for( size_t i = 2; i < teams.size(); ++i, x += pw )
            {
                C_PANEL.Set();
                Rect( x, y, pw - 4 * s, 24 * s );
                TeamCol( teams[ i ] ).Set();
                Rect( x, y, 5 * s, 24 * s );
                Text( Upper( TeamName( teams[ i ] ) ), 13 * s, x + 10 * s, y + 5 * s, C_TEXT, 0, pw - 60 * s );
                Text( std::to_string( teams[ i ]->Score() ), 15 * s, x + pw - 12 * s, y + 4 * s, C_TEXT, 2 );
            }
        }
    }
    else
    {
        // free for all: alive count left, top three right
        float tw = 170 * s;
        float x = cx - tw;
        C_PANEL.Set();
        Rect( x, cy, tw, h );
        Text( std::to_string( AliveCount() ), 28 * s, x + tw - 16 * s, cy + 9 * s, C_TEXT, 2 );
        Text( "ALIVE", 14 * s, x + 16 * s, cy + 15 * s, C_DIM );

        std::vector< Entry * > lead;
        for( Entry & e: sg_world ) lead.push_back( &e );
        std::stable_sort( lead.begin(), lead.end(), []( Entry * a, Entry * b ){ return a->p->Score() > b->p->Score(); } );
        float lw = 330 * s;
        x = cx + cw;
        C_PANEL.Set();
        Rect( x, cy, lw, h );
        float lx = x + 12 * s;
        for( size_t i = 0; i < lead.size() && i < 3; ++i )
        {
            Entry * e = lead[ i ];
            Col c = Lift( e->col );
            c.Set();
            Rect( lx, cy + 10 * s, 4 * s, h - 20 * s );
            Text( PName( e->p ), 14 * s, lx + 9 * s, cy + 7 * s, e->alive ? C_TEXT : C_DIM, 0, 70 * s );
            Text( std::to_string( e->p->Score() ), 15 * s, lx + 9 * s, cy + 24 * s, c );
            lx += 104 * s;
        }
    }
}

static void DrawKillFeed()
{
    float s = sg_ui;
    double now = Now();
    float x = sr_screenWidth - 30 * s;
    float y = 24 * s + ( sg_bcPip && sg_bcPipCorner == 1 && sg_pipCam && sg_bcLayout[ W_PIP ].empty() && sg_bcLayout[ W_KILLFEED ].empty() ? sg_pipRect[ 3 ] + 90 * s : 0 );
    int shown = 0;
    for( int i = int( sg_events.size() ) - 1; i >= 0 && shown < 6; --i )
    {
        Event const & e = sg_events[ i ];
        if( e.type != "kill" && e.type != "death" ) continue;
        float age = float( now - e.wall );
        if( age > 8 ) break;
        float a = Clamp( ( 8 - age ) / .6f, 0, 1 ) * Clamp( age / .15f, 0, 1 );
        float px = 16 * s, h = 30 * s;
        float wv = TextW( e.victim, px ), wk = e.known ? TextW( e.killer, px ) : 0;
        float icon = 26 * s;
        float w = 20 * s + wv + icon + ( e.known ? wk + 8 * s : 0 );
        float bx = x - w;
        C_PANEL.Set( a );
        Rect( bx, y, w, h );
        float tx = bx + 10 * s;
        if( e.known )
        {
            Lift( e.kc ).A( a ).Set();
            Rect( bx, y, 3 * s, h );
            Text( e.killer, px, tx, y + 6 * s, Lift( e.kc ).A( a ) );
            tx += wk + 8 * s;
        }
        // derez icon: a small X
        C_RED.Set( a );
        glLineWidth( 2 * s );
        float ix = tx + icon * .5f - 6 * s, iy = y + h * .5f;
        Line( ix - 6 * s, iy - 6 * s, ix + 6 * s, iy + 6 * s );
        Line( ix - 6 * s, iy + 6 * s, ix + 6 * s, iy - 6 * s );
        glLineWidth( 1 );
        tx += icon;
        Text( e.victim, px, tx, y + 6 * s, Lift( e.vc ).A( a * .8f ) );
        y += h + 5 * s;
        ++shown;
    }
}

static void DrawLowerThird()
{
    Entry * t = Find( sg_target );
    if( sg_editing && !t && !sg_world.empty() ) t = &sg_world[ 0 ];
    if( !t || ( !sg_active && !sg_editing ) ) return;
    double age = sg_editing ? 1.0 : Now() - sg_lowerThirdStart;
    float a = 1;
    if( sg_bcLowerThird == 1 && !sg_editing )
    {
        if( age > 5.5 ) return;
        a = Clamp( float( age ) / .25f, 0, 1 ) * Clamp( float( 5.5 - age ) / .4f, 0, 1 );
    }
    float s = sg_ui;
    float x = sr_screenWidth * .05f, h = 74 * s;
    float y = sr_screenHeight * .95f - h - 10 * s;
    // slide in
    float slide = ( 1 - Smoothstep( float( age ) / .35f ) ) * -40 * s;
    if( sg_bcLowerThird == 2 ) slide = 0;
    x += slide;
    Col tc = sg_teamGame && t->team ? TeamCol( t->team ) : t->col;
    std::string name = Upper( PName( t->p ) );
    float w = std::max( 380 * s, TextW( name, 30 * s ) + 140 * s );
    C_PANEL2.Set( a );
    Rect( x, y, w, h );
    Lift( tc ).Set( a );
    Rect( x, y, 10 * s, h );
    // slot badge
    C_PANEL.Set( a );
    Rect( x + w - 64 * s, y, 64 * s, h );
    Text( std::to_string( t->slot ), 30 * s, x + w - 32 * s, y + 18 * s, C_DIM.A( a ), 1 );
    Text( name, 30 * s, x + 26 * s, y + 8 * s, C_TEXT.A( a ), 0, w - 110 * s );
    std::string sub;
    if( sg_teamGame && t->team ) sub = Upper( TeamName( t->team ) ) + "   ";
    sub += "SCORE " + std::to_string( t->p->Score() );
    if( t->alive ) { char buf[ 32 ]; snprintf( buf, sizeof( buf ), "   SPEED %d", int( t->speed + .5f ) ); sub += buf; }
    else sub += "   DEREZZED";
    Text( sub, 15 * s, x + 26 * s, y + 46 * s, Lift( tc ).A( a ), 0, w - 110 * s );
}

static void DrawRoster()
{
    float s = sg_ui;
    float x = 24 * s, y = sr_screenHeight * .28f;
    float w = 250 * s, row = 26 * s;
    eTeam * lastTeam = (eTeam *)1;
    for( Entry & e: sg_world )
    {
        if( sg_teamGame && e.team != lastTeam )
        {
            lastTeam = e.team;
            y += 6 * s;
            Col tc = TeamCol( e.team );
            C_PANEL2.Set();
            Rect( x, y, w, row );
            tc.Set();
            Rect( x, y, 5 * s, row );
            Text( Upper( TeamName( e.team ) ), 14 * s, x + 12 * s, y + 5 * s, C_TEXT, 0, w - 60 * s );
            Text( e.team ? std::to_string( e.team->Score() ) : "", 15 * s, x + w - 10 * s, y + 4 * s, C_TEXT, 2 );
            y += row;
        }
        bool watched = e.p == sg_target;
        ( watched ? Col( .1f, .16f, .2f, .9f ) : C_PANEL ).Set();
        Rect( x, y, w, row );
        if( watched ) { C_ACCENT.Set(); Rect( x, y, 3 * s, row ); }
        Text( std::to_string( e.slot % 10 ), 13 * s, x + 16 * s, y + 6 * s, C_DIM, 1 );
        ( e.alive ? Lift( e.col ) : C_DIM.A( .4f ) ).Set();
        Rect( x + 30 * s, y + 9 * s, 8 * s, 8 * s );
        Text( PName( e.p ), 14 * s, x + 46 * s, y + 5 * s, e.alive ? C_TEXT : C_DIM, 0, w - 100 * s );
        Text( std::to_string( e.p->Score() ), 14 * s, x + w - 10 * s, y + 5 * s, C_DIM, 2 );
        y += row;
    }
}

static void DrawBanner()
{
    double age = Now() - sg_bannerStart;
    if( sg_editing && ( age > 4.5 || sg_bannerText.empty() ) )
    {
        age = 1;
        if( sg_bannerText.empty() ) { sg_bannerText = "TEAM BLUE WINS THE ROUND"; sg_bannerCol = C_ACCENT; }
    }
    if( age > 4.5 || sg_bannerText.empty() ) return;
    float a = Clamp( float( age ) / .3f, 0, 1 ) * Clamp( float( 4.5 - age ) / .5f, 0, 1 );
    float s = sg_ui;
    float h = 70 * s;
    float y = sr_screenHeight * .30f;
    float wide = Smoothstep( float( age ) / .4f );
    float w = ( TextW( sg_bannerText, 34 * s ) + 120 * s ) * ( .6f + .4f * wide );
    float x = sr_screenWidth * .5f - w * .5f;
    C_PANEL2.Set( a );
    Rect( x, y, w, h );
    Lift( sg_bannerCol ).Set( a );
    Rect( x, y, w, 4 * s );
    Rect( x, y + h - 4 * s, w, 4 * s );
    Text( sg_bannerText, 34 * s, sr_screenWidth * .5f, y + 16 * s, C_TEXT.A( a ), 1, w - 40 * s );
}

static void DrawSafeArea()
{
    float W = sr_screenWidth, H = sr_screenHeight;
    Col( 1, .85f, .2f, .5f ).Set();
    Frame( W * .035f, H * .035f, W * .93f, H * .93f, 1 );          // action safe 93%
    Col( .3f, 1, .5f, .5f ).Set();
    Frame( W * .05f, H * .05f, W * .90f, H * .90f, 1 );            // title safe 90%
    Col( 1, 1, 1, .35f ).Set();
    Line( W * .5f - 20, H * .5f, W * .5f + 20, H * .5f );
    Line( W * .5f, H * .5f - 20, W * .5f, H * .5f + 20 );
}

static void DrawOperator()
{
    double now = Now();
    bool show = sg_help || sg_bcOperator == 2 || ( sg_bcOperator == 1 && now - sg_opFlash < 3.5 );
    if( !show ) return;
    float a = sg_bcOperator == 2 || sg_help ? 1 : Clamp( float( 3.5 - ( now - sg_opFlash ) ) / .5f, 0, 1 );
    float s = sg_ui;
    float x = 20 * s, y = sr_screenHeight - 20 * s - 52 * s;
    if( sg_bcGraphics && sg_bcLowerThird ) y = sr_screenHeight * .95f - 74 * s - 10 * s - 62 * s;

    Entry * t = Find( sg_target );
    std::string line1;
    line1 += sg_active ? "CAMERAS ON" : ( sg_bcCameras ? "CAMERAS WAIT (you are playing)" : "CAMERAS OFF" );
    line1 += "   DIRECTOR ";
    if( sg_bcAuto )
    {
        if( now < sg_manualUntil ) line1 += "AUTO (paused " + std::to_string( int( sg_manualUntil - now + .9 ) ) + "s)";
        else line1 += "AUTO";
    }
    else line1 += "MANUAL";
    line1 += std::string( "   SHOT " ) + sg_shotNames[ sg_shot ];
    if( sg_shot == S_FIXED )
    {
        std::vector< Fixed > f = FixedShots();
        if( !f.empty() ) line1 += " " + f[ ( sg_fixedIndex % f.size() + f.size() ) % f.size() ].name;
    }
    if( sg_shot == S_FORTRESS )
    {
        FZone * z = ZoneAt( sg_main.zone );
        if( z ) line1 += " " + Upper( TeamName( z->team ) );
    }
    std::string line2 = "TARGET " + ( t ? std::to_string( t->slot ) + " " + PName( t->p ) : std::string( "-" ) );
    line2 += "   PIP " + ( sg_bcPip ? PipLabel() : std::string( "OFF" ) );
    line2 += sg_bcClean ? "   CLEAN FEED" : "   GAME HUD";
    line2 += sg_bcTransition ? "   GLIDE" : "   CUTS";
    if( gbh::Running() ) line2 += "   DATA :" + std::to_string( gbh::Port() );
    if( gmv::IsOpen( gmv::VIEW_MULTI ) ) line2 += "   MULTIVIEW";
    if( gmv::IsOpen( gmv::VIEW_TEAM ) ) { eTeam * tvt = TvTeam(); line2 += "   TEAM VIEW " + ( tvt && sg_teamGame ? Upper( TeamName( tvt ) ) : std::string( "ALL" ) ); }
    if( sg_fortress ) line2 += "   FORTRESS x" + std::to_string( sg_zones.size() );
    line2 += "   F1 HELP";

    float px = 14 * s;
    float w = std::max( TextW( line1, px ), TextW( line2, px ) ) + 30 * s;
    float h = 46 * s;
    bool msg = now - sg_opMessageTime < 3 && !sg_opMessage.empty();
    if( msg ) { w = std::max( w, TextW( sg_opMessage, px ) + 30 * s ); }
    C_PANEL.Set( a );
    Rect( x, y, w, h + ( msg ? 22 * s : 0 ) );
    ( sg_active ? C_RED : C_DIM ).Set( a );
    Rect( x, y, 4 * s, h + ( msg ? 22 * s : 0 ) );
    Text( line1, px, x + 14 * s, y + 6 * s, C_TEXT.A( a ) );
    Text( line2, px, x + 14 * s, y + 25 * s, C_DIM.A( a ) );
    if( msg ) Text( sg_opMessage, px, x + 14 * s, y + 45 * s, C_ACCENT.A( a ) );
}

static void DrawHelp()
{
    if( !sg_help ) return;
    static char const * const lines[] = {
        "BROADCAST KEYS  (no numpad needed; rebind under Global Keyboard Configuration)",
        "",
        "F1  this help            F2  cameras on/off          F3 or A  auto-director",
        "F4  clean feed           F5  broadcast graphics      F6  name tags",
        "F7  PiP on/off (Shift: next PiP preset)              F8  highlight marker      F9  save camera preset",
        "F10 roster               F11 operator HUD mode       F12 safe-area guides",
        "M   multiview (2nd monitor)    ,  team view (3rd monitor)    .  team view: next team (Shift: back)",
        "=   layout editor    '  gauge on/off (Shift: speed+rubber+brake / speed+rubber / speed)",
        "",
        "SHOTS   Q chase   W high chase   E POV   R tracking   T tactical map   Y orbit",
        "        U action (everyone)   I free camera   O fixed (again = next)   P duel",
        "        Z fortress (again = next fortress)   /  next shot type   N  glide / cut",
        "",
        "PiP     Shift + a shot letter: that shot in the PiP (again: PiP off)   Ctrl + 1-9: multiview tile in the PiP",
        "        \\  swap PiP and program    -  PiP size    ;  PiP corner    Shift + [ / ]: PiP player",
        "",
        "PLAYERS 1-9, 0  follow slot 1-10  (multiview open: take tile 1-9; Shift swaps)   Alt + 1-9: take team view player",
        "        [ / ]  previous / next player   C  follow leader   X  follow last killer   V  name card",
        "",
        "Arrows Up/Down  zoom in / out   Left/Right  previous / next player   (free camera: fly)",
        "Page Up / Down  raise / lower   End or Backspace  reset this shot",
        "Free camera: hold the right mouse button to look around, mouse wheel = speed",
        "Multiview: click a tile to take it (Ctrl + click: into the PiP).   Team view: click a player, click the top bar for the next team.",
    };
    float s = sg_ui;
    float px = 16 * s, row = 24 * s;
    int n = sizeof( lines ) / sizeof( lines[ 0 ] );
    float w = 0;
    for( int i = 0; i < n; ++i ) w = std::max( w, TextW( lines[ i ], px ) );
    w += 60 * s;
    float h = n * row + 40 * s;
    float x = sr_screenWidth * .5f - w * .5f, y = sr_screenHeight * .5f - h * .5f;
    Col( .02f, .025f, .035f, .94f ).Set();
    Rect( x, y, w, h );
    C_ACCENT.Set();
    Rect( x, y, w, 3 * s );
    for( int i = 0; i < n; ++i )
        Text( lines[ i ], px, x + 30 * s, y + 20 * s + i * row, i == 0 ? C_ACCENT : C_TEXT );
}

// default anchor of each widget, in pixels: the point the layout editor moves
static void DefaultAnchor( int w, float & ax, float & ay )
{
    float s = sg_ui, W = sr_screenWidth, H = sr_screenHeight;
    switch( w )
    {
    case W_SCOREBUG: ax = W * .5f; ay = 22 * s; break;
    case W_FORTRESS: ax = W * .5f; ay = 22 * s + 46 * s + 8 * s; break;
    case W_KILLFEED: ax = W - 30 * s; ay = 24 * s; break;
    case W_LOWER:    ax = W * .05f; ay = H * .95f - 84 * s; break;
    case W_ROSTER:   ax = 24 * s; ay = H * .28f; break;
    case W_BANNER:   ax = W * .5f; ay = H * .30f; break;
    case W_GAUGE:    ax = W * .5f; ay = H - 24 * s; break;
    case W_PIP:
    {
        float r[ 4 ];
        PipDefaultRect( r );
        ax = r[ 0 ]; ay = r[ 1 ];
        break;
    }
    default: ax = ay = 0;
    }
}

// fortress status: one panel per fortress with how far it has been taken
static void DrawFortress()
{
    struct Row { std::string name; Col col; float conquest; int in; bool taken; };
    std::vector< Row > rows;
    for( FZone const & z: sg_zones )
    {
        Row r;
        r.name = Upper( TeamName( z.team ) );
        r.col = TeamCol( z.team );
        r.conquest = z.conquest;
        r.in = z.enemiesIn;
        r.taken = false;
        for( auto & pk: sg_zonePeak ) if( pk.first == z.shape && pk.second >= .97f ) r.taken = true;
        rows.push_back( r );
    }
    if( rows.empty() && sg_editing )
    {
        Row a = { "TEAM BLUE", Col( .25f, .45f, 1 ), .35f, 2, false };
        Row b = { "TEAM GOLD", Col( 1, .8f, .2f ), 0, 0, false };
        rows.push_back( a ); rows.push_back( b );
    }
    if( rows.empty() ) return;
    if( rows.size() > 4 ) rows.resize( 4 );
    float s = sg_ui;
    float bw = 236 * s, bh = 38 * s, gap = 8 * s;
    float total = rows.size() * bw + ( rows.size() - 1 ) * gap;
    float ax, ay;
    DefaultAnchor( W_FORTRESS, ax, ay );
    float x = ax - total * .5f, y = ay;
    double now = Now();
    for( Row const & r: rows )
    {
        C_PANEL.Set();
        Rect( x, y, bw, bh );
        Lift( r.col ).Set();
        Rect( x, y, 5 * s, bh );
        Text( r.name + " FORTRESS", 12 * s, x + 14 * s, y + 5 * s, C_TEXT, 0, bw - 110 * s );
        std::string st;
        Col sc = C_DIM;
        bool blink = int( now * 2.5 ) % 2 == 0;
        if( r.taken ) { st = "TAKEN"; sc = C_RED; }
        else if( r.in > 0 ) { st = r.in > 1 ? "UNDER ATTACK x" + std::to_string( r.in ) : "UNDER ATTACK"; sc = blink ? C_RED : Col( 1, .65f, .3f ); }
        else if( r.conquest > .02f ) { st = "RECOVERING"; sc = Col( 1, .8f, .35f ); }
        else st = "SECURE";
        Text( st, 11 * s, x + bw - 10 * s, y + 6 * s, sc, 2 );
        // conquest bar
        float bx = x + 14 * s, by = y + 24 * s, bwid = bw - 24 * s, bht = 7 * s;
        C_DIM.A( .25f ).Set();
        Rect( bx, by, bwid, bht );
        float c = r.taken ? 1 : Clamp( r.conquest, 0, 1 );
        Col fill = c > .66f ? C_RED : ( c > .33f ? Col( 1, .62f, .2f ) : Col( 1, .85f, .3f ) );
        fill.Set();
        if( c > 0 ) Rect( bx, by, bwid * c, bht );
        x += bw + gap;
    }
}

// is shot in a list of shot names ("TACTICAL ACTION", commas or semicolons allowed)
static bool ShotListed( tString const & list, int shot )
{
    std::string l( list.c_str() );
    for( char & c: l ) if( c == ',' || c == ';' ) c = ' ';
    std::istringstream in( l );
    std::string w;
    while( in >> w ) if( ShotByName( w ) == shot ) return true;
    return false;
}

// speed / rubber / brake gauge of the watched player
static void DrawGauge()
{
    if( !sg_editing && sg_active && ShotListed( sg_bcGaugeHide, sg_shot ) ) return;
    Entry * t = Find( sg_target );
    if( !sg_active )
    {
        // not directing: the local camera's cycle
        ePlayer * lp = ePlayer::PlayerConfig( 0 );
        eCamera * cam = lp ? static_cast< eCamera * >( lp->cam ) : 0;
        gCycle * c = cam ? dynamic_cast< gCycle * >( cam->Center() ) : 0;
        t = 0;
        for( Entry & e: sg_world ) if( c && e.c == c ) t = &e;
    }
    if( sg_editing && !t && !sg_world.empty() ) t = &sg_world[ 0 ];
    float speed = 0, rubber = 0, brake = 1, maxSpeed = 30;
    std::string name = "PLAYER";
    Col tc = C_ACCENT;
    bool alive = false;
    if( t && t->c )
    {
        speed = t->c->Speed();
        rubber = sg_rubberCycle > 0 ? Clamp( float( t->c->GetRubber() / sg_rubberCycle ), 0, 1 ) : 0;
        brake = Clamp( float( t->c->GetBrakingReservoir() ), 0, 1 );
        maxSpeed = std::max( 1.0f, float( gCycleMovement::MaximalSpeed() ) );
        name = Upper( PName( t->p ) );
        tc = Lift( sg_teamGame && t->team ? TeamCol( t->team ) : t->col );
        alive = t->alive;
    }
    else if( !sg_editing ) return;
    else { speed = 22; rubber = .4f; brake = .7f; }
    static float shownMax = 30;
    shownMax = std::max( maxSpeed, std::max( shownMax * .999f, speed * 1.08f ) );

    bool dSpeed = sg_bcGaugeSpeed, dRubber = sg_bcGaugeRubber, dBrake = sg_bcGaugeBrake, dName = sg_bcGaugeName;
    if( !dSpeed && !dRubber && !dBrake && !dName ) return;
    int bars = ( dRubber ? 1 : 0 ) + ( dBrake ? 1 : 0 );

    float s = sg_ui;
    float ax, ay;
    DefaultAnchor( W_GAUGE, ax, ay );
    float dialW = dSpeed ? 124 * s : 18 * s;
    float colW = ( bars || dName ) ? 238 * s : 0;
    float w = dialW + colW + ( ( bars || dName ) ? 18 * s : 0 );
    float h = std::max( dSpeed ? 104 * s : 0.0f, 12 * s + ( dName ? 26 * s : 0 ) + bars * 32 * s + 8 * s );
    float x = ax - w * .5f, y = ay - h;
    C_PANEL2.Set();
    Rect( x, y, w, h );
    tc.Set();
    Rect( x, y, w, 3 * s );

    // dial
    if( dSpeed )
    {
        float cx = x + 62 * s, cy = y + h * .5f + 4 * s, r1 = 42 * s, r0 = 34 * s;
        float a0 = 1.25f * M_PI, a1 = -.25f * M_PI;    // 270 degree sweep, clockwise
        C_DIM.A( .22f ).Set();
        Arc( cx, cy, r0, r1, a0, a1, 48 );
        float f = Clamp( speed / shownMax, 0, 1 );
        ( alive || sg_editing ? tc : C_DIM ).Set();
        Arc( cx, cy, r0, r1, a0, a0 + ( a1 - a0 ) * f, std::max( 2, int( 48 * f ) ) );
        Text( std::to_string( int( speed + .5f ) ), 27 * s, cx, cy - 17 * s, C_TEXT, 1 );
        Text( "SPEED", 10 * s, cx, cy + 13 * s, C_DIM, 1 );
    }
    if( !bars && !dName ) return;

    // name and bars
    float bx = x + dialW, bw = colW;
    float by = y + 10 * s;
    if( dName )
    {
        Text( name, 16 * s, bx, by, alive || sg_editing ? tc : C_DIM, 0, bw - 80 * s );
        if( t && !alive && !sg_editing ) Text( "DEREZZED", 11 * s, bx + bw, by + 3 * s, C_RED, 2 );
        by += 26 * s;
    }
    else by += 4 * s;
    float bh = 10 * s;
    // rubber: how much of it is used up
    if( dRubber )
    {
        Text( "RUBBER", 11 * s, bx, by, C_DIM );
        Text( std::to_string( int( rubber * 100 + .5f ) ) + "%", 11 * s, bx + bw, by, C_TEXT, 2 );
        C_DIM.A( .25f ).Set();
        Rect( bx, by + 15 * s, bw, bh );
        Col rc = rubber > .75f ? C_RED : ( rubber > .45f ? Col( 1, .7f, .2f ) : Col( .35f, 1, .55f ) );
        rc.Set();
        if( rubber > 0 ) Rect( bx, by + 15 * s, bw * rubber, bh );
        by += 32 * s;
    }
    // brake reservoir
    if( dBrake )
    {
        Text( "BRAKE", 11 * s, bx, by, C_DIM );
        Text( std::to_string( int( brake * 100 + .5f ) ) + "%", 11 * s, bx + bw, by, C_TEXT, 2 );
        C_DIM.A( .25f ).Set();
        Rect( bx, by + 15 * s, bw, bh * .7f );
        C_ACCENT.Set();
        if( brake > 0 ) Rect( bx, by + 15 * s, bw * brake, bh * .7f );
    }
}

// ---------------------------------------------------------------------------
// layout editor
// ---------------------------------------------------------------------------

static bool WidgetVisible( int w )
{
    switch( w )
    {
    case W_SCOREBUG: return sg_bcScoreBug;
    case W_FORTRESS: return sg_bcFortress;
    case W_KILLFEED: return sg_bcKillFeed;
    case W_LOWER:    return sg_bcLowerThird != 0;
    case W_ROSTER:   return sg_bcRoster;
    case W_BANNER:   return sg_bcBanner;
    case W_GAUGE:    return sg_bcGauge;
    case W_PIP:      return sg_bcPip != 0;
    default: return false;
    }
}

static void SetWidgetVisible( int w, bool v )
{
    switch( w )
    {
    case W_SCOREBUG: sg_bcScoreBug = v; break;
    case W_FORTRESS: sg_bcFortress = v; break;
    case W_KILLFEED: sg_bcKillFeed = v; break;
    case W_LOWER:    sg_bcLowerThird = v ? ( sg_bcLowerThird ? sg_bcLowerThird : 1 ) : 0; break;
    case W_ROSTER:   sg_bcRoster = v; break;
    case W_BANNER:   sg_bcBanner = v; break;
    case W_GAUGE:    sg_bcGauge = v; break;
    case W_PIP:      sg_bcPip = v ? ( sg_bcPip ? sg_bcPip : 1 ) : 0; break;
    default: break;
    }
}

static int  sg_editSel = 0;
static bool sg_editDrag = false;
static float sg_editGrabX = 0, sg_editGrabY = 0;
static tString sg_editSavedLayout[ W_COUNT ];
static bool sg_editSavedVis[ W_COUNT ];
static int sg_editSavedLower = 1, sg_editSavedPip = 0;
static bool sg_editPending = false;
static bool sg_editSavedRelative = false;
static int  sg_editSavedCursor = 1;

static void EditorFreeMouse()
{
    SDL_SetRelativeMouseMode( SDL_FALSE );
    SDL_SetCursor( SDL_GetDefaultCursor() );
    SDL_ShowCursor( SDL_ENABLE );
}

static void StartEditor()
{
    if( sg_editing ) return;
    sg_editing = true;
    sg_editDrag = false;
    for( int w = 0; w < W_COUNT; ++w ) { sg_editSavedLayout[ w ] = sg_bcLayout[ w ]; sg_editSavedVis[ w ] = WidgetVisible( w ); }
    sg_editSavedLower = sg_bcLowerThird;
    sg_editSavedPip = sg_bcPip;
    sg_editSavedRelative = SDL_GetRelativeMouseMode() == SDL_TRUE;
    sg_editSavedCursor = SDL_ShowCursor( SDL_QUERY );
    EditorFreeMouse();
}

static void EndEditor( bool keep )
{
    if( !sg_editing ) return;
    sg_editing = false;
    sg_editDrag = false;
    if( !keep )
    {
        for( int w = 0; w < W_COUNT; ++w ) sg_bcLayout[ w ] = sg_editSavedLayout[ w ];
        sg_bcScoreBug = sg_editSavedVis[ W_SCOREBUG ];
        sg_bcFortress = sg_editSavedVis[ W_FORTRESS ];
        sg_bcKillFeed = sg_editSavedVis[ W_KILLFEED ];
        sg_bcRoster = sg_editSavedVis[ W_ROSTER ];
        sg_bcBanner = sg_editSavedVis[ W_BANNER ];
        sg_bcGauge = sg_editSavedVis[ W_GAUGE ];
        sg_bcLowerThird = sg_editSavedLower;
        sg_bcPip = sg_editSavedPip;
    }
    if( !gmv::IsOpen( gmv::VIEW_MULTI ) && !gmv::IsOpen( gmv::VIEW_TEAM ) )
    {
        SDL_SetRelativeMouseMode( sg_editSavedRelative ? SDL_TRUE : SDL_FALSE );
        SDL_ShowCursor( sg_editSavedCursor );
    }
    if( keep ) st_SaveConfig();
}

static void WidgetAnchorNow( int w, float & ux, float & uy, float & k )
{
    float x, y;
    if( Placement( w, x, y, k ) ) { ux = x * sr_screenWidth; uy = y * sr_screenHeight; }
    else { DefaultAnchor( w, ux, uy ); k = 1; }
}

static void MoveWidget( int w, float ux, float uy )
{
    float ox, oy, k;
    WidgetAnchorNow( w, ox, oy, k );
    SetPlacement( w, ux / sr_screenWidth, uy / sr_screenHeight, k );
}

static void ScaleWidget( int w, float f )
{
    float ux, uy, k;
    WidgetAnchorNow( w, ux, uy, k );
    SetPlacement( w, ux / sr_screenWidth, uy / sr_screenHeight, k * f );
}

static void MouseToPixels( int x, int y, float & px, float & py )
{
    int ww = sr_screenWidth, wh = sr_screenHeight;
    if( sr_screen ) SDL_GetWindowSize( sr_screen, &ww, &wh );
    px = ww > 0 ? x * float( sr_screenWidth ) / ww : x;
    py = wh > 0 ? y * float( sr_screenHeight ) / wh : y;
}

static int WidgetAt( float px, float py )
{
    // the selected one wins, then the smallest box
    int best = -1;
    float area = 1e18f;
    for( int w = 0; w < W_COUNT; ++w )
    {
        if( !sg_widgetDrawn[ w ] ) continue;
        float const * b = sg_widgetBox[ w ];
        if( px < b[ 0 ] - 6 || px > b[ 2 ] + 6 || py < b[ 1 ] - 6 || py > b[ 3 ] + 6 ) continue;
        if( w == sg_editSel ) return w;
        float a = ( b[ 2 ] - b[ 0 ] ) * ( b[ 3 ] - b[ 1 ] );
        if( a < area ) { area = a; best = w; }
    }
    return best;
}

static bool EditorFilter( SDL_Event * e )
{
    if( !sg_editing || !sr_screen ) return false;
    Uint32 mainID = SDL_GetWindowID( sr_screen );
    switch( e->type )
    {
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
    {
        if( e->button.windowID != mainID ) return false;
        float px, py;
        MouseToPixels( e->button.x, e->button.y, px, py );
        if( e->type == SDL_MOUSEBUTTONUP ) { if( e->button.button == SDL_BUTTON_LEFT ) sg_editDrag = false; return true; }
        int w = WidgetAt( px, py );
        if( e->button.button == SDL_BUTTON_LEFT && w >= 0 )
        {
            sg_editSel = w;
            float ux, uy, k;
            WidgetAnchorNow( w, ux, uy, k );
            sg_editGrabX = ux - px; sg_editGrabY = uy - py;
            sg_editDrag = true;
        }
        else if( e->button.button == SDL_BUTTON_RIGHT && w >= 0 )
        {
            sg_editSel = w;
            SetWidgetVisible( w, !WidgetVisible( w ) );
        }
        return true;
    }
    case SDL_MOUSEMOTION:
        if( e->motion.windowID != mainID ) return false;
        if( sg_editDrag )
        {
            float px, py;
            MouseToPixels( e->motion.x, e->motion.y, px, py );
            MoveWidget( sg_editSel, px + sg_editGrabX, py + sg_editGrabY );
        }
        return true;
    case SDL_MOUSEWHEEL:
        if( e->wheel.windowID != mainID ) return false;
        if( e->wheel.y != 0 ) ScaleWidget( sg_editSel, e->wheel.y > 0 ? 1.08f : 1 / 1.08f );
        return true;
    case SDL_KEYDOWN:
    case SDL_KEYUP:
    {
        bool down = e->type == SDL_KEYDOWN;
        SDL_Keycode k = e->key.keysym.sym;
        float step = ( e->key.keysym.mod & KMOD_SHIFT ) ? 10.0f : 1.0f;
        float ux, uy, kk;
        WidgetAnchorNow( sg_editSel, ux, uy, kk );
        switch( k )
        {
        case SDLK_RETURN: case SDLK_KP_ENTER: if( down ) EndEditor( true ); return true;
        case SDLK_ESCAPE:
            if( e->key.keysym.mod & KMOD_SHIFT ) return false;
            if( down ) EndEditor( false );
            return true;
        case SDLK_TAB: if( down ) sg_editSel = ( sg_editSel + ( ( e->key.keysym.mod & KMOD_SHIFT ) ? W_COUNT - 1 : 1 ) ) % W_COUNT; return true;
        case SDLK_LEFT:  if( down ) MoveWidget( sg_editSel, ux - step, uy ); return true;
        case SDLK_RIGHT: if( down ) MoveWidget( sg_editSel, ux + step, uy ); return true;
        case SDLK_UP:    if( down ) MoveWidget( sg_editSel, ux, uy - step ); return true;
        case SDLK_DOWN:  if( down ) MoveWidget( sg_editSel, ux, uy + step ); return true;
        case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_PLUS: case SDLK_RIGHTBRACKET:
            if( down ) ScaleWidget( sg_editSel, 1.05f ); return true;
        case SDLK_MINUS: case SDLK_KP_MINUS: case SDLK_LEFTBRACKET:
            if( down ) ScaleWidget( sg_editSel, 1 / 1.05f ); return true;
        case SDLK_h: case SDLK_v: if( down ) SetWidgetVisible( sg_editSel, !WidgetVisible( sg_editSel ) ); return true;
        case SDLK_r: if( down ) sg_bcLayout[ sg_editSel ] = ""; return true;
        default:
            return true;   // nothing else reaches the game while editing
        }
    }
    default:
        return false;
    }
}

static void DrawEditor()
{
    if( !sg_editing ) return;
    float s = sg_ui;
    for( int w = 0; w < W_COUNT; ++w )
    {
        if( !sg_widgetDrawn[ w ] ) continue;
        float const * b = sg_widgetBox[ w ];
        bool sel = w == sg_editSel, vis = WidgetVisible( w );
        ( sel ? C_ACCENT : Col( 1, 1, 1, .45f ) ).Set();
        Frame( b[ 0 ] - 4, b[ 1 ] - 4, b[ 2 ] - b[ 0 ] + 8, b[ 3 ] - b[ 1 ] + 8, sel ? 2.0f : 1.0f );
        std::string label = sg_widgetNames[ w ];
        if( !vis ) label += "  (HIDDEN)";
        float lw = TextW( label, 12 * s ) + 12 * s;
        float ly = b[ 1 ] - 4 - 20 * s;
        if( ly < 0 ) ly = b[ 3 ] + 6;
        ( sel ? Col( .05f, .3f, .38f, .95f ) : Col( 0, 0, 0, .75f ) ).Set();
        Rect( b[ 0 ] - 4, ly, lw, 18 * s );
        Text( label, 12 * s, b[ 0 ] + 2 * s, ly + 3 * s, vis ? C_TEXT : C_RED );
    }
    // instructions
    static char const * const lines[] = {
        "LAYOUT EDITOR",
        "Drag a widget with the left mouse button.  Mouse wheel or + / -  resizes the selected one.",
        "Right click or H  shows / hides it.   Tab  selects the next one.   Arrows  nudge (Shift = 10 px).",
        "R  puts it back in its default place.   Enter  saves and closes.   Esc  cancels.",
    };
    float px = 15 * s, row = 22 * s;
    float wmax = 0;
    for( char const * l: lines ) wmax = std::max( wmax, TextW( l, px ) );
    float w = wmax + 40 * s, h = 4 * row + 24 * s;
    float x = sr_screenWidth * .5f - w * .5f, y = sr_screenHeight * .5f - h * .5f;
    Col( .02f, .025f, .035f, .9f ).Set();
    Rect( x, y, w, h );
    C_ACCENT.Set();
    Rect( x, y, w, 3 * s );
    for( int i = 0; i < 4; ++i ) Text( lines[ i ], px, x + 20 * s, y + 12 * s + i * row, i == 0 ? C_ACCENT : C_TEXT );
    std::string selText = std::string( "SELECTED: " ) + sg_widgetNames[ sg_editSel ];
    Text( selText, 13 * s, x + w - 20 * s, y + 12 * s, C_DIM, 2 );
}

// placeholder for a widget that has nothing to show right now (editor only)
static void DrawPlaceholder( int w )
{
    float s = sg_ui;
    static float const size[ W_COUNT ][ 2 ] = { { 750, 46 }, { 480, 38 }, { 300, 30 }, { 420, 74 }, { 250, 180 }, { 520, 70 }, { 380, 104 }, { 0, 0 } };
    float ax, ay;
    DefaultAnchor( w, ax, ay );
    float bw = size[ w ][ 0 ] * s, bh = size[ w ][ 1 ] * s;
    float x = ax, y = ay;
    if( w == W_SCOREBUG || w == W_FORTRESS || w == W_BANNER || w == W_GAUGE ) x -= bw * .5f;
    if( w == W_KILLFEED ) x -= bw;
    if( w == W_GAUGE ) y -= bh;
    Col( .3f, .35f, .45f, .35f ).Set();
    Rect( x, y, bw, bh );
    Text( sg_widgetNames[ w ], 13 * s, x + bw * .5f, y + bh * .5f - 7 * s, C_TEXT, 1 );
}

static void DrawWidget( int w, void ( *draw )() )
{
    bool vis = WidgetVisible( w );
    if( !vis && !sg_editing ) { sg_widgetDrawn[ w ] = false; return; }
    BeginWidget( w );
    draw();
    if( sg_editing && sg_bb[ 2 ] < sg_bb[ 0 ] ) DrawPlaceholder( w );
    EndWidget( w );
}

void sg_BroadcastRender()
{
    if( !sr_glOut || sr_screenWidth <= 0 || sr_screenHeight <= 0 ) return;
    Begin2D();
    bool menu = uMenu::MenuActive();
    if( sg_editPending && !menu ) { sg_editPending = false; StartEditor(); }
    if( menu && sg_editing ) EndEditor( true );

    if( ( sg_bcGraphics || sg_editing ) && !menu )
    {
        DrawWidget( W_SCOREBUG, &DrawScoreBug );
        if( sg_fortress || sg_editing ) DrawWidget( W_FORTRESS, &DrawFortress ); else sg_widgetDrawn[ W_FORTRESS ] = false;
        DrawWidget( W_KILLFEED, &DrawKillFeed );
        DrawWidget( W_ROSTER, &DrawRoster );
        DrawWidget( W_GAUGE, &DrawGauge );
        DrawWidget( W_LOWER, &DrawLowerThird );
        DrawWidget( W_BANNER, &DrawBanner );
    }
    if( !( sg_bcPip && sg_pipCam ) && !sg_editing ) sg_widgetDrawn[ W_PIP ] = false;
    if( sg_editing && !( sg_bcPip && sg_pipCam ) )
    {
        // show where the picture-in-picture goes
        float r[ 4 ], px, py, k;
        PipDefaultRect( r );
        if( Placement( W_PIP, px, py, k ) ) { r[ 0 ] = px * sr_screenWidth; r[ 1 ] = py * sr_screenHeight; r[ 2 ] *= k; r[ 3 ] *= k; }
        Col( .3f, .35f, .45f, .35f ).Set();
        Rect( r[ 0 ], r[ 1 ], r[ 2 ], r[ 3 ] );
        Text( sg_widgetNames[ W_PIP ], 13 * sg_ui, r[ 0 ] + r[ 2 ] * .5f, r[ 1 ] + r[ 3 ] * .5f - 7 * sg_ui, C_TEXT, 1 );
        sg_widgetBox[ W_PIP ][ 0 ] = r[ 0 ]; sg_widgetBox[ W_PIP ][ 1 ] = r[ 1 ];
        sg_widgetBox[ W_PIP ][ 2 ] = r[ 0 ] + r[ 2 ]; sg_widgetBox[ W_PIP ][ 3 ] = r[ 1 ] + r[ 3 ];
        sg_widgetDrawn[ W_PIP ] = true;
    }
    if( sg_bcSafeArea || sg_editing ) DrawSafeArea();
    if( !menu )
    {
        DrawEditor();
        if( !sg_editing )
        {
            DrawOperator();
            DrawHelp();
        }
    }
    sr_ResetRenderState( true );
}

// ===========================================================================
// between rounds: a holding graphic instead of a black screen
// ===========================================================================

static rFileTexture * sg_interTex = 0;
static tString sg_interTexName;
static float sg_interTexAspect = 0;   // width / height, 0 = no picture

static void LoadIntermissionImage()
{
    if( sg_interTexName == sg_bcIntermissionImage ) return;
    sg_interTexName = sg_bcIntermissionImage;
    if( sg_interTex ) { sg_interTex->Unload(); delete sg_interTex; sg_interTex = 0; }
    sg_interTexAspect = 0;
    if( sg_interTexName.Len() <= 1 ) return;
    tPath const * paths[] = { &tDirectories::Data(), &tDirectories::Config(), &tDirectories::Var() };
    for( tPath const * path: paths )
    {
        if( path->GetReadPath( sg_interTexName ).Len() <= 1 ) continue;
        rSurface surface( sg_interTexName, path );
        SDL_Surface * s = surface.GetSurface();
        if( !s || s->h <= 0 ) continue;
        sg_interTexAspect = float( s->w ) / s->h;
        sg_interTex = new rFileTexture( rTextureGroups::TEX_FONT, sg_interTexName, 0, 0, true, path );
        return;
    }
    con << "Broadcast: could not load the intermission picture \"" << sg_interTexName << "\".\n";
}

static void DrawImage( float x, float y, float w, float h )
{
    if( !sg_interTex ) return;
    glEnable( GL_TEXTURE_2D );
    sg_interTex->Select();
    glColor4f( 1, 1, 1, 1 );
    BeginQuads();
    glTexCoord2f( 0, 0 ); V( x, y );
    glTexCoord2f( 1, 0 ); V( x + w, y );
    glTexCoord2f( 1, 1 ); V( x + w, y + h );
    glTexCoord2f( 0, 1 ); V( x, y + h );
    RenderEnd();
    glDisable( GL_TEXTURE_2D );
}

// one team's (or everybody's) standings box
static void DrawStandingsBox( std::string const & name, Col tc, int score, bool showScore,
                              std::vector< ePlayerNetID * > players, float x, float y, float w, int maxRows, float s )
{
    std::sort( players.begin(), players.end(), []( ePlayerNetID * a, ePlayerNetID * b ){ return a->Score() > b->Score(); } );
    float head = 64 * s, row = 40 * s;
    int rows = std::min( int( players.size() ), maxRows );
    C_PANEL.Set();
    Rect( x, y, w, head + rows * row + 12 * s );
    tc.Set();
    Rect( x, y, 8 * s, head + rows * row + 12 * s );
    Rect( x, y + head - 4 * s, w, 4 * s );
    Text( name, 32 * s, x + 26 * s, y + 15 * s, Lift( tc ), 0, w - ( showScore ? 140 : 40 ) * s );
    if( showScore ) Text( std::to_string( score ), 38 * s, x + w - 22 * s, y + 12 * s, C_TEXT, 2 );
    for( int i = 0; i < rows; ++i )
    {
        ePlayerNetID * p = players[ i ];
        float ry = y + head + 6 * s + i * row;
        if( i % 2 ) { Col( 1, 1, 1, .04f ).Set(); Rect( x + 8 * s, ry, w - 8 * s, row ); }
        Lift( PlayerCol( p ) ).Set();
        Rect( x + 26 * s, ry + 12 * s, 14 * s, 14 * s );
        Text( PName( p ), 24 * s, x + 54 * s, ry + 8 * s, C_TEXT, 0, w - 170 * s );
        Text( std::to_string( p->Score() ), 24 * s, x + w - 22 * s, ry + 8 * s, C_DIM, 2 );
    }
}

bool sg_BroadcastIntermission()
{
    if( !sg_bcIntermission || !sr_glOut || sr_screenWidth <= 0 || sr_screenHeight <= 0 ) return false;
    ePlayer * lp = ePlayer::PlayerConfig( 0 );
    if( !lp ) return false;
    bool spectator = lp->netPlayer && lp->netPlayer->IsSpectating();
    double now = Now();
    if( !spectator && now - sg_lastActiveTime > 60 ) return false;

    gmv::Update();   // the presenter windows keep their focus handling
    sg_ui = std::max( .5f, sr_screenHeight / 1080.0f );
    float s = sg_ui;
    float W = float( sr_screenWidth ), H = float( sr_screenHeight );
    sg_xf = Xf();

    glViewport( 0, 0, sr_screenWidth, sr_screenHeight );
    Begin2D();

    // background: deep gradient and a slowly drifting grid
    BeginQuads();
    glColor4f( .015f, .02f, .035f, 1 ); V( 0, 0 ); V( W, 0 );
    glColor4f( .03f, .05f, .08f, 1 ); V( W, H ); V( 0, H );
    RenderEnd();
    float cell = 80 * s;
    float off = std::fmod( float( now ) * 12 * s, cell );
    Col( C_ACCENT.r, C_ACCENT.g, C_ACCENT.b, .07f ).Set();
    for( float gx = -cell + off; gx < W + cell; gx += cell ) Line( gx, 0, gx, H );
    for( float gy = -cell + off * .5f; gy < H + cell; gy += cell ) Line( 0, gy, W, gy );
    // glow bands
    RectGradH( 0, 0, W * .5f, H, Col( 0, 0, 0, .35f ), Col( 0, 0, 0, 0 ) );
    RectGradH( W * .5f, 0, W * .5f, H, Col( 0, 0, 0, 0 ), Col( 0, 0, 0, .35f ) );
    C_ACCENT.Set();
    Rect( 0, 0, W, 5 * s );
    Rect( 0, H - 5 * s, W, 5 * s );

    float y = 70 * s;
    // picture
    LoadIntermissionImage();
    if( sg_interTex && sg_interTexAspect > 0 )
    {
        float ih = 200 * s, iw = ih * sg_interTexAspect;
        if( iw > W * .6f ) { iw = W * .6f; ih = iw / sg_interTexAspect; }
        DrawImage( ( W - iw ) * .5f, y, iw, ih );
        y += ih + 30 * s;
    }

    // title
    std::string title( sg_bcIntermissionTitle.c_str() );
    if( title.empty() ) title = sg_bcTitle.c_str();
    if( title.empty() ) title = "ARMAGETRON BROADCAST";
    Text( Upper( title ), 64 * s, W * .5f, y, C_TEXT, 1, W - 80 * s );
    y += 84 * s;

    // "next round" with a pulsing light
    std::string next = "NEXT ROUND STARTING";
    float pulse = .5f + .5f * std::sin( float( now ) * 4 );
    float nw = TextW( next, 26 * s );
    C_RED.A( .4f + .6f * pulse ).Set();
    Rect( W * .5f - nw * .5f - 30 * s, y + 8 * s, 14 * s, 14 * s );
    Text( next, 26 * s, W * .5f + 0 * s, y, C_ACCENT, 1 );
    y += 60 * s;

    // last round's result and fortress captures
    int start = -1;
    for( int i = int( sg_events.size() ) - 1; i >= 0; --i ) if( sg_events[ i ].type == "round_start" ) { start = i; break; }
    std::vector< Event const * > lines;
    Event const * result = 0;
    int kills = 0;
    for( int i = start + 1; i < int( sg_events.size() ); ++i )
    {
        Event const & e = sg_events[ i ];
        if( e.type == "round_end" ) result = &e;
        else if( e.type == "fortress_taken" ) lines.push_back( &e );
        else if( e.type == "kill" ) ++kills;
    }
    if( result || !lines.empty() )
    {
        std::string big = result ? result->text : lines.back()->text;
        Col bc = sg_bannerCol;
        float bw = std::min( W - 120 * s, TextW( big, 46 * s ) + 120 * s );
        C_PANEL2.Set();
        Rect( ( W - bw ) * .5f, y, bw, 76 * s );
        Lift( bc ).Set();
        Rect( ( W - bw ) * .5f, y + 72 * s, bw, 4 * s );
        Text( "LAST ROUND", 16 * s, ( W - bw ) * .5f + 14 * s, y + 6 * s, C_DIM );
        Text( big, 46 * s, W * .5f, y + 18 * s, Lift( bc ), 1, bw - 40 * s );
        y += 90 * s;
        std::string sub;
        for( Event const * e: lines ) if( e->text != big ) sub += ( sub.empty() ? "" : "     " ) + e->text;
        if( kills > 0 ) sub += ( sub.empty() ? "" : "     " ) + std::to_string( kills ) + ( kills == 1 ? " KILL" : " KILLS" );
        if( !sub.empty() ) { Text( Upper( sub ), 20 * s, W * .5f, y, C_DIM, 1, W - 120 * s ); y += 40 * s; }
    }
    y += 16 * s;

    // standings
    float bottom = H - ( sg_bcIntermissionText.Len() > 1 ? 120 : 50 ) * s;
    if( sg_bcIntermissionStandings && y < bottom - 120 * s )
    {
        std::vector< eTeam * > teams;
        for( int i = 0; i < eTeam::teams.Len(); ++i ) if( eTeam::teams( i )->NumPlayers() > 0 ) teams.push_back( eTeam::teams( i ) );
        bool teamGame = false;
        for( eTeam * t: teams ) if( t->NumPlayers() > 1 ) teamGame = true;
        int maxRows = std::max( 1, int( ( bottom - y - 76 * s ) / ( 40 * s ) ) );
        if( teamGame )
        {
            std::sort( teams.begin(), teams.end(), []( eTeam * a, eTeam * b ){ return a->Score() > b->Score(); } );
            int n = std::min( int( teams.size() ), 4 );
            float gap = 30 * s;
            float bw = std::min( 560 * s, ( W - 120 * s - gap * ( n - 1 ) ) / n );
            float x = ( W - ( bw * n + gap * ( n - 1 ) ) ) * .5f;
            for( int i = 0; i < n; ++i )
            {
                eTeam * t = teams[ i ];
                std::vector< ePlayerNetID * > pl;
                for( int k = 0; k < t->NumPlayers(); ++k ) if( t->Player( k ) ) pl.push_back( t->Player( k ) );
                DrawStandingsBox( Upper( TeamName( t ) ), TeamCol( t ), t->Score(), true, pl, x + i * ( bw + gap ), y, bw, maxRows, s );
            }
        }
        else
        {
            std::vector< ePlayerNetID * > pl;
            for( int i = 0; i < se_PlayerNetIDs.Len(); ++i ) if( !se_PlayerNetIDs( i )->IsSpectating() && se_PlayerNetIDs( i )->CurrentTeam() ) pl.push_back( se_PlayerNetIDs( i ) );
            if( !pl.empty() )
            {
                float bw = std::min( 700 * s, W - 120 * s );
                DrawStandingsBox( "STANDINGS", C_ACCENT, 0, false, pl, ( W - bw ) * .5f, y, bw, std::min( maxRows, 12 ), s );
            }
        }
    }

    // custom line
    if( sg_bcIntermissionText.Len() > 1 )
    {
        std::string txt( sg_bcIntermissionText.c_str() );
        float tw = std::min( W - 80 * s, TextW( txt, 30 * s ) + 80 * s );
        C_PANEL.Set();
        Rect( ( W - tw ) * .5f, H - 110 * s, tw, 60 * s );
        Text( txt, 30 * s, W * .5f, H - 96 * s, C_TEXT, 1, tw - 40 * s );
    }

    // operator notes (never on the program feed if the operator HUD is hidden)
    if( sg_bcOperator && now - sg_opMessageTime < 2.5 && !sg_opMessage.empty() )
        Text( sg_opMessage, 18 * s, 20 * s, H - 36 * s, C_ACCENT.A( .8f ) );

    sr_ResetRenderState( true );
    return true;
}

bool sg_BroadcastHideGameHud()
{
    return sg_bcClean;
}

bool sg_BroadcastShowNames()
{
    return sg_bcNames;
}

bool sg_BroadcastNamesAlways()
{
    return sg_bcNames && sg_bcNamesAlways;
}

// ===========================================================================
// input
// ===========================================================================

bool sg_BroadcastFilter( SDL_Event * e )
{
    // modifiers as they were when the key went down (actions run later, maybe after Shift is released)
    if( e->type == SDL_KEYDOWN ) sg_keyMod = e->key.keysym.mod;
    if( EditorFilter( e ) ) return true;

    // presenter windows: focus juggling, close buttons, clicks take a tile / a player
    if( gmv::IsOpen( gmv::VIEW_MULTI ) || gmv::IsOpen( gmv::VIEW_TEAM ) )
    {
        int closeReq = -1;
        bool used = gmv::Filter( e, closeReq );
        if( closeReq == gmv::VIEW_MULTI ) { sg_bcMultiview = false; Flash( "MULTIVIEW OFF" ); }
        if( closeReq == gmv::VIEW_TEAM ) { sg_bcTeamView = false; Flash( "TEAM VIEW OFF" ); }
        Uint32 id = 0;
        switch( e->type )
        {
        case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: id = e->button.windowID; break;
        case SDL_MOUSEMOTION: id = e->motion.windowID; break;
        case SDL_MOUSEWHEEL: id = e->wheel.windowID; break;
        default: break;
        }
        int view = id ? gmv::ViewOfWindow( id ) : -1;
        if( view >= 0 )
        {
            float cx, cy;
            if( e->type == SDL_MOUSEBUTTONDOWN && e->button.button == SDL_BUTTON_LEFT && gmv::WindowToCanvas( view, e->button.x, e->button.y, cx, cy ) )
            {
                if( view == gmv::VIEW_MULTI && sg_mvTw > 0 )
                {
                    int col = Clamp( int( cx / sg_mvTw ), 0, 2 ), row = Clamp( int( cy / sg_mvTh ), 0, 2 );
                    if( SDL_GetModState() & KMOD_CTRL ) PipTile( row * 3 + col );
                    else TakeTile( row * 3 + col );
                }
                if( view == gmv::VIEW_TEAM ) TeamViewClick( cx, cy );
            }
            if( e->type == SDL_MOUSEBUTTONDOWN && e->button.button == SDL_BUTTON_RIGHT && view == gmv::VIEW_TEAM ) TvNextTeam( -1 );
            return true;
        }
        if( used ) return true;
    }

    if( !sg_active || sg_shot != S_FREE || uMenu::MenuActive() ) { sg_mouseLook = false; return false; }
    switch( e->type )
    {
    case SDL_MOUSEBUTTONDOWN:
        if( e->button.button == SDL_BUTTON_RIGHT ) { sg_mouseLook = true; return true; }
        return false;
    case SDL_MOUSEBUTTONUP:
        if( e->button.button == SDL_BUTTON_RIGHT ) { sg_mouseLook = false; return true; }
        return false;
    case SDL_MOUSEMOTION:
        if( !sg_mouseLook ) return false;
        sg_freeYaw -= e->motion.xrel * sg_bcMouseSens;
        sg_freePitch -= e->motion.yrel * sg_bcMouseSens;
        return true;
    case SDL_MOUSEWHEEL:
        sg_freeSpeedMul = Clamp( sg_freeSpeedMul * ( e->wheel.y > 0 ? 1.25f : .8f ), .1f, 20 );
        Flash( "FREE CAMERA SPEED x" + std::to_string( int( sg_freeSpeedMul * 100 + .5f ) / 100.0f ).substr( 0, 4 ) );
        return true;
    default:
        return false;
    }
}

// ---------------------------------------------------------------------------
// hotkeys
// ---------------------------------------------------------------------------

#define BC_ACTION( var, name, ... ) \
    static uActionGlobal var##Act( name ); \
    static bool var##Func( REAL x ){ if( x > 0 ) { __VA_ARGS__; } return true; } \
    static uActionGlobalFunc var##Bind( &var##Act, &var##Func );

static void Toggle( bool & b, char const * what )
{
    b = !b;
    Flash( std::string( what ) + ( b ? " ON" : " OFF" ) );
}

static void FollowSlot( int slot )
{
    for( Entry & e: sg_world ) if( e.slot == slot ) { SetTarget( e.p, true ); return; }
    Flash( "NO PLAYER IN SLOT " + std::to_string( slot ) );
}

// number row: follow a player slot, or take a multiview tile (Shift swaps the two).
// Ctrl + number puts that multiview tile in the PiP, Alt + number takes that team view player.
static void NumberKey( int n )
{
    int mod = KeyMod();
    if( ( mod & KMOD_CTRL ) && n <= 9 ) { PipTile( n - 1 ); return; }
    if( ( mod & KMOD_ALT ) && n <= 9 ) { TakeTv( n - 1 ); return; }
    bool tiles = sg_bcNumberKeys == 1 || ( sg_bcNumberKeys == 2 && gmv::IsOpen( gmv::VIEW_MULTI ) );
    if( mod & KMOD_SHIFT ) tiles = !tiles;
    if( tiles && n <= 9 ) TakeTile( n - 1 );
    else FollowSlot( n );
}

// shot keys: Shift + the shot's key puts that shot in the PiP instead of on air
static bool PipModifier()
{
    return sg_bcShiftPip && ( KeyMod() & KMOD_SHIFT );
}
static void ShotKey( int shot )
{
    if( PipModifier() ) { PipShot( shot ); return; }
    SetShot( shot, true );
}

static void ToggleTeamView()
{
    sg_bcTeamView = !sg_bcTeamView;
    Flash( sg_bcTeamView ? "TEAM VIEW ON (third monitor)" : "TEAM VIEW OFF" );
}

static void GaugeKey()
{
    if( KeyMod() & KMOD_SHIFT )
    {
        // all -> speed and rubber -> speed only -> all
        int state = sg_bcGaugeBrake ? 0 : ( sg_bcGaugeRubber ? 1 : 2 );
        state = ( state + 1 ) % 3;
        sg_bcGaugeSpeed = true;
        sg_bcGaugeRubber = state < 2;
        sg_bcGaugeBrake = state == 0;
        sg_bcGauge = true;
        Flash( state == 0 ? "GAUGE: SPEED, RUBBER AND BRAKE" : ( state == 1 ? "GAUGE: SPEED AND RUBBER" : "GAUGE: SPEED ONLY" ) );
        return;
    }
    Toggle( sg_bcGauge, "SPEED / RUBBER GAUGE" );
}

static void FortressShot()
{
    if( !sg_fortress ) { Flash( "NO FORTRESS IN THIS ARENA" ); SetShot( S_ACTION, true ); return; }
    if( sg_shot == S_FORTRESS ) { sg_main.zone = ( sg_main.zone + 1 ) % int( sg_zones.size() ); sg_pendingCut = true; }
    else sg_main.zone = MostThreatened();
    SetShot( S_FORTRESS, true );
    FZone * z = ZoneAt( sg_main.zone );
    if( z ) Flash( "SHOT FORTRESS  " + Upper( TeamName( z->team ) ) );
}

static void ToggleMultiview()
{
    sg_bcMultiview = !sg_bcMultiview;
    Flash( sg_bcMultiview ? "MULTIVIEW ON (second monitor)" : "MULTIVIEW OFF" );
}

void sg_BroadcastStartLayoutEditor()
{
    if( uMenu::MenuActive() )
    {
        sg_editPending = true;
        con << "The layout editor opens when you close the menu.\n";
    }
    else StartEditor();
}

BC_ACTION( bHelp, "BROADCAST_HELP", sg_help = !sg_help; Flash() )
BC_ACTION( bToggle, "BROADCAST_TOGGLE", Toggle( sg_bcCameras, "BROADCAST CAMERAS" ) )
BC_ACTION( bAuto, "BROADCAST_AUTO", Toggle( sg_bcAuto, "AUTO-DIRECTOR" ); sg_manualUntil = 0 )
BC_ACTION( bClean, "BROADCAST_CLEAN_FEED_TOGGLE", Toggle( sg_bcClean, "CLEAN FEED" ) )
BC_ACTION( bGfx, "BROADCAST_GRAPHICS_TOGGLE", Toggle( sg_bcGraphics, "BROADCAST GRAPHICS" ) )
BC_ACTION( bNames, "BROADCAST_NAMES_TOGGLE", Toggle( sg_bcNames, "NAME TAGS" ) )
BC_ACTION( bRoster, "BROADCAST_ROSTER_TOGGLE", Toggle( sg_bcRoster, "ROSTER" ) )
BC_ACTION( bSafe, "BROADCAST_SAFE_AREA_TOGGLE", Toggle( sg_bcSafeArea, "SAFE AREA GUIDES" ) )
BC_ACTION( bPipToggle, "BROADCAST_PIP_TOGGLE", PipToggle() )
BC_ACTION( bPip, "BROADCAST_PIP_NEXT", PipCycle( ( KeyMod() & KMOD_SHIFT ) ? -1 : 1 ) )
BC_ACTION( bPipPrev, "BROADCAST_PIP_PREV", PipCycle( -1 ) )
BC_ACTION( bPipSwap, "BROADCAST_PIP_SWAP", PipSwap() )
BC_ACTION( bPipSize, "BROADCAST_PIP_SIZE", PipSize() )
BC_ACTION( bPipCorner, "BROADCAST_PIP_CORNER", sg_bcPipCorner = ( sg_bcPipCorner + 1 ) % 4; Flash( "PIP CORNER " + std::to_string( sg_bcPipCorner + 1 ) ) )
BC_ACTION( bPipPlNext, "BROADCAST_PIP_PLAYER_NEXT", PipPlayer( 1 ) )
BC_ACTION( bPipPlPrev, "BROADCAST_PIP_PLAYER_PREV", PipPlayer( -1 ) )
BC_ACTION( pipChase, "BROADCAST_PIP_SHOT_CHASE", PipShot( S_CHASE ) )
BC_ACTION( pipHigh, "BROADCAST_PIP_SHOT_HIGH", PipShot( S_HIGH ) )
BC_ACTION( pipPov, "BROADCAST_PIP_SHOT_POV", PipShot( S_POV ) )
BC_ACTION( pipSide, "BROADCAST_PIP_SHOT_TRACKING", PipShot( S_SIDE ) )
BC_ACTION( pipOrbit, "BROADCAST_PIP_SHOT_ORBIT", PipShot( S_ORBIT ) )
BC_ACTION( pipDuel, "BROADCAST_PIP_SHOT_DUEL", PipShot( S_DUEL ) )
BC_ACTION( pipAction, "BROADCAST_PIP_SHOT_ACTION", PipShot( S_ACTION ) )
BC_ACTION( pipTact, "BROADCAST_PIP_SHOT_TACTICAL", PipShot( S_TACTICAL ) )
BC_ACTION( pipFixed, "BROADCAST_PIP_SHOT_FIXED", PipShot( S_FIXED ) )
BC_ACTION( pipFort, "BROADCAST_PIP_SHOT_FORTRESS", PipShot( S_FORTRESS ) )
BC_ACTION( pipT1, "BROADCAST_PIP_TILE_1", PipTile( 0 ) )
BC_ACTION( pipT2, "BROADCAST_PIP_TILE_2", PipTile( 1 ) )
BC_ACTION( pipT3, "BROADCAST_PIP_TILE_3", PipTile( 2 ) )
BC_ACTION( pipT4, "BROADCAST_PIP_TILE_4", PipTile( 3 ) )
BC_ACTION( pipT5, "BROADCAST_PIP_TILE_5", PipTile( 4 ) )
BC_ACTION( pipT6, "BROADCAST_PIP_TILE_6", PipTile( 5 ) )
BC_ACTION( pipT7, "BROADCAST_PIP_TILE_7", PipTile( 6 ) )
BC_ACTION( pipT8, "BROADCAST_PIP_TILE_8", PipTile( 7 ) )
BC_ACTION( pipT9, "BROADCAST_PIP_TILE_9", PipTile( 8 ) )
BC_ACTION( tvToggle, "BROADCAST_TEAMVIEW", ToggleTeamView() )
BC_ACTION( tvNext, "BROADCAST_TEAMVIEW_NEXT_TEAM", TvNextTeam( ( KeyMod() & KMOD_SHIFT ) ? -1 : 1 ) )
BC_ACTION( tv1, "BROADCAST_TEAMVIEW_TAKE_1", TakeTv( 0 ) )
BC_ACTION( tv2, "BROADCAST_TEAMVIEW_TAKE_2", TakeTv( 1 ) )
BC_ACTION( tv3, "BROADCAST_TEAMVIEW_TAKE_3", TakeTv( 2 ) )
BC_ACTION( tv4, "BROADCAST_TEAMVIEW_TAKE_4", TakeTv( 3 ) )
BC_ACTION( tv5, "BROADCAST_TEAMVIEW_TAKE_5", TakeTv( 4 ) )
BC_ACTION( tv6, "BROADCAST_TEAMVIEW_TAKE_6", TakeTv( 5 ) )
BC_ACTION( tv7, "BROADCAST_TEAMVIEW_TAKE_7", TakeTv( 6 ) )
BC_ACTION( tv8, "BROADCAST_TEAMVIEW_TAKE_8", TakeTv( 7 ) )
BC_ACTION( tv9, "BROADCAST_TEAMVIEW_TAKE_9", TakeTv( 8 ) )
BC_ACTION( gRubber, "BROADCAST_GAUGE_RUBBER_TOGGLE", Toggle( sg_bcGaugeRubber, "RUBBER METER" ) )
BC_ACTION( gBrake, "BROADCAST_GAUGE_BRAKE_TOGGLE", Toggle( sg_bcGaugeBrake, "BRAKE METER" ) )
BC_ACTION( gSpeed, "BROADCAST_GAUGE_SPEED_TOGGLE", Toggle( sg_bcGaugeSpeed, "SPEED DIAL" ) )
BC_ACTION( bCapCut, "BROADCAST_CAPTURE_CUT_TOGGLE", Toggle( sg_bcCaptureCut, "CUT TO THE ACTION AFTER A CAPTURE" ) )
BC_ACTION( bFortFollow, "BROADCAST_FORTRESS_FOLLOW_TOGGLE", Toggle( sg_bcFortressFollow, "FORTRESS CAM FOLLOWS THE ACTION" ); )
BC_ACTION( bMarker, "BROADCAST_MARKER", Marker() )
BC_ACTION( bOper, "BROADCAST_OPERATOR_HUD", sg_bcOperator = ( sg_bcOperator + 1 ) % 3; sg_opFlash = Now(); sg_opMessage = sg_bcOperator == 0 ? "OPERATOR HUD HIDDEN" : ( sg_bcOperator == 1 ? "OPERATOR HUD: SHOW BRIEFLY" : "OPERATOR HUD: ALWAYS" ); sg_opMessageTime = Now() )
BC_ACTION( bTrans, "BROADCAST_TRANSITION_TOGGLE", sg_bcTransition = !sg_bcTransition; Flash( sg_bcTransition ? "SHOT CHANGES GLIDE" : "SHOT CHANGES CUT" ) )
BC_ACTION( bLower, "BROADCAST_NAME_CARD", sg_lowerThirdStart = Now(); Flash() )

BC_ACTION( sChase, "BROADCAST_SHOT_CHASE", ShotKey( S_CHASE ) )
BC_ACTION( sHigh, "BROADCAST_SHOT_HIGH", ShotKey( S_HIGH ) )
BC_ACTION( sPov, "BROADCAST_SHOT_POV", ShotKey( S_POV ) )
BC_ACTION( sSide, "BROADCAST_SHOT_TRACKING", ShotKey( S_SIDE ) )
BC_ACTION( sOrbit, "BROADCAST_SHOT_ORBIT", ShotKey( S_ORBIT ) )
BC_ACTION( sDuel, "BROADCAST_SHOT_DUEL", ShotKey( S_DUEL ) )
BC_ACTION( sAction, "BROADCAST_SHOT_ACTION", ShotKey( S_ACTION ) )
BC_ACTION( sTact, "BROADCAST_SHOT_TACTICAL", ShotKey( S_TACTICAL ) )
BC_ACTION( sFree, "BROADCAST_SHOT_FREE", SetShot( S_FREE, true ) )
BC_ACTION( sFixed, "BROADCAST_SHOT_FIXED", if( PipModifier() ) { PipShot( S_FIXED ); return true; } if( sg_shot == S_FIXED ) { ++sg_fixedIndex; sg_pendingCut = true; } SetShot( S_FIXED, true ) )
BC_ACTION( sNext, "BROADCAST_SHOT_NEXT", {
    int n = ( sg_shot + 1 ) % S_COUNT;
    if( n == S_FIXED ) n = S_FREE;
    if( n == S_FORTRESS && !sg_fortress ) n = S_CHASE;
    if( n == S_FORTRESS ) FortressShot(); else SetShot( n, true ); } )
BC_ACTION( sFort, "BROADCAST_SHOT_FORTRESS", if( PipModifier() ) PipShot( S_FORTRESS ); else FortressShot() )
BC_ACTION( bMulti, "BROADCAST_MULTIVIEW", ToggleMultiview() )
BC_ACTION( bLayout, "BROADCAST_LAYOUT_EDITOR", sg_BroadcastStartLayoutEditor() )
BC_ACTION( bGauge, "BROADCAST_GAUGE_TOGGLE", GaugeKey() )
BC_ACTION( t1, "BROADCAST_TAKE_1", TakeTile( 0 ) )
BC_ACTION( t2, "BROADCAST_TAKE_2", TakeTile( 1 ) )
BC_ACTION( t3, "BROADCAST_TAKE_3", TakeTile( 2 ) )
BC_ACTION( t4, "BROADCAST_TAKE_4", TakeTile( 3 ) )
BC_ACTION( t5, "BROADCAST_TAKE_5", TakeTile( 4 ) )
BC_ACTION( t6, "BROADCAST_TAKE_6", TakeTile( 5 ) )
BC_ACTION( t7, "BROADCAST_TAKE_7", TakeTile( 6 ) )
BC_ACTION( t8, "BROADCAST_TAKE_8", TakeTile( 7 ) )
BC_ACTION( t9, "BROADCAST_TAKE_9", TakeTile( 8 ) )
BC_ACTION( sReset, "BROADCAST_CAMERA_RESET", sg_zoom[ sg_shot ] = sg_lift[ sg_shot ] = 1; sg_freeSpeedMul = 1; Flash( "CAMERA RESET" ) )

BC_ACTION( pNext, "BROADCAST_PLAYER_NEXT", if( PipModifier() && sg_bcPip ) { PipPlayer( 1 ); return true; } { ePlayerNetID * p = Step( 1 ); if( p ) SetTarget( p, true ); } )
BC_ACTION( pPrev, "BROADCAST_PLAYER_PREV", if( PipModifier() && sg_bcPip ) { PipPlayer( -1 ); return true; } { ePlayerNetID * p = Step( -1 ); if( p ) SetTarget( p, true ); } )
BC_ACTION( pLead, "BROADCAST_FOLLOW_LEADER", {
    Entry * best = 0;
    for( Entry & e: sg_world ) if( e.alive && ( !best || e.p->Score() > best->p->Score() ) ) best = &e;
    if( best ) SetTarget( best->p, true ); } )
BC_ACTION( pKiller, "BROADCAST_FOLLOW_KILLER", { Entry * k = Find( sg_lastKiller ); if( k ) SetTarget( k->p, true ); else Flash( "NO KILLS YET" ); } )

BC_ACTION( p1, "BROADCAST_PLAYER_1", NumberKey( 1 ) )
BC_ACTION( p2, "BROADCAST_PLAYER_2", NumberKey( 2 ) )
BC_ACTION( p3, "BROADCAST_PLAYER_3", NumberKey( 3 ) )
BC_ACTION( p4, "BROADCAST_PLAYER_4", NumberKey( 4 ) )
BC_ACTION( p5, "BROADCAST_PLAYER_5", NumberKey( 5 ) )
BC_ACTION( p6, "BROADCAST_PLAYER_6", NumberKey( 6 ) )
BC_ACTION( p7, "BROADCAST_PLAYER_7", NumberKey( 7 ) )
BC_ACTION( p8, "BROADCAST_PLAYER_8", NumberKey( 8 ) )
BC_ACTION( p9, "BROADCAST_PLAYER_9", NumberKey( 9 ) )
BC_ACTION( p10, "BROADCAST_PLAYER_10", NumberKey( 10 ) )

static void SavePreset()
{
    if( !sg_main.have ) { Flash( "NO CAMERA TO SAVE" ); return; }
    char buf[ 200 ];
    Pose const & p = sg_main.cur;
    snprintf( buf, sizeof( buf ), "%.2f %.2f %.2f %.2f %.2f %.2f %.1f", p.eye.x, p.eye.y, p.eyeZ, p.look.x, p.look.y, p.lookZ, p.fov );
    int slot = sg_presetSaveSlot;
    sg_bcPreset[ slot ] = buf;
    sg_presetSaveSlot = ( slot + 1 ) % 4;
    Flash( "CAMERA SAVED AS PRESET " + std::to_string( slot + 1 ) + " (O cycles the fixed shots)" );
}
BC_ACTION( bPreset, "BROADCAST_PRESET_SAVE", SavePreset() )

// arrows and page keys: held while pressed (free camera) or stepped (other shots)
static void Arrow( int idx, REAL x )
{
    bool down = x > 0;
    if( sg_shot == S_FREE ) { sg_hold[ idx ] = down; return; }
    sg_hold[ idx ] = false;
    if( !down ) return;
    switch( idx )
    {
    case 0: sg_zoom[ sg_shot ] = Clamp( sg_zoom[ sg_shot ] / 1.15f, .25f, 6 ); Flash( "ZOOM IN" ); break;
    case 1: sg_zoom[ sg_shot ] = Clamp( sg_zoom[ sg_shot ] * 1.15f, .25f, 6 ); Flash( "ZOOM OUT" ); break;
    case 2: { ePlayerNetID * p = Step( -1 ); if( p ) SetTarget( p, true ); break; }
    case 3: { ePlayerNetID * p = Step( 1 ); if( p ) SetTarget( p, true ); break; }
    case 4: sg_lift[ sg_shot ] = Clamp( sg_lift[ sg_shot ] * 1.15f, .2f, 8 ); Flash( "CAMERA UP" ); break;
    case 5: sg_lift[ sg_shot ] = Clamp( sg_lift[ sg_shot ] / 1.15f, .2f, 8 ); Flash( "CAMERA DOWN" ); break;
    }
}

#define BC_ARROW( var, name, idx ) \
    static uActionGlobal var##Act( name ); \
    static bool var##Func( REAL x ){ Arrow( idx, x ); return true; } \
    static uActionGlobalFunc var##Bind( &var##Act, &var##Func );

BC_ARROW( aUp, "BROADCAST_UP", 0 )
BC_ARROW( aDown, "BROADCAST_DOWN", 1 )
BC_ARROW( aLeft, "BROADCAST_LEFT", 2 )
BC_ARROW( aRight, "BROADCAST_RIGHT", 3 )
BC_ARROW( aRaise, "BROADCAST_RAISE", 4 )
BC_ARROW( aLower, "BROADCAST_LOWER", 5 )

// ---------------------------------------------------------------------------
// first start
// ---------------------------------------------------------------------------

// version of broadcast_keys.cfg the profile has seen; a v1.0 profile gets the new layout once
static int sg_bcKeysVersion = 0;
static tConfItem< int > c_keysVersion( "BROADCAST_KEYS_VERSION", sg_bcKeysVersion );

void sg_BroadcastUpgradeKeys()
{
    if( sg_bcKeysVersion >= 3 )
        return;
    sg_BroadcastFirstRunKeys();
    sg_bcKeysVersion = 3;
}

void sg_BroadcastFirstRunKeys()
{
    std::ifstream s;
    if( tConfItemBase::OpenFile( s, tString( "broadcast_keys.cfg" ) ) )
    {
        tCurrentAccessLevel level( tAccessLevel_Owner, true );
        tConfItemBase::ReadFile( s );
    }
}

