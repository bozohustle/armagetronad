/*
 * custom client: frame time graph (PERF_HUD), drawn on top of the game HUD.
 */

#ifndef ArmageTron_gPerfHud_H
#define ArmageTron_gPerfHud_H

extern bool sg_perfHudEnabled;

//! call once per rendered frame, after the HUD
void sg_PerfHudRender();

#endif
