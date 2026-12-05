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

// Broadcast / observer suite: camera director with many shot types, an
// auto-director, a clean feed, broadcast graphics (score bug, lower third,
// kill feed, roster, round banner), picture-in-picture, a local data feed
// for OBS/vMix, highlight markers and a hotkey for everything.

#ifndef ArmageTron_BROADCAST_H
#define ArmageTron_BROADCAST_H

#ifndef DEDICATED

#include "rSDL.h"

class eGrid;

//! sets the pose of the observer's main camera; called before the viewports are drawn
void sg_BroadcastPreRender( eGrid * grid );

//! picture-in-picture view; called after the main viewports, before the 2D overlays
void sg_BroadcastRenderPiP( eGrid * grid );

//! broadcast graphics and the operator HUD; called last in RenderAllViewports
void sg_BroadcastRender();

//! true if the game's own HUD (cockpit, minimap, key overlay, frame graph, logo) should be hidden
bool sg_BroadcastHideGameHud();

//! true if the in-world player names over the cycles should be drawn
bool sg_BroadcastShowNames();
//! name tags never fade out and show in every camera (PiP, multiview, team view)
bool sg_BroadcastNamesAlways();
//! between rounds (no arena to draw): the intermission card instead of a black screen.
//! Draws into a cleared frame; returns false if nothing was drawn.
bool sg_BroadcastIntermission();

//! round start / round end (cameras are created and destroyed with the round)
void sg_BroadcastNewRound();
void sg_BroadcastEndRound();

//! SDL event filter hook (free camera mouse look); returns true if consumed
bool sg_BroadcastFilter( SDL_Event * event );

//! first start of a fresh profile: install the broadcast key layout
void sg_BroadcastFirstRunKeys();
//! a profile from an older broadcast client gets the current key layout once
void sg_BroadcastUpgradeKeys();
//! opens the on-screen layout editor (right away, or when the menu closes)
void sg_BroadcastStartLayoutEditor();

#endif

#endif
