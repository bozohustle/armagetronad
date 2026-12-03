# Retrocycles Broadcast Client: Operator Guide

The Broadcast Client is a version of the Armagetron Advanced client built to be the **observer and production machine** for a stream or event. It adds:

- a camera system with ten shot types and smooth or hard transitions;
- an auto-director that can call the show on its own;
- a clean feed that removes the player HUD;
- an on-screen broadcast graphics package;
- picture-in-picture;
- highlight markers;
- a live data feed that OBS, vMix, Companion or a caster's laptop can read.

It is built on the v1.8 second-monitor client, so everything from v1.6 to v1.8 is still there.

The ideas behind each feature come from how traditional sports and esports productions are run: an observer or director picks shots, graphics are a separate layer, the program output stays clean, and data is published for everybody downstream. The research brief "How Sports & Esports Are Broadcast" in the project's knowledge folder covers this.

---

## 1. Quick start (five minutes to air)

1. Unzip the folder anywhere and run `armagetronad.exe`.
   - The first start creates a **separate settings folder**, `%APPDATA%\Armagetron Broadcast`, and loads the broadcast key layout. Your normal game settings are not touched. See section 11 for copying your old settings across.
2. Join the server (or start a local game) and **become a spectator**:
   - press **Home**, or
   - set *Player Setup > Spectator mode* on.

   The broadcast cameras only take over while you have no living cycle of your own. That is a safeguard, so you can never play with a broadcast camera by mistake.
3. Choose how the show is directed:
   - press **F3** to hand it to the auto-director, or
   - drive it yourself with the **keypad** (shots) and the **number row** (players).
4. Press **F4** for the **clean feed**. This hides the speedometer, chat, console, key overlay and logo, leaving only the arena and the broadcast graphics.
5. In OBS, capture the game window. Optionally add `http://127.0.0.1:8642/overlay` as a Browser Source (see section 8).
6. Press **F1** at any time for the on-screen key sheet.

---

## 2. Camera shots

Every shot follows the current **target player**, except Tactical, Fixed and Free, which are arena cameras. Shot changes **glide** by default, using a smoothed move of about 0.9 s. Press **Keypad \*** to switch between gliding and **hard cuts**. A change of player is always a cut, unless `BROADCAST_CUT_ON_SWITCH 0` is set.

| Key | Shot | What it is | When a director uses it |
|---|---|---|---|
| Keypad 1 | **CHASE** | Low camera behind the cycle, looking down the lane. | The main shot for following a player. |
| Keypad 2 | **HIGH CHASE** | High behind-and-above view that shows the walls around the player. | Showing the box a player is building or escaping. |
| Keypad 3 | **POV** | First person from the cycle, wide lens. | Close calls and gaps that only just fit. |
| Keypad 4 | **TRACKING** | Side-on camera that runs alongside the cycle, like a rail camera at a race. | Speed, grinding along walls, races to a gap. |
| Keypad 6 | **ORBIT** | Slowly circles the player. | Round winners, replays of a highlight, the "hero" shot. |
| Keypad 0 | **DUEL** | Side-on view framing the target and the nearest enemy together. | Showdowns between two players. |
| Keypad 7 | **ACTION** | Auto-framing wide shot that keeps every living cycle in view and climbs as they spread out. | Round starts and chaotic fights. |
| Keypad 5 | **TACTICAL** | North-up overview of the whole arena with a slight tilt. | Explaining positions, analysis, late rounds. |
| Keypad 9 | **FIXED** | Fixed cameras in the four corners plus a wide south camera, then any presets you saved. Press again to go to the next one. | Establishing shots and a safe fallback. |
| Keypad 8 | **FREE** | Free-flying camera (see section 6). | Custom angles and "drone" moves. |
| Keypad . | next shot | Steps through the shot list. | |
| End | reset | Resets zoom, height and free-camera speed for the current shot. | |

**Adjusting a shot live** (all shots except Free):

- **Up / Down** zoom in and out (moves the camera closer or further).
- **Page Up / Page Down** raise and lower the camera.

Each shot remembers its own adjustment until you press **End**.

Every camera keeps inside the arena rim, so a shot never ends up behind a wall.

---

## 3. Choosing who to watch

| Key | Action |
|---|---|
| **1 … 9, 0** | Follow player slot 1–10. Slots are fixed for the whole match, ordered by team and then by join order, and shown on the roster (F10) and the dashboard. |
| **Left / Right** | Previous / next living player. |
| **Keypad + / Keypad -** | Next / previous player. |
| **Insert** | Follow the current score leader. |
| **Delete** | Follow whoever got the last kill. |
| **Keypad Enter** | Show the name card (lower third) for the current player again. |

When the player you are following dies, the camera holds on the crash for about 2.5 s and then moves to the killer, or to the next player if there was no killer.

---

## 4. Auto-director (F3)

The auto-director rates every living player many times a second:

- how close they are to an enemy;
- how little space is in front of them (a tight squeeze is about to happen);
- whether they are boosting;
- whether they just got a kill;
- clutch situations (the last player alive on a team);
- whether they are the score leader.

It gives a bonus to the player it is already watching, so it does not jump around.

How it calls the show:

- It holds every shot for at least `BROADCAST_DIRECTOR_MIN_SHOT` (4 s) and changes after at most `BROADCAST_DIRECTOR_MAX_SHOT` (14 s) to keep the show varied.
- On a death it holds on the crash (`BROADCAST_DIRECTOR_DEATH_HOLD`, 1.6 s), then cuts to the killer.
- It opens every round with an ACTION establishing shot.
- It goes wide (ACTION or TACTICAL) about every 35 s.
- It ends the round on an ORBIT of the winner.
- With `BROADCAST_DIRECTOR_PICKS_SHOTS 1` (the default) it also chooses the shot type, such as DUEL when two players close in. With `0` it only picks players and keeps whatever shot you set.

**Manual override:** any camera or player key takes control straight away. The director pauses for `BROADCAST_DIRECTOR_RESUME` seconds (10 s) after your last key press, then carries on. This is the usual "observer with a safety net" setup: let it run, step in for the moments you can see coming, and let go.

---

## 5. Clean feed and graphics

| Key | Toggle |
|---|---|
| **F4** | **Clean feed.** Hides the player HUD: cockpit/speedometer, chat and console text, centre messages, key overlay, performance HUD and logo. Use this for the program output. |
| **F5** | Broadcast graphics on or off. Turn them off when the browser overlay draws the graphics instead. |
| **F6** | Name tags above the cycles. |
| **F10** | Roster (team panels with slot numbers, scores, and who is alive or watched). |
| **F12** | Safe-area guides: 93% action safe and 90% title safe. They are for the operator only, so turn them off before going live. |
| **F11** | Operator HUD: hidden, then shown briefly after each key press (default), then always shown. |

**On-screen graphics** are scaled for any resolution; 1080p is the reference:

- **Score bug** (top centre):
  - Team games show both team names, the scores and alive pips.
  - Free-for-all shows the alive count and the top three players.
  - Shows the event title and the round clock.
- **Kill feed** (top right): "killer ✕ victim" in player colours. Each entry fades after about 8 s.
- **Lower third / name card**: slides in for about 5.5 s on every new player, showing name, team, score and speed. `BROADCAST_LOWER_THIRD 0/1/2` means off / on each cut / always shown.
- **Round banner**: "TEAM BLUE WINS THE ROUND", shown in the team or player colour.
- **Operator HUD** (bottom left): camera on or off, director mode, shot, target, PiP and clean-feed state, and the last action you took. It hides itself a few seconds after each key press, so it does not stay in the program.

Set the event name and team names in the console (or in `autoexec.cfg`):

```
BROADCAST_TITLE Retrocycles Winter Cup
BROADCAST_TEAM_NAMES Red Dragons;Blue Lightning
```

---

## 6. Free camera and saved presets

Press **Keypad 8**, then:

- **Up / Down**: fly forward and back (hold the key).
- **Left / Right**: strafe.
- **Page Up / Page Down**: rise and sink.
- **Hold the right mouse button and drag**: look around.
- **Mouse wheel**: flying speed.
- **End**: reset the speed.

**Presets.** Frame a shot with any camera and press **F9** to store it in the next preset slot (1–4, then round again). Presets are saved in your settings and come after the built-in fixed cameras when you press **Keypad 9**. Build a set of reliable angles before the show. You can also type them by hand: `BROADCAST_PRESET_1 eyeX eyeY eyeZ lookX lookY lookZ fov`.

---

## 7. Picture-in-picture (F7)

**F7** steps through the inset modes:

- **off**
- **TACTICAL**: a mini-map style overview of the arena
- **RIVAL CHASE**: a chase camera on the nearest enemy of your main target
- **POV**: first person of your main target

**Keypad /** moves the inset to another corner. `BROADCAST_PIP_SIZE` sets its size (0.26 of the screen width by default). The inset has its own frame and label, so it reads clearly on stream.

---

## 8. Data feed for OBS, vMix, Companion and casters

While the game runs it serves a small web server on **http://127.0.0.1:8642** (setting `BROADCAST_HTTP_PORT`). It only listens on your own PC. To let another PC on the LAN (a caster laptop or the graphics machine) read it, set `BROADCAST_HTTP_LAN 1` and allow the port in Windows Firewall.

| URL | What it is |
|---|---|
| `/` | Index of everything below. |
| `/overlay` | Transparent **1920×1080 graphics package** for a Browser Source: score bug, kill feed and lower third. Options: `?roster=1`, `?scorebug=0`, `?killfeed=0`, `?lower=0`, `?title=My%20Cup`, `?accent=ff3366`. Turn the in-game graphics off (F5) when you use it. |
| `/minimap` | Square live tactical map with cycle paths, transparent. Options: `?trail=0`, `?names=0`, `?bg=0`. |
| `/dashboard` | **Producer and caster dashboard**: roster with slots, speed and ping, current shot and target, and a timestamped event log with markers. Put it on a second screen or a tablet. |
| `/state.json` | Live game state (10 updates per second). |
| `/events.json` | The last 60 events: kills, deaths, round start and end, markers. |

**Why use the browser overlay instead of the in-game graphics?** It lets the graphics operator restyle everything (edit the HTML in the `broadcast` folder next to the exe) and put graphics on their own OBS layer, so the game capture itself stays clean.

`state.json` contains:

- `title`, `gameTime`, `clock`, `round`, `mode` (team or ffa), `alive`, `roundDecided`;
- `camera`: active, shot, auto, target, targetSlot;
- `arena`: the bounds;
- `teams`: name, colour, score, players, alive;
- `players`: slot, name, team, color, teamColor, score, alive, human, ping, speed, x, y, dirX, dirY, watched.

Each event in `events.json` has:

- `type`: kill, death, round_start, round_end or marker;
- `text`;
- `killer` and `victim`, with their colours;
- `gameTime`, `unixMs` and `ageSeconds`.

**vMix:** add `/state.json` as a JSON Data Source and bind the fields to a GT title. **Bitfocus Companion:** use the Generic HTTP module to show the current shot and target on Stream Deck buttons. The game's camera keys are ordinary keyboard keys, so Companion or a Stream Deck can press them too, which gives you a hardware camera panel.

**Text files.** For tools that only read text files (OBS Text "read from file", older vMix setups), turn on `BROADCAST_TEXT_FILES 1`. The game then keeps these files up to date in `%APPDATA%\Armagetron Broadcast\var\broadcast\`:

`title.txt`, `clock.txt`, `target.txt`, `shot.txt`, `alive.txt`, `leader.txt`, `team1_name.txt`, `team1_score.txt`, `team2_name.txt`, `team2_score.txt`, and so on for further teams.

---

## 9. Highlights and replays (F8)

The game cannot replay rounds itself. Professional productions use a separate replay system, and OBS already provides one:

1. In OBS, enable *Settings > Output > Replay Buffer* (30–60 s).
2. In OBS *Settings > Hotkeys*, set "Save Replay" to **F8**. OBS hotkeys work while the game has focus.
3. Press **F8** in the game when something happens. In one key press:
   - OBS saves the clip;
   - the game writes a **marker**: a time-stamped line in `var\broadcast\markers.csv` with round, clock, player and shot;
   - the marker shows on the dashboard and in `events.json`.
4. The editor or replay operator uses markers.csv to find the moments after the show, or plays the saved clip back during the break.

**Stream delay** (to stop teams watching the stream to gain an advantage) belongs in OBS too: add a *Render Delay* filter to the scene, or use *Settings > Advanced > Stream Delay*.

---

## 10. A suggested production setup

| Role | Machine | Uses |
|---|---|---|
| **Observer / director** | PC running the Broadcast Client in spectator mode. | Keypad shots, number-row players, F3 auto as a safety net. |
| **Producer / graphics** | Same PC or a second PC running OBS or vMix. | Game capture (clean feed) plus the `/overlay` Browser Source plus webcams. |
| **Casters** | Laptop or tablet. | `/dashboard` (with `BROADCAST_HTTP_LAN 1`). |
| **Replay** | OBS replay buffer. | F8 markers. |

For a small team, one person can do it all: F3 auto-director on, clean feed on, overlay in OBS, and step in on the keypad for big moments.

**Pre-show checklist**

- [ ] Spectator mode on (Home), camera on (F2), clean feed on (F4).
- [ ] `BROADCAST_TITLE` and `BROADCAST_TEAM_NAMES` set.
- [ ] Graphics chosen: in-game (F5 on) **or** browser overlay (F5 off). Not both.
- [ ] Safe-area guides off (F12) and operator HUD on "briefly" or hidden (F11).
- [ ] OBS replay buffer on and bound to F8, with stream delay if needed.
- [ ] Fixed presets saved (F9) for the map being played.
- [ ] Dashboard open for the casters.

---

## 11. Settings folder

The Broadcast Client keeps its own settings in **`%APPDATA%\Armagetron Broadcast`**, so its key layout and options never collide with the client you play on.

To bring your player name, server list and so on across, copy `user.cfg` from `%APPDATA%\Armagetron` (or your old client's folder) into `%APPDATA%\Armagetron Broadcast\config\`. **Do this before the first start**, because the broadcast key layout is only added on first run. If you copy it afterwards, restore the keys from the console:

```
INCLUDE broadcast_keys.cfg
```

Every key can be rebound under *System Setup > Misc Stuff > Global Keyboard Configuration*. Look for the entries named "Broadcast …". The main options are also in the menu under *Display Settings > Broadcast / Observer*.

---

## 12. Full keybind reference

| Key | Action | Setting name (for rebinding) |
|---|---|---|
| F1 | Help sheet on/off | BROADCAST_HELP |
| F2 | Broadcast cameras on/off | BROADCAST_TOGGLE |
| F3 | Auto-director on/off | BROADCAST_AUTO |
| F4 | Clean feed | BROADCAST_CLEAN_FEED_TOGGLE |
| F5 | Broadcast graphics | BROADCAST_GRAPHICS_TOGGLE |
| F6 | Name tags | BROADCAST_NAMES_TOGGLE |
| F7 | PiP mode (off / tactical / rival / POV) | BROADCAST_PIP_NEXT |
| F8 | Highlight marker | BROADCAST_MARKER |
| F9 | Save current camera as preset | BROADCAST_PRESET_SAVE |
| F10 | Roster | BROADCAST_ROSTER_TOGGLE |
| F11 | Operator HUD (hidden / brief / always) | BROADCAST_OPERATOR_HUD |
| F12 | Safe-area guides | BROADCAST_SAFE_AREA_TOGGLE |
| 1–9, 0 | Follow slot 1–10 | BROADCAST_PLAYER_1 … _10 |
| Keypad 1 | Chase | BROADCAST_SHOT_CHASE |
| Keypad 2 | High chase | BROADCAST_SHOT_HIGH |
| Keypad 3 | POV | BROADCAST_SHOT_POV |
| Keypad 4 | Tracking | BROADCAST_SHOT_TRACKING |
| Keypad 5 | Tactical | BROADCAST_SHOT_TACTICAL |
| Keypad 6 | Orbit | BROADCAST_SHOT_ORBIT |
| Keypad 7 | Action (all players) | BROADCAST_SHOT_ACTION |
| Keypad 8 | Free camera | BROADCAST_SHOT_FREE |
| Keypad 9 | Fixed cameras / presets (press again for the next one) | BROADCAST_SHOT_FIXED |
| Keypad 0 | Duel | BROADCAST_SHOT_DUEL |
| Keypad . | Next shot | BROADCAST_SHOT_NEXT |
| Keypad + / − | Next / previous player | BROADCAST_PLAYER_NEXT / _PREV |
| Keypad Enter | Show name card | BROADCAST_NAME_CARD |
| Keypad \* | Glide or cut between shots | BROADCAST_TRANSITION_TOGGLE |
| Keypad / | Move the PiP corner | BROADCAST_PIP_CORNER |
| Up / Down | Zoom (free camera: fly) | BROADCAST_UP / _DOWN |
| Left / Right | Previous / next player (free camera: strafe) | BROADCAST_LEFT / _RIGHT |
| Page Up / Down | Raise / lower the camera | BROADCAST_RAISE / _LOWER |
| End | Reset the shot adjustments | BROADCAST_CAMERA_RESET |
| Insert | Follow the score leader | BROADCAST_FOLLOW_LEADER |
| Delete | Follow the last killer | BROADCAST_FOLLOW_KILLER |
| Home | Spectator mode on/off (stock key) | |
| Right mouse + drag | Free camera look | |
| Mouse wheel | Free camera speed | |

Your driving keys (S D F, J K L, Space, G H B) are not used by the broadcast layout.

---

## 13. Settings reference

Type these in the console or put them in `autoexec.cfg`. Unless marked, they are saved between sessions.

**Show control**

| Setting | Default | Meaning |
|---|---|---|
| BROADCAST_CAMERAS | 1 | The broadcast camera system takes over while you spectate. |
| BROADCAST_AUTO_DIRECTOR | 0 | The auto-director runs the show. |
| BROADCAST_DIRECTOR_PICKS_SHOTS | 1 | The director also chooses shot types (0 = it only chooses players). |
| BROADCAST_CLEAN_FEED | 0 | Hide the player HUD. |
| BROADCAST_GRAPHICS | 1 | In-game broadcast graphics. |
| BROADCAST_SCORE_BUG / KILL_FEED / ROUND_BANNER | 1 | Individual graphics. |
| BROADCAST_ROSTER | 0 | Roster panel. |
| BROADCAST_LOWER_THIRD | 1 | 0 off, 1 on each new player, 2 always. |
| BROADCAST_NAME_TAGS | 1 | Name tags over cycles. |
| BROADCAST_OPERATOR_HUD | 1 | 0 hidden, 1 brief, 2 always. |
| BROADCAST_SAFE_AREA | 0 | Safe-area guides. |
| BROADCAST_TITLE | | Event name on the score bug and overlay. |
| BROADCAST_TEAM_NAMES | | Team display names separated by `;`, in team order. |

**Camera feel**

| Setting | Default | Meaning |
|---|---|---|
| BROADCAST_TRANSITION | 1 | 1 glide between shot types, 0 hard cuts. |
| BROADCAST_TRANSITION_TIME | 0.9 | Glide length in seconds. |
| BROADCAST_CUT_ON_SWITCH | 1 | Hard cut when the player changes. |
| BROADCAST_FOV | 75 | Horizontal field of view. |
| BROADCAST_SMOOTHING | 1 | How tightly cameras follow (higher is snappier, lower is floatier). |
| BROADCAST_CHASE_DISTANCE / _HEIGHT | 13 / 4.5 | Chase shot. |
| BROADCAST_HIGH_DISTANCE / _HEIGHT | 26 / 34 | High chase. |
| BROADCAST_TRACKING_DISTANCE / _HEIGHT | 15 / 3 | Tracking shot. |
| BROADCAST_ORBIT_RADIUS / _HEIGHT / _SPEED | 24 / 10 / 0.25 | Orbit shot (speed in turns per second). |
| BROADCAST_ACTION_ANGLE | 52 | Lens angle of the action shot. |
| BROADCAST_TACTICAL_TILT | 0.18 | Tilt of the tactical overview. |
| BROADCAST_FREE_SPEED | 45 | Free camera speed. |
| BROADCAST_MOUSE_SENSITIVITY | 0.0035 | Free camera mouse look. |

**Director timing**

| Setting | Default | Meaning |
|---|---|---|
| BROADCAST_DIRECTOR_MIN_SHOT | 4 | Shortest shot in seconds. |
| BROADCAST_DIRECTOR_MAX_SHOT | 14 | Longest shot before it changes for variety. |
| BROADCAST_DIRECTOR_RESUME | 10 | Seconds after your last key press before it takes over again. |
| BROADCAST_DIRECTOR_DEATH_HOLD | 1.6 | Hold on a crash before cutting to the killer. |

**Picture-in-picture and data**

| Setting | Default | Meaning |
|---|---|---|
| BROADCAST_PIP | 0 | 0 off, 1 tactical, 2 rival chase, 3 POV. |
| BROADCAST_PIP_CORNER | 1 | 0–3 (top left, top right, bottom left, bottom right). |
| BROADCAST_PIP_SIZE | 0.26 | Inset width as a share of the screen. |
| BROADCAST_HTTP_PORT | 8642 | Data feed port (0 turns it off). |
| BROADCAST_HTTP_LAN | 0 | Let other PCs on the network read the feed. |
| BROADCAST_TEXT_FILES | 0 | Write the text files for OBS. |
| BROADCAST_PRESET_1 … _4 | | Saved camera presets. |

---

## 14. Limitations and notes

- **There is no instant replay in the game.** Use the OBS replay buffer together with the F8 markers (section 9).
- The broadcast cameras only run while **you have no living cycle**. If a server forces you into play, they switch off until you die or go back to spectating.
- The tactical minimap web page shows cycle paths reconstructed from positions. The game does not export its wall data, so the paths are approximate.
- The Windows build was tested under Wine on Linux: shots, director, graphics, PiP, clean feed, data feed, markers and text files. Please check performance on your own hardware before an event.

---

## 15. What changed in the code (for developers)

Branch `broadcast` on top of `second-monitor` (v1.8).

| File | Change |
|---|---|
| `src/tron/gBroadcast.cpp/.h` (new) | The camera rig, shots, auto-director, events, graphics, PiP, data feed, markers, key actions and settings. |
| `src/tron/gBroadcastHttp.cpp/.h` (new) | Small threaded HTTP server for the JSON feed and the `broadcast/` web folder. Loopback by default; `..` paths are blocked. |
| `src/engine/eCamera.cpp/.h` | Lets an external rig drive a camera (`SetBroadcastControlled`), with a wider height clamp and no grid bounding. |
| `src/render/rConsoleGraph.cpp` | Hooks to hide console and centre text for the clean feed. |
| `src/tron/gGame.cpp` | Calls the broadcast module before and after viewport rendering and at round start and end. Hides the key overlay and perf HUD in the clean feed. |
| `src/tron/cockpit/cCockpit.cpp`, `gLogo.cpp`, `gCycle.cpp` | The cockpit, logo and name tags respect the clean feed and name-tag settings. |
| `src/tron/gArmagetron.cpp` | Input filter for free-camera mouse look; loads the first-run key layout. |
| `src/tron/gMenus.cpp` | *Display Settings > Broadcast / Observer* menu. |
| `src/win32/aa_config.h` | Separate settings folder `%APPDATA%\Armagetron Broadcast`. |
| `config/broadcast_keys.cfg` (new) | Default key layout. |
| `language/english_base.txt` | Names and help text for all the new keys, settings and menu items. |
| `broadcast/*.html` (new) | Overlay, minimap, dashboard and index pages served by the data feed. |
