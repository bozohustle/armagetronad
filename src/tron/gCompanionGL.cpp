/*
 * custom client: recorded drawing for the second-monitor window, replayed on a
 * worker thread. See gCompanionGL.h.
 */

#include "aa_config.h"

#define GCR_NO_REDIRECT
#include "gCompanionGL.h"

#include "tDirectories.h"
#include "tSysTime.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <vector>
#include <map>
#include <memory>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#include <iostream>
#include <chrono>

namespace gcr
{

namespace
{

enum Op
{
    OP_BEGIN, OP_END, OP_VERTEX, OP_TEXCOORD, OP_COLOR, OP_LINEWIDTH, OP_ENABLE, OP_DISABLE,
    OP_BLENDFUNC, OP_SCISSOR, OP_VIEWPORT, OP_MATRIXMODE, OP_LOADIDENTITY, OP_PUSHMATRIX,
    OP_POPMATRIX, OP_TRANSLATE, OP_SCALE, OP_ROTATE, OP_ORTHO, OP_HINT, OP_CLEARCOLOR,
    OP_CLEAR, OP_BINDATLAS
};

struct Cmd
{
    int32_t op;
    union
    {
        float   f[ 6 ];
        int32_t i[ 6 ];
    };
};

int const ATLAS = 1024;

struct Frame
{
    std::vector< Cmd > cmds;
    int w, h;
    int atlasGen;
    bool hasAtlas;
    std::vector< unsigned char > atlas;
    Frame(): w( 0 ), h( 0 ), atlasGen( 0 ), hasAtlas( false ) {}
};

// --- shared state ---
std::mutex                sg_mutex;
std::condition_variable   sg_cv;
std::vector< Frame * >    sg_free;        // recycled frames
Frame *                   sg_pending = NULL;
bool                      sg_quit = false;
std::thread               sg_thread;
std::atomic< int >        sg_deliveredGen( -1 ); // atlas generation the renderer has uploaded
std::atomic< bool >       sg_running( false );
std::atomic< bool >       sg_threaded( true );

SDL_Window *   sg_win = NULL;
SDL_GLContext  sg_ctx = NULL;
SDL_Window *   sg_mainWin = NULL;
SDL_GLContext  sg_mainCtx = NULL;

// stats
std::atomic< int > sg_frames( 0 ), sg_dropped( 0 );
float sg_recordMs = 0;
std::atomic< float > sg_renderMs( 0 );

// --- recording (game thread only) ---
Frame * sg_rec = NULL;

Frame * TakeFree()
{
    std::lock_guard< std::mutex > lock( sg_mutex );
    if( sg_free.empty() ) return new Frame;
    Frame * f = sg_free.back();
    sg_free.pop_back();
    return f;
}

inline Cmd & Push( int op )
{
    static Cmd dummy;
    if( !sg_rec ) return dummy;
    sg_rec->cmds.push_back( Cmd() );
    Cmd & c = sg_rec->cmds.back();
    c.op = op;
    return c;
}

// --- text: FreeType on the game thread, into one alpha atlas ---
struct Glyph
{
    int x, y, w, h;      // in the atlas
    int left, top;       // bitmap offset from the pen (FreeType bitmap_left/top)
    float adv;
    unsigned index;
    bool placed;
};

struct Face
{
    FT_Face face;
    bool ok;
    bool kerning;
    float ascender;
    std::map< uint32_t, Glyph > glyphs;
    Face(): face( NULL ), ok( false ), kerning( false ), ascender( 0 ) {}
};

FT_Library                sg_ft = NULL;
bool                      sg_ftTried = false;
std::map< int, Face >     sg_faces;
std::vector< unsigned char > sg_atlas;
int sg_penX = 1, sg_penY = 1, sg_rowH = 0;
int sg_atlasGen = 0;
bool sg_atlasFull = false;

void ResetAtlas()
{
    sg_atlas.assign( ATLAS * ATLAS, 0 );
    sg_penX = sg_penY = 1;
    sg_rowH = 0;
    sg_atlasGen++;
    sg_atlasFull = false;
    for( std::map< int, Face >::iterator i = sg_faces.begin(); i != sg_faces.end(); ++i )
        i->second.glyphs.clear();
}

Face * GetFace( int px )
{
    std::map< int, Face >::iterator found = sg_faces.find( px );
    if( found != sg_faces.end() ) return found->second.ok ? &found->second : NULL;
    Face & f = sg_faces[ px ];
    if( !sg_ftTried )
    {
        sg_ftTried = true;
        if( FT_Init_FreeType( &sg_ft ) ) sg_ft = NULL;
    }
    if( !sg_ft ) return NULL;
    if( sg_atlas.empty() ) ResetAtlas();
    tString path = tDirectories::Data().GetReadPath( "textures/Armagetronad.ttf" );
    if( FT_New_Face( sg_ft, path.c_str(), 0, &f.face ) ) { f.face = NULL; return NULL; }
    FT_Select_Charmap( f.face, FT_ENCODING_UNICODE );
    // the same size setup as FTGL's FaceSize( px ) (72 dpi)
    if( FT_Set_Char_Size( f.face, 0, px * 64, 72, 72 ) ) { FT_Done_Face( f.face ); f.face = NULL; return NULL; }
    f.ascender = f.face->size->metrics.ascender / 64.0f;
    f.kerning = FT_HAS_KERNING( f.face );
    f.ok = true;
    return &f;
}

Glyph const & GetGlyph( Face & f, uint32_t code )
{
    std::map< uint32_t, Glyph >::iterator found = f.glyphs.find( code );
    if( found != f.glyphs.end() ) return found->second;
    Glyph & g = f.glyphs[ code ];
    g.x = g.y = g.w = g.h = g.left = g.top = 0;
    g.adv = 0;
    g.placed = false;
    g.index = FT_Get_Char_Index( f.face, code );
    // FTGL's texture fonts load this way
    if( FT_Load_Glyph( f.face, g.index, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP ) ) return g;
    FT_GlyphSlot slot = f.face->glyph;
    g.adv = slot->advance.x / 64.0f;
    if( FT_Render_Glyph( slot, FT_RENDER_MODE_NORMAL ) ) return g;
    FT_Bitmap const & bm = slot->bitmap;
    g.left = slot->bitmap_left;
    g.top  = slot->bitmap_top;
    g.w = bm.width;
    g.h = bm.rows;
    if( g.w <= 0 || g.h <= 0 ) { g.placed = true; return g; }
    // shelf packing with a pixel of padding
    if( sg_penX + g.w + 1 > ATLAS ) { sg_penX = 1; sg_penY += sg_rowH + 1; sg_rowH = 0; }
    if( sg_penY + g.h + 1 > ATLAS ) { sg_atlasFull = true; return g; } // reset at the next frame
    g.x = sg_penX;
    g.y = sg_penY;
    for( int r = 0; r < g.h; ++r )
    {
        unsigned char const * src = bm.buffer + r * bm.pitch;
        memcpy( &sg_atlas[ ( g.y + r ) * ATLAS + g.x ], src, g.w );
    }
    sg_penX += g.w + 1;
    if( g.h > sg_rowH ) sg_rowH = g.h;
    g.placed = true;
    sg_atlasGen++;
    return g;
}

// utf8 to code points (bad bytes are taken as latin-1)
void Decode( tString const & s, std::vector< uint32_t > & out )
{
    out.clear();
    unsigned char const * p = reinterpret_cast< unsigned char const * >( s.c_str() );
    size_t n = s.size();
    for( size_t i = 0; i < n; )
    {
        unsigned c = p[ i ];
        int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        if( extra )
        {
            uint32_t cp = c & ( 0x3F >> extra );
            bool good = i + extra < n;
            for( int k = 1; k <= extra && good; ++k )
            {
                if( ( p[ i + k ] & 0xC0 ) != 0x80 ) good = false;
                else cp = ( cp << 6 ) | ( p[ i + k ] & 0x3F );
            }
            if( good ) { out.push_back( cp ); i += extra + 1; continue; }
        }
        if( c == 0 ) break;
        out.push_back( c );
        ++i;
    }
}

float Kern( Face & f, unsigned left, unsigned right )
{
    if( !f.kerning || !left || !right ) return 0;
    FT_Vector k;
    if( FT_Get_Kerning( f.face, left, right, FT_KERNING_UNFITTED, &k ) ) return 0;
    return k.x / 64.0f;
}

// --- replay (renderer thread, or the game thread when not threaded) ---
GLuint sg_tex = 0;
int    sg_texGen = -1;

void Replay( Frame & f )
{
    if( f.hasAtlas && f.atlasGen != sg_texGen && f.atlas.size() == size_t( ATLAS * ATLAS ) )
    {
        if( !sg_tex ) glGenTextures( 1, &sg_tex );
        glBindTexture( GL_TEXTURE_2D, sg_tex );
        glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP );
        glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP );
        glTexImage2D( GL_TEXTURE_2D, 0, GL_ALPHA, ATLAS, ATLAS, 0, GL_ALPHA, GL_UNSIGNED_BYTE, &f.atlas[ 0 ] );
        glTexEnvi( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );
        sg_texGen = f.atlasGen;
        sg_deliveredGen = f.atlasGen;
    }

    for( size_t n = 0; n < f.cmds.size(); ++n )
    {
        Cmd const & c = f.cmds[ n ];
        switch( c.op )
        {
        case OP_BEGIN:        glBegin( c.i[ 0 ] ); break;
        case OP_END:          glEnd(); break;
        case OP_VERTEX:       glVertex2f( c.f[ 0 ], c.f[ 1 ] ); break;
        case OP_TEXCOORD:     glTexCoord2f( c.f[ 0 ], c.f[ 1 ] ); break;
        case OP_COLOR:        glColor4f( c.f[ 0 ], c.f[ 1 ], c.f[ 2 ], c.f[ 3 ] ); break;
        case OP_LINEWIDTH:    glLineWidth( c.f[ 0 ] ); break;
        case OP_ENABLE:       glEnable( c.i[ 0 ] ); break;
        case OP_DISABLE:      glDisable( c.i[ 0 ] ); break;
        case OP_BLENDFUNC:    glBlendFunc( c.i[ 0 ], c.i[ 1 ] ); break;
        case OP_SCISSOR:      glScissor( c.i[ 0 ], c.i[ 1 ], c.i[ 2 ], c.i[ 3 ] ); break;
        case OP_VIEWPORT:     glViewport( c.i[ 0 ], c.i[ 1 ], c.i[ 2 ], c.i[ 3 ] ); break;
        case OP_MATRIXMODE:   glMatrixMode( c.i[ 0 ] ); break;
        case OP_LOADIDENTITY: glLoadIdentity(); break;
        case OP_PUSHMATRIX:   glPushMatrix(); break;
        case OP_POPMATRIX:    glPopMatrix(); break;
        case OP_TRANSLATE:    glTranslatef( c.f[ 0 ], c.f[ 1 ], c.f[ 2 ] ); break;
        case OP_SCALE:        glScalef( c.f[ 0 ], c.f[ 1 ], c.f[ 2 ] ); break;
        case OP_ROTATE:       glRotatef( c.f[ 0 ], c.f[ 1 ], c.f[ 2 ], c.f[ 3 ] ); break;
        case OP_ORTHO:        glOrtho( c.f[ 0 ], c.f[ 1 ], c.f[ 2 ], c.f[ 3 ], c.f[ 4 ], c.f[ 5 ] ); break;
        case OP_HINT:         glHint( c.i[ 0 ], c.i[ 1 ] ); break;
        case OP_CLEARCOLOR:   glClearColor( c.f[ 0 ], c.f[ 1 ], c.f[ 2 ], c.f[ 3 ] ); break;
        case OP_CLEAR:        glClear( c.i[ 0 ] ); break;
        case OP_BINDATLAS:    if( sg_tex ) glBindTexture( GL_TEXTURE_2D, sg_tex ); break;
        }
    }
}

double Now()
{
    return std::chrono::duration< double >( std::chrono::steady_clock::now().time_since_epoch() ).count();
}

void DrawAndSwap( Frame & f )
{
    double t0 = Now();
    Replay( f );
    SDL_GL_SwapWindow( sg_win );
    float ms = float( ( Now() - t0 ) * 1000 );
    sg_renderMs = sg_renderMs * .9f + ms * .1f;
    sg_frames++;
}

void Worker()
{
    if( SDL_GL_MakeCurrent( sg_win, sg_ctx ) != 0 )
    {
        if( getenv( "COMPANION_DEBUG" ) ) std::cerr << "companion: worker could not use the GL context, drawing on the game thread: " << SDL_GetError() << "\n";
        sg_threaded = false; // fall back to drawing on the game thread
        return;
    }
    SDL_GL_SetSwapInterval( 0 ); // never wait for vsync; the game's frames come first

    for( ;; )
    {
        Frame * f = NULL;
        {
            std::unique_lock< std::mutex > lock( sg_mutex );
            sg_cv.wait( lock, [](){ return sg_quit || sg_pending; } );
            if( sg_quit ) break;
            f = sg_pending;
            sg_pending = NULL;
        }
        DrawAndSwap( *f );
        std::lock_guard< std::mutex > lock( sg_mutex );
        sg_free.push_back( f );
    }

    if( sg_tex ) glDeleteTextures( 1, &sg_tex );
    sg_tex = 0;
    sg_texGen = -1;
    glFinish();
    SDL_GL_MakeCurrent( sg_win, NULL );
}

} // namespace

// --- recording API ---
void Begin( GLenum mode )                    { Push( OP_BEGIN ).i[ 0 ] = mode; }
void End()                                   { Push( OP_END ); }
void Vertex2f( float x, float y )            { Cmd & c = Push( OP_VERTEX ); c.f[ 0 ] = x; c.f[ 1 ] = y; }
void Color4f( float r, float g, float b, float a ) { Cmd & c = Push( OP_COLOR ); c.f[ 0 ] = r; c.f[ 1 ] = g; c.f[ 2 ] = b; c.f[ 3 ] = a; }
void LineWidth( float w )                    { Push( OP_LINEWIDTH ).f[ 0 ] = w; }
void Enable( GLenum cap )                    { Push( OP_ENABLE ).i[ 0 ] = cap; }
void Disable( GLenum cap )                   { Push( OP_DISABLE ).i[ 0 ] = cap; }
void BlendFunc( GLenum s, GLenum d )         { Cmd & c = Push( OP_BLENDFUNC ); c.i[ 0 ] = s; c.i[ 1 ] = d; }
void Scissor( GLint x, GLint y, GLsizei w, GLsizei h )  { Cmd & c = Push( OP_SCISSOR ); c.i[ 0 ] = x; c.i[ 1 ] = y; c.i[ 2 ] = w; c.i[ 3 ] = h; }
void Viewport( GLint x, GLint y, GLsizei w, GLsizei h ) { Cmd & c = Push( OP_VIEWPORT ); c.i[ 0 ] = x; c.i[ 1 ] = y; c.i[ 2 ] = w; c.i[ 3 ] = h; }
void MatrixMode( GLenum m )                  { Push( OP_MATRIXMODE ).i[ 0 ] = m; }
void LoadIdentity()                          { Push( OP_LOADIDENTITY ); }
void PushMatrix()                            { Push( OP_PUSHMATRIX ); }
void PopMatrix()                             { Push( OP_POPMATRIX ); }
void Translatef( float x, float y, float z ) { Cmd & c = Push( OP_TRANSLATE ); c.f[ 0 ] = x; c.f[ 1 ] = y; c.f[ 2 ] = z; }
void Scalef( float x, float y, float z )     { Cmd & c = Push( OP_SCALE ); c.f[ 0 ] = x; c.f[ 1 ] = y; c.f[ 2 ] = z; }
void Rotatef( float a, float x, float y, float z ) { Cmd & c = Push( OP_ROTATE ); c.f[ 0 ] = a; c.f[ 1 ] = x; c.f[ 2 ] = y; c.f[ 3 ] = z; }
void Ortho( double l, double r, double b, double t, double n, double f )
{
    Cmd & c = Push( OP_ORTHO );
    c.f[ 0 ] = l; c.f[ 1 ] = r; c.f[ 2 ] = b; c.f[ 3 ] = t; c.f[ 4 ] = n; c.f[ 5 ] = f;
}
void Hint( GLenum target, GLenum mode )      { Cmd & c = Push( OP_HINT ); c.i[ 0 ] = target; c.i[ 1 ] = mode; }
void ClearColor( float r, float g, float b, float a ) { Cmd & c = Push( OP_CLEARCOLOR ); c.f[ 0 ] = r; c.f[ 1 ] = g; c.f[ 2 ] = b; c.f[ 3 ] = a; }
void Clear( GLbitfield mask )                { Push( OP_CLEAR ).i[ 0 ] = mask; }

// --- text ---
bool FontOK( int px )
{
    return GetFace( px ) != NULL;
}

float Ascender( int px )
{
    Face * f = GetFace( px );
    return f ? f->ascender : 0;
}

float Advance( tString const & utf8, int px )
{
    Face * f = GetFace( px );
    if( !f ) return 0;
    static std::vector< uint32_t > codes;
    Decode( utf8, codes );
    float w = 0;
    for( size_t i = 0; i < codes.size(); ++i )
    {
        Glyph const & g = GetGlyph( *f, codes[ i ] );
        w += g.adv;
        if( i + 1 < codes.size() ) w += Kern( *f, g.index, GetGlyph( *f, codes[ i + 1 ] ).index );
    }
    return w;
}

void Text( float x, float baseline, int px, tString const & utf8 )
{
    Face * f = GetFace( px );
    if( !f ) return;
    static std::vector< uint32_t > codes;
    Decode( utf8, codes );
    // like FTGL: the pen starts at whole pixels, glyphs land on whole pixels
    float ox = int( x + .5 ), oy = int( baseline + .5 );
    float pen = 0;
    float const inv = 1.0f / ATLAS;
    Push( OP_BINDATLAS );
    Push( OP_BEGIN ).i[ 0 ] = GL_QUADS;
    for( size_t i = 0; i < codes.size(); ++i )
    {
        Glyph const & g = GetGlyph( *f, codes[ i ] );
        if( g.placed && g.w > 0 && g.h > 0 )
        {
            float gx = ox + floorf( pen + g.left );
            float gy = oy - g.top;
            float u0 = g.x * inv, v0 = g.y * inv, u1 = ( g.x + g.w ) * inv, v1 = ( g.y + g.h ) * inv;
            Cmd * c;
            c = &Push( OP_TEXCOORD ); c->f[ 0 ] = u0; c->f[ 1 ] = v0; Vertex2f( gx, gy );
            c = &Push( OP_TEXCOORD ); c->f[ 0 ] = u0; c->f[ 1 ] = v1; Vertex2f( gx, gy + g.h );
            c = &Push( OP_TEXCOORD ); c->f[ 0 ] = u1; c->f[ 1 ] = v1; Vertex2f( gx + g.w, gy + g.h );
            c = &Push( OP_TEXCOORD ); c->f[ 0 ] = u1; c->f[ 1 ] = v0; Vertex2f( gx + g.w, gy );
        }
        pen += g.adv;
        if( i + 1 < codes.size() ) pen += Kern( *f, g.index, GetGlyph( *f, codes[ i + 1 ] ).index );
    }
    Push( OP_END );
}

// --- frames ---
void BeginFrame()
{
    if( sg_atlasFull || sg_atlas.empty() ) ResetAtlas();
    if( !sg_rec ) sg_rec = TakeFree();
    sg_rec->cmds.clear();
}

void EndFrame( int w, int h )
{
    if( !sg_rec ) return;
    Frame * f = sg_rec;
    sg_rec = NULL;
    f->w = w;
    f->h = h;
    f->atlasGen = sg_atlasGen;
    f->hasAtlas = sg_deliveredGen != sg_atlasGen;
    if( f->hasAtlas ) f->atlas = sg_atlas;

    if( !sg_running )
    {
        std::lock_guard< std::mutex > lock( sg_mutex );
        sg_free.push_back( f );
        return;
    }

    if( !sg_threaded )
    {
        if( SDL_GL_MakeCurrent( sg_win, sg_ctx ) == 0 )
            DrawAndSwap( *f );
        if( sg_mainWin && sg_mainCtx ) SDL_GL_MakeCurrent( sg_mainWin, sg_mainCtx );
        std::lock_guard< std::mutex > lock( sg_mutex );
        sg_free.push_back( f );
        return;
    }

    {
        std::lock_guard< std::mutex > lock( sg_mutex );
        if( sg_pending )
        {
            // the renderer is behind: replace the old frame
            sg_free.push_back( sg_pending );
            sg_dropped++;
        }
        sg_pending = f;
    }
    sg_cv.notify_one();
}

// --- renderer ---
bool Start( SDL_Window * win, SDL_GLContext ctx, SDL_Window * mainWin, SDL_GLContext mainCtx, bool threaded )
{
    Stop();
    sg_win = win;
    sg_ctx = ctx;
    sg_mainWin = mainWin;
    sg_mainCtx = mainCtx;
    sg_threaded = threaded;
    sg_deliveredGen = -1;
    sg_texGen = -1;
    sg_quit = false;
    sg_running = true;
    if( threaded )
    {
        try
        {
            sg_thread = std::thread( &Worker );
        }
        catch( ... )
        {
            sg_threaded = false; // no threads: draw on the game thread
        }
    }
    return true;
}

void Stop()
{
    if( sg_thread.joinable() )
    {
        {
            std::lock_guard< std::mutex > lock( sg_mutex );
            sg_quit = true;
        }
        sg_cv.notify_one();
        sg_thread.join();
    }
    else if( sg_running && !sg_threaded && sg_tex && sg_win && sg_ctx )
    {
        // drawn on the game thread: clean up there
        if( SDL_GL_MakeCurrent( sg_win, sg_ctx ) == 0 )
            glDeleteTextures( 1, &sg_tex );
        if( sg_mainWin && sg_mainCtx ) SDL_GL_MakeCurrent( sg_mainWin, sg_mainCtx );
        sg_tex = 0;
    }
    sg_tex = 0;
    sg_texGen = -1;
    {
        std::lock_guard< std::mutex > lock( sg_mutex );
        if( sg_pending ) { sg_free.push_back( sg_pending ); sg_pending = NULL; }
        sg_quit = false;
    }
    sg_running = false;
    sg_win = NULL;
    sg_ctx = NULL;
}

bool Running()  { return sg_running; }
bool Threaded() { return sg_running && sg_threaded; }

void AddRecordTime( float ms )
{
    sg_recordMs = sg_recordMs * .9f + ms * .1f;
}

Stats GetStats()
{
    Stats s;
    s.recordMs = sg_recordMs;
    s.renderMs = sg_renderMs;
    s.frames = sg_frames;
    s.dropped = sg_dropped;
    return s;
}

} // namespace gcr
