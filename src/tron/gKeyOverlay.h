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

// Key overlay: small key caps on the main screen that light up while the
// driving keys are held. Drag it anywhere in "move" mode.

#ifndef ArmageTron_KEYOVERLAY_H
#define ArmageTron_KEYOVERLAY_H

#ifndef DEDICATED

#include "rSDL.h"

extern bool sg_keyOverlayEnabled;
extern float sg_keyOverlaySize;

//! draws the overlay. onTop: called right before the buffer swap (above menus)
void sg_KeyOverlayRender( bool onTop );

//! SDL event filter hook; returns true if the event was consumed
bool sg_KeyOverlayFilter( SDL_Event * event );

//! true while the overlay is being repositioned
bool sg_KeyOverlayMoving();

//! starts / ends move mode
void sg_KeyOverlayStartMove();
void sg_KeyOverlayEndMove( bool keep );

#endif

#endif
