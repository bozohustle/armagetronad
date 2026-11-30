/*
 * custom client: frame time graph. A small panel in the top left corner with the
 * frame rate, average / 1% low / worst frame time, a graph of the last frames, a
 * hitch counter, and how much time the second-monitor window costs the game.
 */

#include "aa_config.h"
#include "gPerfHud.h"
#include "gCompanion.h"
#define GCR_NO_REDIRECT
#include "gCompanionGL.h"
#include "rScreen.h"
#include "rGL.h"
#include "rRender.h"
#include "tConfiguration.h"
#include "tSysTime.h"
#include "tString.h"
#include "uInput.h"
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdio>

float sr_TextWidthRaw( char const * utf8, float height );
void  sr_DrawTextRaw( char const * utf8, float height, float x, float y );

bool sg_perfHudEnabled = false;
static tConfItem< bool > sg_phe( "PERF_HUD", sg_perfHudEnabled );

static int const N = 240;                // frames in the graph
static float  sg_ft[ N ];                // frame times, seconds
static int    sg_ftPos = 0, sg_ftCount = 0;
static double sg_last = -1;
static int    sg_hitches = 0;            // frames over twice the typical frame time
static double sg_shownSince = -1;

static inline float GX( float px ){ return px * 2.0f / sr_screenWidth - 1.0f; }
static inline float GY( float py ){ return 1.0f - py * 2.0f / sr_screenHeight; }

static void Quad( float x, float y, float w, float h )
{
    BeginQuads();
    glVertex2f( GX( x ), GY( y ) );
    glVertex2f( GX( x + w ), GY( y ) );
    glVertex2f( GX( x + w ), GY( y + h ) );
    glVertex2f( GX( x ), GY( y + h ) );
    RenderEnd();
}

static void HLine( float x1, float x2, float y )
{
    BeginLines();
    glVertex2f( GX( x1 ), GY( y ) );
    glVertex2f( GX( x2 ), GY( y ) );
    RenderEnd();
}

static void Label( char const * text, float px, float x, float y )
{
    // y is the top of the line
    float h = px * 2.0f / sr_screenHeight;
    sr_DrawTextRaw( text, h, GX( x ), GY( y + px * .8f ) );
    glDisable( GL_TEXTURE_2D );
}

void sg_PerfHudRender()
{
    double now = tRealSysTimeFloat();
    if( !sg_perfHudEnabled )
    {
        sg_last = -1;
        sg_shownSince = -1;
        return;
    }
    if( sg_shownSince < 0 )
    {
        sg_shownSince = now;
        sg_ftCount = sg_ftPos = 0;
        sg_hitches = 0;
    }

    // one call per rendered frame
    if( sg_last >= 0 )
    {
        float dt = float( now - sg_last );
        if( dt >= 0 && dt < 2 )
        {
            // a hitch: more than twice the median of the recent frames
            if( sg_ftCount >= 30 && now - sg_shownSince > 1 )
            {
                std::vector< float > recent;
                for( int i = 0; i < std::min( sg_ftCount, 60 ); ++i )
                    recent.push_back( sg_ft[ ( sg_ftPos - 1 - i + N ) % N ] );
                std::nth_element( recent.begin(), recent.begin() + recent.size() / 2, recent.end() );
                float median = recent[ recent.size() / 2 ];
                if( dt > median * 2 && dt > .004f ) ++sg_hitches;
            }
            sg_ft[ sg_ftPos ] = dt;
            sg_ftPos = ( sg_ftPos + 1 ) % N;
            if( sg_ftCount < N ) ++sg_ftCount;
        }
    }
    sg_last = now;

    if( !sr_glOut || sr_screenWidth <= 0 || sr_screenHeight <= 0 || sg_ftCount < 2 )
        return;

    // statistics over the graph window
    std::vector< float > v( sg_ft, sg_ft + sg_ftCount );
    float sum = 0, worst = 0;
    for( size_t i = 0; i < v.size(); ++i ) { sum += v[ i ]; worst = std::max( worst, v[ i ] ); }
    float avg = sum / v.size();
    std::sort( v.begin(), v.end() );
    float p99 = v[ std::min( v.size() - 1, size_t( v.size() * .99 ) ) ];

    float ui = std::max( 1.0f, std::min( 2.0f, sr_screenHeight / 900.0f ) );
    float x = 12 * ui, y = 12 * ui, w = 270 * ui;
    float line = 15 * ui, graphH = 54 * ui, pad = 8 * ui;
    bool companion = gcr::Running();
    float h = pad + line * 2 + 4 * ui + graphH + 6 * ui + line + ( companion ? line : 0 ) + pad;

    sr_ResetRenderState( true );
    glDisable( GL_TEXTURE_2D );
    glDisable( GL_DEPTH_TEST );
    glEnable( GL_BLEND );
    glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
    glDisable( GL_ALPHA_TEST );
    glLineWidth( 1 );

    // panel, in the second-monitor window's colours
    glColor4f( .027f, .035f, .047f, .82f );
    Quad( x, y, w, h );
    glColor4f( .25f, .86f, 1.0f, 1 );
    Quad( x, y, 18 * ui, 2 * ui );

    char buf[ 160 ];
    float tx = x + pad, ty = y + pad;
    float tpx = 12 * ui;

    glColor4f( .91f, .94f, .97f, 1 );
    snprintf( buf, sizeof( buf ), "%.0f FPS    %.2f ms avg", avg > 0 ? 1 / avg : 0, avg * 1000 );
    Label( buf, tpx, tx, ty );
    ty += line;
    glColor4f( .48f, .56f, .64f, 1 );
    snprintf( buf, sizeof( buf ), "1%% low %.0f FPS    worst %.1f ms", p99 > 0 ? 1 / p99 : 0, worst * 1000 );
    Label( buf, tpx, tx, ty );
    ty += line + 4 * ui;

    // graph: 0 at the bottom, 33 ms at the top; guides at 60 and 144 fps
    float gx = tx, gw = w - 2 * pad, gy = ty, gh = graphH;
    float const top = 1 / 30.0f;
    glColor4f( .047f, .059f, .078f, 1 );
    Quad( gx, gy, gw, gh );
    glColor4f( .14f, .18f, .23f, 1 );
    HLine( gx, gx + gw, gy + gh - gh * ( 1 / 60.0f ) / top );
    HLine( gx, gx + gw, gy + gh - gh * ( 1 / 144.0f ) / top );
    float bw = gw / N;
    float typical = v[ v.size() / 2 ];
    BeginQuads();
    for( int i = 0; i < sg_ftCount; ++i )
    {
        // newest on the right
        float ft = sg_ft[ ( sg_ftPos - sg_ftCount + i + N ) % N ];
        float bh = std::min( 1.0f, ft / top ) * gh;
        float bx = gx + gw - ( sg_ftCount - i ) * bw;
        if( ft > typical * 2 && ft > .004f ) glColor4f( 1.0f, .42f, .34f, 1 );
        else glColor4f( .25f, .86f, 1.0f, .85f );
        glVertex2f( GX( bx ), GY( gy + gh - bh ) );
        glVertex2f( GX( bx + std::max( 1.0f, bw ) ), GY( gy + gh - bh ) );
        glVertex2f( GX( bx + std::max( 1.0f, bw ) ), GY( gy + gh ) );
        glVertex2f( GX( bx ), GY( gy + gh ) );
    }
    RenderEnd();
    ty += gh + 6 * ui;

    glColor4f( .48f, .56f, .64f, 1 );
    snprintf( buf, sizeof( buf ), "hitches %d    %s", sg_hitches, tTimerIsAccurate() ? "precise clock" : "coarse clock" );
    Label( buf, tpx, tx, ty );
    ty += line;

    if( companion )
    {
        gcr::Stats st = gcr::GetStats();
        snprintf( buf, sizeof( buf ), "monitor 2: %.2f ms game  %.2f ms %s", st.recordMs, st.renderMs,
                  gcr::Threaded() ? "own thread" : "game thread" );
        Label( buf, tpx, tx, ty );
    }
}

static uActionGlobal sg_perfHudToggleAction( "PERF_HUD_TOGGLE" );
static bool sg_PerfHudToggle( REAL x )
{
    if( x > 0 ) sg_perfHudEnabled = !sg_perfHudEnabled;
    return true;
}
static uActionGlobalFunc sg_perfHudToggleFunc( &sg_perfHudToggleAction, &sg_PerfHudToggle );
