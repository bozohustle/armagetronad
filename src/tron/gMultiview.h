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

// Broadcast client: the multiview window (a vision mixer's monitor wall) on a
// second monitor. The game renders each camera tile into its own back buffer,
// reads it back into a shared RGBA canvas, and a worker thread that owns this
// window's GL context uploads the changed tiles and presents them. The game
// never switches GL contexts or waits on a second buffer swap.

#ifndef ArmageTron_MULTIVIEW_H
#define ArmageTron_MULTIVIEW_H

#ifndef DEDICATED

#include "rSDL.h"

namespace gmv
{
//! opens the window. display: monitor index, -1 = the first monitor the game is not on.
//! Returns false if there is no free monitor (and windowed is off) or creation failed.
bool Open( int display, bool windowed );
void Close();
bool IsOpen();
Uint32 WindowID();
//! the game recreated its window/context: the multiview must be reopened
bool Stale();

//! canvas of w x h RGBA pixels, rows bottom-up (as glReadPixels delivers them).
//! Reallocated (and cleared) if the size changes.
void SetCanvasSize( int w, int h );
int CanvasW();
int CanvasH();
//! locks the canvas for writing; returns the pixel pointer
unsigned char * LockCanvas();
//! unlocks and tells the presenter that this region (canvas pixels, bottom-up) changed
void UnlockCanvas( int x, int y, int w, int h );

//! maps a mouse position on the window (window points) to canvas pixels (top-down y). false if outside.
bool WindowToCanvas( int mx, int my, float & cx, float & cy );

//! window events (focus juggling, close button). Returns true if consumed.
//! closeRequested is set when the user closed the window.
bool Filter( SDL_Event const * e, bool & closeRequested );

//! once per frame on the game thread: gives focus back to the game when needed
void Update();
}

#endif
#endif
