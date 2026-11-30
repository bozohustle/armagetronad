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

//! @file
//! @brief Second-monitor companion window: map, player counts, player list
//!        and per-gamemode view toggles, drawn by the game in its own window.

#ifndef ArmageTron_GCOMPANION_H
#define ArmageTron_GCOMPANION_H

#include "aa_config.h"
#include "rSDL.h"

class tString;

#ifndef DEDICATED

//! called by the main event filter; returns true if the event was consumed
bool sg_CompanionFilter( SDL_Event const * event );

//! true while the companion window is open
bool sg_CompanionActive();

//! true if the HUD map on the main screen should be hidden
bool sg_CompanionHidesHudMap();

//! remembers the name of the server we connect to (for the header)
void sg_CompanionSetServerName( tString const & name );

//! installs the post-swap hook (called once at startup)
void sg_CompanionInit();

//! a new round starts: map back to the whole arena (if COMPANION_ROUND_RESET)
void sg_CompanionNewRound();

// settings (saved, also used by the menu)
extern bool sg_companionEnabled;
extern bool sg_companionHideHudMap;
extern bool sg_companionFreeMouse;
extern bool sg_companionWindowed;
extern int  sg_companionDisplay;
extern int  sg_companionFps;
extern bool sg_companionRoundReset;
extern bool sg_companionMapOnly;

#endif

#endif
