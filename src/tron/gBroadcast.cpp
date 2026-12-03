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

// ===========================================================================
// small helpers
// ===========================================================================

static inline float Clamp( float v, float lo, float hi ){ return v < lo ? lo : ( v > hi ? hi : v ); }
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

static void Rect( float x, float y, float w, float h )
{
    BeginQuads();
    glVertex2f( GX( x ), GY( y ) );
    glVertex2f( GX( x + w ), GY( y ) );
    glVertex2f( GX( x + w ), GY( y + h ) );
    glVertex2f( GX( x ), GY( y + h ) );
    RenderEnd();
}

static void RectGradH( float x, float y, float w, float h, Col a, Col b )
{
    BeginQuads();
    a.Set(); glVertex2f( GX( x ), GY( y ) );
    b.Set(); glVertex2f( GX( x + w ), GY( y ) );
    b.Set(); glVertex2f( GX( x + w ), GY( y + h ) );
    a.Set(); glVertex2f( GX( x ), GY( y + h ) );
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
    glVertex2f( GX( x1 ), GY( y1 ) );
    glVertex2f( GX( x2 ), GY( y2 ) );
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
    sr_DrawTextRaw( str.c_str(), px * 2.0f / sr_screenHeight, GX( x ), GY( y + px * .8f ) );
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

// ===========================================================================
// shots and camera rigs
// ===========================================================================

enum Shot { S_CHASE, S_HIGH, S_POV, S_SIDE, S_ORBIT, S_DUEL, S_ACTION, S_TACTICAL, S_FIXED, S_FREE, S_COUNT };
static char const * const sg_shotNames[ S_COUNT ] = { "CHASE", "HIGH CHASE", "POV", "TRACKING", "ORBIT", "DUEL", "ACTION", "TACTICAL", "FIXED", "FREE" };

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
    out.fov = sg_bcFov;
    float zoom = sg_zoom[ shot ], lift = sg_lift[ shot ];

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
        sg_fixedIndex = ( sg_fixedIndex % int( f.size() ) + int( f.size() ) ) % int( f.size() );
        out = f[ sg_fixedIndex ].pose;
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

    // round decided: hold on the winner
    if( sg_roundDecided )
    {
        for( Entry & e: sg_world ) if( e.alive )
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
    DetectEvents();
    DetectRound();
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
        return;
    }
    if( !sg_active )
    {
        sg_nativeFov = cam->CameraFOV();
        sg_pendingCut = true;
    }
    sg_active = true;

    // target upkeep
    if( sg_bcAuto ) Director();
    Entry * t = Find( sg_target );
    if( !t || !t->c )
    {
        ePlayerNetID * p = Step( 1 );
        if( p ) SetTarget( p, false );
        t = Find( sg_target );
    }
    else if( !t->alive && !sg_bcAuto )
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
    (void)grid;
}

// ---------------------------------------------------------------------------
// picture in picture
// ---------------------------------------------------------------------------

static eCamera * sg_pipCam = 0;
static rViewport * sg_pipViewport = 0;
static float sg_pipRect[ 4 ];   // x, y, w, h in pixels (top left origin)

void sg_BroadcastNewRound()
{
    sg_pipRig.have = false;
    sg_main.have = false;
    sg_pendingCut = true;
    sg_transStart = -1;
}

void sg_BroadcastEndRound()
{
    if( sg_pipCam )
    {
        eCamera * c = sg_pipCam;
        sg_pipCam = 0;
        delete c;
    }
    if( sg_active )
    {
        ePlayer * lp = ePlayer::PlayerConfig( 0 );
        if( lp && lp->cam ) lp->cam->SetBroadcastControlled( false );
    }
}

static char const * PipName( int m )
{
    switch( m )
    {
    case 1: return "TACTICAL";
    case 2: return "RIVAL";
    case 3: return "POV";
    default: return "OFF";
    }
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

    Entry * t = Find( sg_target );
    Entry * subject = t;
    Shot shot = S_TACTICAL;
    if( sg_bcPip == 2 )
    {
        // the target's closest opponent, else the most interesting other player
        subject = t && t->alive ? NearestEnemy( *t ) : 0;
        if( !subject )
        {
            float bs = -1e9;
            for( Entry & e: sg_world ) if( e.alive && &e != t ) { float s = Interest( e, now ); if( s > bs ) { bs = s; subject = &e; } }
        }
        if( !subject ) return;
        shot = S_CHASE;
    }
    else if( sg_bcPip == 3 )
    {
        if( !t || !t->alive ) return;
        shot = S_POV;
    }
    if( !subject && shot != S_TACTICAL ) return;

    float w = Clamp( sg_bcPipSize, .1f, .5f ) * sr_screenWidth;
    float h = w * 9.0f / 16.0f;
    float m = 24 * sg_ui;
    float x = ( sg_bcPipCorner == 0 || sg_bcPipCorner == 2 ) ? m : sr_screenWidth - m - w;
    float y = ( sg_bcPipCorner == 0 || sg_bcPipCorner == 1 ) ? m + ( sg_bcGraphics && sg_bcScoreBug && sg_bcPipCorner <= 1 ? 0 : 0 ) : sr_screenHeight - m - h;
    // stay clear of the kill feed / score bug at the top
    if( sg_bcPipCorner <= 1 ) y += 70 * sg_ui;
    sg_pipRect[ 0 ] = x; sg_pipRect[ 1 ] = y; sg_pipRect[ 2 ] = w; sg_pipRect[ 3 ] = h;

    if( !sg_pipViewport ) sg_pipViewport = new rViewport( 0, 0, 1, 1 );
    *sg_pipViewport = rViewport( x / sr_screenWidth, 1 - ( y + h ) / sr_screenHeight, w / sr_screenWidth, h / sr_screenHeight );

    if( !sg_pipCam )
    {
        sg_pipCam = new eCamera( grid, sg_pipViewport, lp->netPlayer, lp, CAMERA_FREE, false );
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
    if( !DesiredPose( sg_pipRig, shot, subject, dt, des, stiff ) ) return;
    des.fov = shot == S_TACTICAL ? sg_bcFov : des.fov;
    Follow( sg_pipRig, des, stiff, dt, false );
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
    Col frame = subject ? Lift( subject->col ) : C_ACCENT;
    frame.Set();
    Frame( x - 2 * sg_ui, y - 2 * sg_ui, w + 4 * sg_ui, h + 4 * sg_ui, 2 * sg_ui );
    std::string label = shot == S_TACTICAL ? std::string( "MAP" ) : Upper( PName( subject->p ) );
    float lp_ = 15 * sg_ui;
    float lw = TextW( label, lp_ ) + 16 * sg_ui;
    C_PANEL.Set();
    Rect( x, y + h - 24 * sg_ui, lw, 24 * sg_ui );
    Text( label, lp_, x + 8 * sg_ui, y + h - 20 * sg_ui, C_TEXT );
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
    float y = 24 * s + ( sg_bcPip && sg_bcPipCorner == 1 && sg_pipCam ? sg_pipRect[ 3 ] + 90 * s : 0 );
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
    if( !t || !sg_active ) return;
    double age = Now() - sg_lowerThirdStart;
    float a = 1;
    if( sg_bcLowerThird == 1 )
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
    std::string line2 = "TARGET " + ( t ? std::to_string( t->slot ) + " " + PName( t->p ) : std::string( "-" ) );
    line2 += std::string( "   PIP " ) + PipName( sg_bcPip );
    line2 += sg_bcClean ? "   CLEAN FEED" : "   GAME HUD";
    line2 += sg_bcTransition ? "   GLIDE" : "   CUTS";
    if( gbh::Running() ) line2 += "   DATA :" + std::to_string( gbh::Port() );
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
        "BROADCAST KEYS  (defaults; rebind under Global Keyboard Configuration)",
        "",
        "F1  this help            F2  cameras on/off          F3  auto-director",
        "F4  clean feed           F5  broadcast graphics      F6  name tags",
        "F7  picture-in-picture   F8  highlight marker        F9  save camera preset",
        "F10 roster               F11 operator HUD mode       F12 safe-area guides",
        "",
        "1-9, 0   follow player slot 1-10       Insert  follow leader   Delete  follow last killer",
        "Keypad + / -   next / previous player   Keypad Enter  show name card",
        "",
        "Keypad 1 chase   2 high chase   3 POV   4 tracking   5 tactical map",
        "Keypad 6 orbit   7 action (all players)   8 free camera   9 fixed shots (repeat = next)",
        "Keypad 0 duel    Keypad .  next shot type    Keypad *  glide / cut    Keypad /  PiP corner",
        "",
        "Arrows Up/Down    zoom in / out           (free camera: fly forward / back)",
        "Arrows Left/Right previous / next player  (free camera: strafe)",
        "Page Up / Down    raise / lower camera    End  reset zoom and height of this shot",
        "Free camera: hold right mouse button to look around, mouse wheel = speed",
        "",
        "Tab  scoreboard     Home  toggle spectator     `  console",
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

void sg_BroadcastRender()
{
    if( !sr_glOut || sr_screenWidth <= 0 || sr_screenHeight <= 0 ) return;
    Begin2D();
    bool menu = uMenu::MenuActive();

    if( sg_bcGraphics && !menu )
    {
        if( sg_bcScoreBug ) DrawScoreBug();
        if( sg_bcKillFeed ) DrawKillFeed();
        if( sg_bcRoster ) DrawRoster();
        if( sg_bcLowerThird ) DrawLowerThird();
        if( sg_bcBanner ) DrawBanner();
    }
    if( sg_bcSafeArea ) DrawSafeArea();
    if( !menu )
    {
        DrawOperator();
        DrawHelp();
    }
    sr_ResetRenderState( true );
}

bool sg_BroadcastHideGameHud()
{
    return sg_bcClean;
}

bool sg_BroadcastShowNames()
{
    return sg_bcNames;
}

// ===========================================================================
// input
// ===========================================================================

bool sg_BroadcastFilter( SDL_Event * e )
{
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

BC_ACTION( bHelp, "BROADCAST_HELP", sg_help = !sg_help; Flash() )
BC_ACTION( bToggle, "BROADCAST_TOGGLE", Toggle( sg_bcCameras, "BROADCAST CAMERAS" ) )
BC_ACTION( bAuto, "BROADCAST_AUTO", Toggle( sg_bcAuto, "AUTO-DIRECTOR" ); sg_manualUntil = 0 )
BC_ACTION( bClean, "BROADCAST_CLEAN_FEED_TOGGLE", Toggle( sg_bcClean, "CLEAN FEED" ) )
BC_ACTION( bGfx, "BROADCAST_GRAPHICS_TOGGLE", Toggle( sg_bcGraphics, "BROADCAST GRAPHICS" ) )
BC_ACTION( bNames, "BROADCAST_NAMES_TOGGLE", Toggle( sg_bcNames, "NAME TAGS" ) )
BC_ACTION( bRoster, "BROADCAST_ROSTER_TOGGLE", Toggle( sg_bcRoster, "ROSTER" ) )
BC_ACTION( bSafe, "BROADCAST_SAFE_AREA_TOGGLE", Toggle( sg_bcSafeArea, "SAFE AREA GUIDES" ) )
BC_ACTION( bPip, "BROADCAST_PIP_NEXT", sg_bcPip = ( sg_bcPip + 1 ) % 4; sg_pipRig.have = false; Flash( std::string( "PICTURE-IN-PICTURE " ) + PipName( sg_bcPip ) ) )
BC_ACTION( bPipCorner, "BROADCAST_PIP_CORNER", sg_bcPipCorner = ( sg_bcPipCorner + 1 ) % 4; Flash( "PIP CORNER " + std::to_string( sg_bcPipCorner + 1 ) ) )
BC_ACTION( bMarker, "BROADCAST_MARKER", Marker() )
BC_ACTION( bOper, "BROADCAST_OPERATOR_HUD", sg_bcOperator = ( sg_bcOperator + 1 ) % 3; sg_opFlash = Now(); sg_opMessage = sg_bcOperator == 0 ? "OPERATOR HUD HIDDEN" : ( sg_bcOperator == 1 ? "OPERATOR HUD: SHOW BRIEFLY" : "OPERATOR HUD: ALWAYS" ); sg_opMessageTime = Now() )
BC_ACTION( bTrans, "BROADCAST_TRANSITION_TOGGLE", sg_bcTransition = !sg_bcTransition; Flash( sg_bcTransition ? "SHOT CHANGES GLIDE" : "SHOT CHANGES CUT" ) )
BC_ACTION( bLower, "BROADCAST_NAME_CARD", sg_lowerThirdStart = Now(); Flash() )

BC_ACTION( sChase, "BROADCAST_SHOT_CHASE", SetShot( S_CHASE, true ) )
BC_ACTION( sHigh, "BROADCAST_SHOT_HIGH", SetShot( S_HIGH, true ) )
BC_ACTION( sPov, "BROADCAST_SHOT_POV", SetShot( S_POV, true ) )
BC_ACTION( sSide, "BROADCAST_SHOT_TRACKING", SetShot( S_SIDE, true ) )
BC_ACTION( sOrbit, "BROADCAST_SHOT_ORBIT", SetShot( S_ORBIT, true ) )
BC_ACTION( sDuel, "BROADCAST_SHOT_DUEL", SetShot( S_DUEL, true ) )
BC_ACTION( sAction, "BROADCAST_SHOT_ACTION", SetShot( S_ACTION, true ) )
BC_ACTION( sTact, "BROADCAST_SHOT_TACTICAL", SetShot( S_TACTICAL, true ) )
BC_ACTION( sFree, "BROADCAST_SHOT_FREE", SetShot( S_FREE, true ) )
BC_ACTION( sFixed, "BROADCAST_SHOT_FIXED", if( sg_shot == S_FIXED ) { ++sg_fixedIndex; sg_pendingCut = true; } SetShot( S_FIXED, true ) )
BC_ACTION( sNext, "BROADCAST_SHOT_NEXT", SetShot( ( sg_shot + 1 ) % S_COUNT == S_FIXED ? S_FREE : ( sg_shot + 1 ) % S_COUNT, true ) )
BC_ACTION( sReset, "BROADCAST_CAMERA_RESET", sg_zoom[ sg_shot ] = sg_lift[ sg_shot ] = 1; sg_freeSpeedMul = 1; Flash( "CAMERA RESET" ) )

BC_ACTION( pNext, "BROADCAST_PLAYER_NEXT", { ePlayerNetID * p = Step( 1 ); if( p ) SetTarget( p, true ); } )
BC_ACTION( pPrev, "BROADCAST_PLAYER_PREV", { ePlayerNetID * p = Step( -1 ); if( p ) SetTarget( p, true ); } )
BC_ACTION( pLead, "BROADCAST_FOLLOW_LEADER", {
    Entry * best = 0;
    for( Entry & e: sg_world ) if( e.alive && ( !best || e.p->Score() > best->p->Score() ) ) best = &e;
    if( best ) SetTarget( best->p, true ); } )
BC_ACTION( pKiller, "BROADCAST_FOLLOW_KILLER", { Entry * k = Find( sg_lastKiller ); if( k ) SetTarget( k->p, true ); else Flash( "NO KILLS YET" ); } )

BC_ACTION( p1, "BROADCAST_PLAYER_1", FollowSlot( 1 ) )
BC_ACTION( p2, "BROADCAST_PLAYER_2", FollowSlot( 2 ) )
BC_ACTION( p3, "BROADCAST_PLAYER_3", FollowSlot( 3 ) )
BC_ACTION( p4, "BROADCAST_PLAYER_4", FollowSlot( 4 ) )
BC_ACTION( p5, "BROADCAST_PLAYER_5", FollowSlot( 5 ) )
BC_ACTION( p6, "BROADCAST_PLAYER_6", FollowSlot( 6 ) )
BC_ACTION( p7, "BROADCAST_PLAYER_7", FollowSlot( 7 ) )
BC_ACTION( p8, "BROADCAST_PLAYER_8", FollowSlot( 8 ) )
BC_ACTION( p9, "BROADCAST_PLAYER_9", FollowSlot( 9 ) )
BC_ACTION( p10, "BROADCAST_PLAYER_10", FollowSlot( 10 ) )

static void SavePreset()
{
    if( !sg_main.have ) { Flash( "NO CAMERA TO SAVE" ); return; }
    char buf[ 200 ];
    Pose const & p = sg_main.cur;
    snprintf( buf, sizeof( buf ), "%.2f %.2f %.2f %.2f %.2f %.2f %.1f", p.eye.x, p.eye.y, p.eyeZ, p.look.x, p.look.y, p.lookZ, p.fov );
    int slot = sg_presetSaveSlot;
    sg_bcPreset[ slot ] = buf;
    sg_presetSaveSlot = ( slot + 1 ) % 4;
    Flash( "CAMERA SAVED AS PRESET " + std::to_string( slot + 1 ) + " (Keypad 9 cycles fixed shots)" );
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

void sg_BroadcastFirstRunKeys()
{
    std::ifstream s;
    if( tConfItemBase::OpenFile( s, tString( "broadcast_keys.cfg" ) ) )
    {
        tCurrentAccessLevel level( tAccessLevel_Owner, true );
        tConfItemBase::ReadFile( s );
    }
}

