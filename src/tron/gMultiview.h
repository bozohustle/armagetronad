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

// Broadcast client: presenter windows on other monitors: the multiview (a vision
// mixer's monitor wall) and the team view. The game renders each camera tile into its own back buffer,
// reads it back into a shared RGBA canvas, and a worker thread that owns this
// window's GL context uploads the changed tiles and presents them. The game
// never switches GL contexts or waits on a second buffer swap.

#ifndef ArmageTron_MULTIVIEW_H
#define ArmageTron_MULTIVIEW_H

#ifndef DEDICATED

#include "rSDL.h"

namespace gmv
{
//! the windows: 0 = multiview (second monitor), 1 = team view (third monitor)
enum { VIEW_MULTI = 0, VIEW_TEAM = 1, VIEW_COUNT = 2 };

//! opens window v. display: monitor index, -1 = the first monitor that neither the game nor
//! another of these windows is on. Returns false if creation failed.
bool Open( int v, int display, bool windowed, char const * title );
void Close( int v );
void CloseAll();
bool IsOpen( int v );
Uint32 WindowID( int v );
//! which window an SDL window id belongs to, -1 if none
int ViewOfWindow( Uint32 id );
int MonitorCount();
//! the game recreated its window/context: the window must be reopened
bool Stale( int v );

//! canvas of w x h RGBA pixels, rows bottom-up (as glReadPixels delivers them).
//! Reallocated (and cleared) if the size changes.
void SetCanvasSize( int v, int w, int h );
int CanvasW( int v );
int CanvasH( int v );
//! locks the canvas for writing; returns the pixel pointer
unsigned char * LockCanvas( int v );
//! unlocks and tells the presenter that this region (canvas pixels, bottom-up) changed
void UnlockCanvas( int v, int x, int y, int w, int h );

//! maps a mouse position on the window (window points) to canvas pixels (top-down y). false if outside.
bool WindowToCanvas( int v, int mx, int my, float & cx, float & cy );

//! window events (focus juggling, close buttons). Returns true if consumed.
//! closeRequested is set to the window the user closed, else -1.
bool Filter( SDL_Event const * e, int & closeRequested );

//! once per frame on the game thread: gives focus back to the game when needed
void Update();
}

#endif
#endif
