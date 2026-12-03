// custom client: tiny local HTTP server for broadcast data (OBS / vMix / browser sources)
//
// GET /state.json   live game state (players, teams, scores, camera, positions)
// GET /events.json  recent events (kills, round ends, markers) with timestamps
// GET /<file>       files from the broadcast/ folder (overlay.html, ...)
//
// One worker thread; the game thread only swaps two strings under a mutex.

#include "aa_config.h"
#include "gBroadcastHttp.h"

#include <thread>
#include <mutex>
#include <atomic>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <cstring>
#include <cstdio>

#ifdef WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET gbh_socket;
#define GBH_INVALID INVALID_SOCKET
#define gbh_close closesocket
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
typedef int gbh_socket;
#define GBH_INVALID (-1)
#define gbh_close close
#endif

namespace gbh
{
static std::mutex        s_mutex;
static std::string       s_state = "{}";
static std::string       s_events = "{\"events\":[]}";
static std::string       s_docroot;
static std::thread       s_thread;
static std::atomic<bool> s_run( false );
static std::atomic<bool> s_running( false );
static gbh_socket        s_listen = GBH_INVALID;
static int               s_port = 0;

static std::string ContentType( std::string const & path )
{
    auto ends = [&]( char const * e ){ size_t n = strlen( e ); return path.size() >= n && path.compare( path.size() - n, n, e ) == 0; };
    if( ends( ".html" ) || ends( ".htm" ) ) return "text/html; charset=utf-8";
    if( ends( ".css" ) ) return "text/css; charset=utf-8";
    if( ends( ".js" ) ) return "application/javascript; charset=utf-8";
    if( ends( ".json" ) ) return "application/json; charset=utf-8";
    if( ends( ".png" ) ) return "image/png";
    if( ends( ".svg" ) ) return "image/svg+xml";
    if( ends( ".ttf" ) ) return "font/ttf";
    if( ends( ".txt" ) ) return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

static void SendAll( gbh_socket s, std::string const & data )
{
    size_t sent = 0;
    while( sent < data.size() )
    {
        int n = send( s, data.data() + sent, int( data.size() - sent ), 0 );
        if( n <= 0 ) return;
        sent += n;
    }
}

static void Reply( gbh_socket s, int code, char const * status, std::string const & type, std::string const & body )
{
    std::ostringstream h;
    h << "HTTP/1.1 " << code << ' ' << status << "\r\n"
      << "Content-Type: " << type << "\r\n"
      << "Content-Length: " << body.size() << "\r\n"
      << "Cache-Control: no-store\r\n"
      << "Access-Control-Allow-Origin: *\r\n"
      << "Connection: close\r\n\r\n";
    SendAll( s, h.str() );
    SendAll( s, body );
}

static void Handle( gbh_socket c )
{
    char buf[ 2048 ];
    int n = recv( c, buf, sizeof( buf ) - 1, 0 );
    if( n <= 0 ) return;
    buf[ n ] = 0;

    // "GET /path?query HTTP/1.1"
    std::string req( buf );
    if( req.compare( 0, 4, "GET " ) != 0 && req.compare( 0, 8, "OPTIONS " ) != 0 )
    {
        Reply( c, 405, "Method Not Allowed", "text/plain", "GET only\n" );
        return;
    }
    if( req.compare( 0, 8, "OPTIONS " ) == 0 )
    {
        Reply( c, 204, "No Content", "text/plain", "" );
        return;
    }
    size_t a = 4, b = req.find( ' ', a );
    std::string path = req.substr( a, b == std::string::npos ? std::string::npos : b - a );
    size_t q = path.find( '?' );
    if( q != std::string::npos ) path = path.substr( 0, q );

    if( path == "/state.json" || path == "/state" )
    {
        std::string body;
        { std::lock_guard< std::mutex > l( s_mutex ); body = s_state; }
        Reply( c, 200, "OK", "application/json; charset=utf-8", body );
        return;
    }
    if( path == "/events.json" || path == "/events" )
    {
        std::string body;
        { std::lock_guard< std::mutex > l( s_mutex ); body = s_events; }
        Reply( c, 200, "OK", "application/json; charset=utf-8", body );
        return;
    }

    if( path == "/" ) path = "/index.html";
    if( path.find( ".." ) != std::string::npos || path.find( '\\' ) != std::string::npos || path.find( ':' ) != std::string::npos )
    {
        Reply( c, 403, "Forbidden", "text/plain", "forbidden\n" );
        return;
    }
    // "/overlay" -> overlay.html
    if( path.find( '.' ) == std::string::npos ) path += ".html";

    std::string file = s_docroot + path;
    std::ifstream in( file.c_str(), std::ios::binary );
    if( !in.good() )
    {
        Reply( c, 404, "Not Found", "text/plain", "not found: " + path + "\n" );
        return;
    }
    std::ostringstream body;
    body << in.rdbuf();
    Reply( c, 200, "OK", ContentType( path ), body.str() );
}

static void Loop()
{
    s_running = true;
    while( s_run )
    {
        fd_set set;
        FD_ZERO( &set );
        FD_SET( s_listen, &set );
        timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 200000;
        int r = select( int( s_listen + 1 ), &set, 0, 0, &tv );
        if( r <= 0 ) continue;
        sockaddr_in from;
#ifdef WIN32
        int len = sizeof( from );
#else
        socklen_t len = sizeof( from );
#endif
        gbh_socket c = accept( s_listen, (sockaddr *)&from, &len );
        if( c == GBH_INVALID ) continue;
#ifdef WIN32
        DWORD timeout = 1000;
        setsockopt( c, SOL_SOCKET, SO_RCVTIMEO, (char const *)&timeout, sizeof( timeout ) );
#else
        timeval to; to.tv_sec = 1; to.tv_usec = 0;
        setsockopt( c, SOL_SOCKET, SO_RCVTIMEO, &to, sizeof( to ) );
#endif
        Handle( c );
        gbh_close( c );
    }
    s_running = false;
}

bool Start( int port, bool lan, std::string const & docroot )
{
    Stop();
    if( port <= 0 || port > 65535 ) return false;

#ifdef WIN32
    static bool wsa = false;
    if( !wsa )
    {
        WSADATA d;
        if( WSAStartup( MAKEWORD( 2, 2 ), &d ) != 0 ) return false;
        wsa = true;
    }
#endif

    s_docroot = docroot;
    s_listen = socket( AF_INET, SOCK_STREAM, 0 );
    if( s_listen == GBH_INVALID ) return false;
    int yes = 1;
    setsockopt( s_listen, SOL_SOCKET, SO_REUSEADDR, (char const *)&yes, sizeof( yes ) );
    sockaddr_in addr;
    memset( &addr, 0, sizeof( addr ) );
    addr.sin_family = AF_INET;
    addr.sin_port = htons( (unsigned short)port );
    addr.sin_addr.s_addr = htonl( lan ? INADDR_ANY : INADDR_LOOPBACK );
    if( bind( s_listen, (sockaddr *)&addr, sizeof( addr ) ) != 0 || listen( s_listen, 8 ) != 0 )
    {
        gbh_close( s_listen );
        s_listen = GBH_INVALID;
        return false;
    }
    s_port = port;
    s_run = true;
    s_thread = std::thread( Loop );
    return true;
}

void Stop()
{
    if( s_thread.joinable() )
    {
        s_run = false;
        s_thread.join();
    }
    if( s_listen != GBH_INVALID )
    {
        gbh_close( s_listen );
        s_listen = GBH_INVALID;
    }
    s_port = 0;
}

bool Running(){ return s_running; }
int  Port(){ return s_running ? s_port : 0; }

void SetState( std::string const & json )
{
    std::lock_guard< std::mutex > l( s_mutex );
    s_state = json;
}

void SetEvents( std::string const & json )
{
    std::lock_guard< std::mutex > l( s_mutex );
    s_events = json;
}

// a joinable std::thread must not be destroyed: stop the server at exit
static struct Guard { ~Guard(){ Stop(); } } s_guard;
}
