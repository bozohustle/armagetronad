// custom client: tiny local HTTP server for broadcast data (OBS / vMix / browser sources)

#ifndef ArmageTron_BROADCAST_HTTP_H
#define ArmageTron_BROADCAST_HTTP_H

#include <string>

namespace gbh
{
    //! starts serving on 127.0.0.1:port (or all interfaces if lan is true); docroot holds the overlay pages
    bool Start( int port, bool lan, std::string const & docroot );
    void Stop();
    bool Running();
    int  Port();

    //! replaces the documents served at /state.json and /events.json
    void SetState( std::string const & json );
    void SetEvents( std::string const & json );
}

#endif
