# Retrocycles Broadcast Client v2.1 (Fortress Edition): Operator Guide

The Broadcast Client is a version of the Armagetron Advanced client built to be the **observer and production machine** for a stream or event. Version 2.0 is tuned for **Fortress** matches. It has:

- a camera system with eleven shot types, including a dedicated **FORTRESS** camera, with smooth or hard transitions;
- an auto-director that understands fortresses: it watches attacks and defences and cuts to a base that is about to fall;
- a **multiview window on your second monitor**: nine live camera tiles you can see and take to air with one key or one click;
- a clean feed that removes the player HUD but keeps a small **speed / rubber gauge**;
- an on-screen broadcast graphics package with **fortress status panels**;
- a **layout editor**: drag, resize and hide every on-screen graphic;
- picture-in-picture, highlight markers, and a live data feed for OBS, vMix, Companion or a caster's laptop;
- a full key layout that **does not need a numpad**.

### What's new in v2.1

| Request | What v2.1 does |
|---|---|
| Can't stream to OBS or Discord in full screen | Full screen is now a **borderless window** over the monitor, and the game keeps drawing when another program has focus. OBS (Game Capture or Window Capture) and Discord screen share can pick it up. Setting `BROADCAST_BORDERLESS_FULLSCREEN` (0 = old exclusive full screen). See section 0. |
| Hide the speed / rubber gauge on the tactical cam | The gauge hides itself on the shots listed in `BROADCAST_GAUGE_HIDE_ON` (default `TACTICAL`; add `FIXED`, `FORTRESS` and so on). |
| Fortress cam too bouncy | The **Z** camera is now a **still, wide** view of the whole base that does not move with the players. `BROADCAST_FORTRESS_DISTANCE` and `BROADCAST_FORTRESS_ANGLE` set how far out and how high; `BROADCAST_FORTRESS_FOLLOW 1` brings back the v2.0 moving camera. |
| PiP binds for specific angles, no cycling | **Shift + any shot letter** puts that shot in the PiP; **Ctrl + 1–9** puts that multiview tile in the PiP; **`\`** (backslash) swaps PiP and program; **-** changes the size; **F7** on/off. Every PiP shot also has its own bindable action. Section 8. |
| A graphic between rounds | A holding screen with your title, the last round's result, team standings and player scores, an optional line of text and an optional logo. Section 8b. |
| Don't swap cameras when a zone is captured | Captures no longer move the camera, the auto-director holds its shot too (`BROADCAST_CAPTURE_CUT 1` to bring it back). |
| Rubber and brake meters optional | `BROADCAST_GAUGE_RUBBER`, `BROADCAST_GAUGE_BRAKE`, `BROADCAST_GAUGE_SPEED`, `BROADCAST_GAUGE_NAME`, also in the menu. **Shift + '** steps: everything, speed + rubber, speed only. |
| Name tags in every camera | Name tags never fade out and show in every shot, the PiP, the multiview and the team view (`BROADCAST_NAME_TAGS_ALWAYS`). |
| Third monitor: wide shots of one team | The **team view** (**,** key): a wide shot of every player of one team, six at a time; **.** switches teams; **Alt + 1–9** or a click takes that player on air with the wide shot. Section 3b. |
| Customise as much as possible | Thirty-plus new settings (section 13), all new actions bindable, the most used ones in the menu. |

A profile from v2.0 gets the new keys once, automatically (BROADCAST_KEYS_VERSION 3).

### What changed from v1.0 (v2.0)

| Request | What v2.0 does |
|---|---|
| Remove the time / FPS / timestamp panel in the top right | The cockpit's clock, the Time/Fps/Timestamp table and the FPS bar are filtered out **in every mode**, whatever cockpit file is loaded. |
| No numpad on my keyboard | Every shot is on a letter key now (section 12). The keypad keys still work if a keyboard has them. A profile from v1.0 gets the new keys once, automatically. |
| Speed and rubber in clean feed (F4) | A speed / rubber / brake gauge for the watched player stays on screen in the clean feed. The **'** (apostrophe) key shows or hides it. |
| Movable widgets | The **layout editor** (**=** key, or the menu) lets you drag, resize and hide every graphic (section 6). |
| Separate from the second-monitor and key-overlay builds | v2.0 is built straight on the **smooth-fixes** branch (frame pacing and Windows performance fixes). The companion window, key overlay and perf HUD are not in it. |
| Second-monitor multiview for Fortress | Section 3. |
| Optimise for Fortress | Fortress camera, fortress panels, fortress-aware director, fortress capture events, fortress fields in the data feed. |

---

## 0. Streaming the game (OBS, Discord)

The game now runs full screen as a **borderless window** (`BROADCAST_BORDERLESS_FULLSCREEN 1`, the default). It keeps rendering when you click into OBS or Discord, so captures never freeze or go black.

- **OBS:** add a *Game Capture* source set to "Capture specific window" and pick *Armagetron Advanced*, or a *Window Capture* source with the capture method **Windows 10 (1903 and up)**. Display Capture works too.
- **Discord:** *Share Your Screen*, then pick the game window (or the whole screen).
- If a capture still shows black, set `BROADCAST_BORDERLESS_FULLSCREEN 2` (exact monitor size, no 1-pixel overhang) or run the game windowed.
- `BROADCAST_BORDERLESS_FULLSCREEN 0` restores the old exclusive full screen (best latency, but most capture tools can't see it).

The setting is also in *Display Settings > Broadcast / Observer*; it takes effect the next time the screen mode changes or the game restarts.

---

## 1. Quick start (five minutes to air)

1. Unzip the folder anywhere and run `armagetronad.exe`.
   - Settings live in `%APPDATA%\Armagetron Broadcast` (the same folder as v1.0), so your v1.0 settings carry over. Your normal game settings are not touched.
2. Join the Fortress server (or start a local game) and **become a spectator**: press **Home**, or set *Player Setup > Spectator mode* on. The broadcast cameras only take over while you have no living cycle, so you can never play with a broadcast camera by mistake.
3. Press **M** to open the **multiview** on your second monitor.
4. Choose how the show is directed:
   - press **A** (or F3) to hand it to the auto-director, or
   - take shots yourself: **1–9** takes a multiview tile, and the letter keys pick shots (section 2).
5. Press **F4** for the **clean feed**. This hides the player HUD and leaves the arena, the broadcast graphics and the speed / rubber gauge.
6. In OBS, capture the **game window** (not the multiview). Optionally add `http://127.0.0.1:8642/overlay` as a Browser Source (section 9).
7. Press **F1** at any time for the on-screen key sheet.

---

## 2. Camera shots

Every shot follows the current **target player**, except Tactical, Fixed, Free and Fortress, which are arena cameras. Shot changes **glide** (about 0.9 s) by default. Press **N** to switch between gliding and **hard cuts**. A change of player is always a cut, unless `BROADCAST_CUT_ON_SWITCH 0` is set.

| Key | Shot | What it is | When to use it |
|---|---|---|---|
| **Z** | **FORTRESS** | Raised camera on the arena side of a fortress, looking across it and framing the cycles near it. **Press Z again** for the next fortress. | Attacks on a base, last-second defences, the capture. |
| Q | **CHASE** | Low camera behind the cycle. | The main follow shot. |
| W | **HIGH CHASE** | High behind-and-above view showing the walls around the player. | The box a player is building or escaping. |
| E | **POV** | First person, wide lens. | Close calls and tight gaps. |
| R | **TRACKING** | Side-on rail camera running alongside the cycle. | Speed, grinds, races to a gap. |
| Y | **ORBIT** | Slowly circles the player. | Round winners, hero shots. |
| P | **DUEL** | Side-on view framing the target and the nearest enemy. | One-on-one showdowns. |
| U | **ACTION** | Auto-framing wide shot that keeps every living cycle in view. | Round starts, chaos. |
| T | **TACTICAL** | North-up overview of the whole arena. | Positions, analysis, both bases at once. |
| O | **FIXED** | Corner and south cameras, then your saved presets. Press again for the next one. | Establishing shots, safe fallback. |
| I | **FREE** | Free-flying camera (section 7). | Custom angles and drone moves. |
| / | next shot | Steps through the shot list. | |
| Backspace or End | reset | Resets zoom, height and free-camera speed for this shot. | |

**Adjusting a shot live** (all shots except Free): **Up / Down** zoom, **Page Up / Page Down** raise and lower. Each shot remembers its adjustment until you reset it. `BROADCAST_FORTRESS_HEIGHT` scales how high the fortress camera sits (1 = default).

Every camera keeps inside the arena rim, so a shot never ends up behind a wall.

---

## 3. Multiview on the second monitor (M)

The multiview is a vision mixer's monitor wall: a 3 × 3 grid of **nine live camera tiles** in its own window on your second monitor. Every tile is a real camera running all the time, so you can see what each shot looks like *before* you take it.

- **M** opens and closes it. It opens borderless on the first monitor the game is not on. Use `BROADCAST_MULTIVIEW_DISPLAY` to choose the monitor (0, 1, 2 …; −1 = automatic), or `BROADCAST_MULTIVIEW_WINDOWED 1` for an ordinary window (for one-monitor setups).
- **1–9** (number row) **takes tile 1–9 to air** while the multiview is open. **Shift + 1–9** follows player slot 1–9 instead.
- **Clicking a tile** takes it to air too. Focus goes straight back to the game, so your keys keep working.
- The tile on air has a **red frame and an ON AIR tally**. Each tile shows its number, its shot and who it is watching.
- Taking a tile is a clean cut to exactly what the tile was showing.

**Default tiles (built for Fortress):**

| Tile | Setting value | Shows |
|---|---|---|
| 1 | `ACTION` | Wide shot of everyone. |
| 2 | `TACTICAL` | Whole-arena overview. |
| 3 | `FORTRESS ZONE1` | The first team's fortress. |
| 4 | `FORTRESS ZONE2` | The second team's fortress. |
| 5 | `CHASE ATTACK1` | Chase on team 1's player deepest into an enemy fortress. |
| 6 | `CHASE ATTACK2` | Chase on team 2's deepest attacker. |
| 7 | `CHASE HOT1` | Chase on the player the director rates most interesting right now. |
| 8 | `HIGH HOT2` | High chase on the second most interesting player. |
| 9 | `POV TARGET` | First person of whoever is on air. |

**Changing a tile.** Each tile is set with `BROADCAST_MULTIVIEW_TILE_1` … `_9`, written as `SHOT SUBJECT`:

- SHOT: `CHASE`, `HIGH`, `POV`, `TRACKING`, `ORBIT`, `DUEL`, `ACTION`, `TACTICAL`, `FIXED`, `FREE`, `FORTRESS`.
- SUBJECT:
  - `TARGET`: whoever is on air;
  - `HOT1`, `HOT2`, …: the 1st, 2nd … most interesting player;
  - `ATTACK1`, `ATTACK2`, …: that team's player deepest into an enemy fortress;
  - `RIVAL`: the nearest enemy of whoever is on air;
  - `LEADER`: the score leader;
  - `SLOT3`: player slot 3;
  - `ZONE2`: fortress 2 (for `FORTRESS`);
  - `CAM2`: fixed camera 2 (for `FIXED`).

For example, `BROADCAST_MULTIVIEW_TILE_9 DUEL TARGET` or `BROADCAST_MULTIVIEW_TILE_8 FIXED CAM3`. Ranked tiles keep their player for at least 4 s and hold on a crash for 1.5 s, so they don't flicker.

**Performance.** Tiles refresh `BROADCAST_MULTIVIEW_FPS` times a second (20). The game draws at most `BROADCAST_MULTIVIEW_TILES_PER_FRAME` tiles (2) in each frame, so the program output stays smooth. Each tile is `BROADCAST_MULTIVIEW_TILE_WIDTH` pixels wide (640). On a slower PC, lower the fps or the tile width first.

`BROADCAST_NUMBER_KEYS` decides what the number row does: 0 always follows player slots, 1 always takes tiles, 2 (default) takes tiles while the multiview is open.

---

## 3b. Team view on the third monitor (,)

**,** opens the team view on the first monitor that neither the game nor the multiview uses (`BROADCAST_TEAMVIEW_DISPLAY` picks one by number). It shows a **wide shot of every player of one team**: six tiles in a 3 × 2 grid (3 × 3 when a team has more than six players), under a bar with the team name, players alive, score and how much of the team's fortress has been taken.

| Do this | To |
|---|---|
| **.** (Shift + **.** goes back), or click the top bar, or right-click | Show the next team |
| **Alt + 1–9**, or click a tile | Put that player on air with exactly the team view's wide shot (red ON AIR tally) |
| **,** | Close the team view |

Tiles show the player's number, name (in team colour), speed and DEREZZED when they are out. The team order stays the same all match (alphabetical), so "team 1" is always the same team.

Settings: `BROADCAST_TEAMVIEW_SHOT` (default `HIGH`; also CHASE, POV, TRACKING, ORBIT, DUEL), `BROADCAST_TEAMVIEW_ZOOM` (1.5: how much wider than the program shot), `BROADCAST_TEAMVIEW_FOV`, `BROADCAST_TEAMVIEW_FPS`, `BROADCAST_TEAMVIEW_TILE_WIDTH`, `BROADCAST_TEAMVIEW_TILES_PER_FRAME`, `BROADCAST_TEAMVIEW_TAKE_SHOT` (0: Alt + number only switches the player and keeps your shot), `BROADCAST_TEAMVIEW_WINDOWED`, `BROADCAST_TEAMVIEW_TEAM`.

The team view costs frame time the same way the multiview does (six more cameras). If the game slows down, lower `BROADCAST_TEAMVIEW_FPS` or the multiview's.

---

## 4. Fortress features

The client finds each team's fortress from the zones the server sends, by their team colour. It works out how far each one has been taken from how fast the zone spins (the server speeds a fortress up as it is conquered).

- **Fortress status panels**, under the score bug: one per fortress, in the team colour, with a conquest bar and a state:
  - **SECURE**: nobody is taking it;
  - **UNDER ATTACK ×N**: N enemies are inside;
  - **RECOVERING**: partly taken, but the attackers have left;
  - **TAKEN**: it fell.
- **Capture banner**: "TEAM GOLD TAKES TEAM RED'S FORTRESS" when a fortress falls, logged as a `fortress_taken` event.
- **Auto-director**:
  - rates players by how deep they are into an enemy fortress and how close they are to defending their own;
  - uses the FORTRESS shot near a base;
  - **cuts to a fortress that is over 45 % taken with enemies inside**, whatever it was showing;
  - leaves a quiet fortress after 7 s;
  - ends the round on the team that took the fortress.
- **Data feed**: `state.json` has `fortress` (true or false) and `zones`, and the text files include `teamN_fortress.txt` (section 9).
- `/minimap` draws each fortress in its team colour with a red conquest arc.

The fortress panels need a server running the Fortress game mode. On other modes they simply don't appear, and the FORTRESS shot falls back to ACTION.

---

## 5. Choosing who to watch

| Key | Action |
|---|---|
| **1 … 9, 0** | Follow player slot 1–10 (or take a multiview tile while the multiview is open; Shift swaps). Slots are fixed for the match, ordered by team, and shown on the roster (F10). |
| **[ / ]** | Previous / next player. |
| **Left / Right** | Previous / next living player. |
| **C** (or Insert) | Follow the score leader. |
| **X** (or Delete) | Follow whoever got the last kill. |
| **V** | Show the name card for the current player again. |

When the player you follow dies, the camera holds on the crash for about 2.5 s, then moves to the killer.

---

## 6. Clean feed, graphics and the layout editor

| Key | Toggle |
|---|---|
| **F4** | **Clean feed.** Hides the player HUD: cockpit, chat, console, centre messages and logo. The speed / rubber gauge stays. |
| **'** | Speed / rubber / brake gauge on or off. |
| **F5** | Broadcast graphics on or off (turn off when the browser overlay draws them). |
| **F6** | Name tags above the cycles. |
| **F10** | Roster. |
| **F11** | Operator HUD: hidden, brief (default), always. |
| **F12** | Safe-area guides (operator only; turn off before going live). |
| **=** | Layout editor. |

**On-screen graphics** (1080p reference, scaled to any resolution):

- **Score bug** (top centre): both team names, scores, alive pips, the event title and the round clock.
- **Fortress status** (under the score bug): section 4.
- **Kill feed** (top right).
- **Name card** (lower third): name, team, score and speed. `BROADCAST_LOWER_THIRD 0/1/2` is off / each cut / always.
- **Round banner**: round winners and fortress captures.
- **Speed / rubber gauge** (bottom centre): the watched player's name, a speed dial, a rubber bar (it turns red as rubber runs out) and a brake bar.
- **Roster** (F10) and **picture-in-picture** (F7).

### Layout editor

Press **=**, or open *Display Settings > Broadcast / Observer > Edit on-screen layout*. Every graphic shows a labelled outline, with sample content where nothing is live.

| Control | Action |
|---|---|
| Left mouse drag | Move a widget. |
| Mouse wheel, or + / − | Resize the selected widget. |
| Right click, or H | Hide or show the selected widget. |
| Tab | Select the next widget. |
| Arrows | Nudge 1 px (Shift: 10 px). |
| R | Put the selected widget back in its default place and size. |
| Enter | Save and close. |
| Esc | Cancel all changes. |

Positions are stored as fractions of the screen, so a layout works at any resolution. They are saved in `BROADCAST_LAYOUT_SCOREBUG`, `_FORTRESS`, `_KILLFEED`, `_NAMECARD`, `_ROSTER`, `_BANNER`, `_GAUGE` and `_PIP`, as `x y scale`. An empty value means the default place.

Set the event and team names in the console (or `autoexec.cfg`):

```
BROADCAST_TITLE Fortress Cup
BROADCAST_TEAM_NAMES Red Dragons;Gold Rush
```

---

## 7. Free camera and saved presets

Press **I**, then:

- **Up / Down**: fly forward and back.
- **Left / Right**: strafe.
- **Page Up / Page Down**: rise and sink.
- **Right mouse button + drag**: look around.
- **Mouse wheel**: flying speed.

**Presets.** Frame a shot and press **F9** to store it in the next preset slot (1–4). Presets come after the built-in fixed cameras on **O**, and can be used in multiview tiles as `FIXED CAM5` and up. Save a set of angles on each fortress map before the show.

---

## 8. Picture-in-picture

The PiP can show **any shot of any player, any fortress, any fixed camera, or a copy of any multiview tile**, picked directly, no cycling.

| Do this | To |
|---|---|
| **F7** | PiP on / off |
| **Shift + a shot letter** (Q W E R T Y U O P Z) | Put that shot in the PiP. The same again turns the PiP off; for **Z** it steps through the fortresses and for **O** through the fixed cameras. |
| **Ctrl + 1–9** (or Ctrl + click a multiview tile) | Mirror that multiview tile in the PiP (same again: off) |
| **`\`** (backslash) | Swap: the PiP's camera goes on air, the program's camera goes into the PiP |
| **-** | PiP size (steps through `BROADCAST_PIP_SIZES`) |
| **;** | Move the PiP to the next corner (or drag it in the layout editor) |
| **Shift + [ / ]** | The PiP follows the previous / next player |
| **Shift + F7** | Step through your PiP presets (`BROADCAST_PIP_CYCLE`) |

Player shots in the PiP follow `BROADCAST_PIP_SUBJECT` (default `RIVAL`, the nearest enemy of the player on air). Use `TARGET` to watch the same player from a second angle, `LEADER`, `HOT1`, `ATTACK1`, `SLOT3` and so on, exactly like the multiview tiles.

You can also set the PiP directly with `BROADCAST_PIP_SOURCE` (for example `POV TARGET`, `FORTRESS ZONE2`, `FIXED CAM3`, `TILE 4`), and every PiP choice has its own bindable action in Global Keyboard Configuration: `BROADCAST_PIP_SHOT_CHASE` … `_FORTRESS`, `BROADCAST_PIP_TILE_1` … `_9`, `BROADCAST_PIP_TOGGLE`, `BROADCAST_PIP_SWAP`, `BROADCAST_PIP_SIZE`, `BROADCAST_PIP_NEXT` / `_PREV`, `BROADCAST_PIP_PLAYER_NEXT` / `_PREV`. Set `BROADCAST_PIP_SHIFT_KEYS 0` if you want Shift + letters left alone.

---

## 8b. Between rounds

Instead of a black screen, the time between rounds shows a holding graphic: your title, **NEXT ROUND STARTING**, the last round's result and fortress captures, the team standings with each player's score, and an optional line of text and logo.

| Setting | Default | Meaning |
|---|---|---|
| BROADCAST_INTERMISSION | 1 | The graphic on or off (also in the menu). |
| BROADCAST_INTERMISSION_TITLE | empty | Title; empty uses `BROADCAST_TITLE`. |
| BROADCAST_INTERMISSION_TEXT | empty | A line at the bottom: sponsor, socials, next match. |
| BROADCAST_INTERMISSION_IMAGE | empty | A PNG or JPG shown above the title, relative to the game's folder or your settings folder, for example `textures/logo.png`. |
| BROADCAST_INTERMISSION_STANDINGS | 1 | The standings boxes. |

It shows while you spectate (or were running the broadcast cameras in the last minute), so it never appears for a player in the middle of a match.

---

## 9. Data feed for OBS, vMix, Companion and casters

The game serves **http://127.0.0.1:8642** (`BROADCAST_HTTP_PORT`). It listens on your own PC only. Set `BROADCAST_HTTP_LAN 1` and allow the port in Windows Firewall to let other PCs read it.

| URL | What it is |
|---|---|
| `/overlay` | Transparent 1920×1080 graphics package for a Browser Source. Options: `?roster=1`, `?scorebug=0`, `?killfeed=0`, `?lower=0`, `?title=…`, `?accent=ff3366`. Turn the in-game graphics off (F5) when you use it. |
| `/minimap` | Live tactical map with cycle paths and fortresses. Options: `?trail=0`, `?names=0`, `?bg=0`. |
| `/dashboard` | Producer and caster dashboard. |
| `/state.json` | Live game state, 10 times a second. |
| `/events.json` | The last 60 events. |

`state.json` contains:

- `title`, `gameTime`, `clock`, `round`, `mode`, `alive`, `roundDecided`;
- `camera`: active, shot, auto, target, targetSlot;
- `arena`;
- `teams`;
- `players`;
- **new:** `fortress` (true or false);
- **new:** `zones`, one entry per fortress, each with `team`, `color`, `x`, `y`, `radius`, `conquest` (0–1), `enemiesInside` and `ownersInside`.

Event types are `kill`, `death`, `round_start`, `round_end`, `marker`, and **`fortress_taken`** (new).

**Text files** (`BROADCAST_TEXT_FILES 1`) are written to `%APPDATA%\Armagetron Broadcast\var\broadcast\`:

- `title.txt`, `clock.txt`, `target.txt`, `shot.txt`, `alive.txt`, `leader.txt`;
- for each team: `teamN_name.txt`, `teamN_score.txt`, and **`teamN_fortress.txt`** (new: how far that team's fortress has been taken, such as `35%`).

---

## 10. Highlights and replays (F8)

There is no instant replay in the game, so use the OBS replay buffer:

1. Enable *Settings > Output > Replay Buffer* in OBS.
2. Bind "Save Replay" to **F8** in OBS hotkeys.
3. Press **F8** in the game: OBS saves the clip, and the game writes a marker line to `var\broadcast\markers.csv` and to the dashboard.

---

## 11. A suggested Fortress production setup

| Screen | What is on it |
|---|---|
| **Main monitor** | The game in clean feed (F4). This is the program; OBS captures it. |
| **Second monitor** | The multiview (M). Watch all nine shots and take them with 1–9 or a click. |
| **Tablet or laptop** | `/dashboard` for casters (`BROADCAST_HTTP_LAN 1`). |

A typical way to call a Fortress round:

1. Open on **1** (ACTION) or **2** (TACTICAL) to show both bases.
2. Follow the attack building on **5** / **6** (each team's lead attacker).
3. As a base comes under attack, its panel turns **UNDER ATTACK**: take **3** or **4** (that fortress) for the push.
4. Use **7** / **9** for the duel or the save.
5. On the capture, stay on the fortress for the banner, then **Y** (orbit) on the winners.

Or press **A** and let the auto-director call it, stepping in with 1–9 when you see something coming. The director gives control back after `BROADCAST_DIRECTOR_RESUME` seconds (10) without a key press.

**Pre-show checklist**

- [ ] Spectator mode on (Home), camera on (F2), clean feed on (F4).
- [ ] Multiview open on the second monitor (M) and the tiles you want set.
- [ ] `BROADCAST_TITLE` and `BROADCAST_TEAM_NAMES` set.
- [ ] Layout checked in the editor (=), and the gauge on or off (') as you want it.
- [ ] Graphics: in-game (F5 on) **or** browser overlay (F5 off), not both.
- [ ] Safe-area guides off (F12), operator HUD brief or hidden (F11).
- [ ] OBS replay buffer bound to F8.

---

## 12. Full keybind reference (no numpad needed)

| Key | Action | Bind name |
|---|---|---|
| F1 | Help sheet | BROADCAST_HELP |
| F2 | Broadcast cameras on/off | BROADCAST_TOGGLE |
| F3 or **A** | Auto-director on/off | BROADCAST_AUTO |
| F4 | Clean feed | BROADCAST_CLEAN_FEED_TOGGLE |
| F5 | Broadcast graphics | BROADCAST_GRAPHICS_TOGGLE |
| F6 | Name tags | BROADCAST_NAMES_TOGGLE |
| F7 | PiP on/off (Shift: next PiP preset) | BROADCAST_PIP_TOGGLE |
| F8 | Highlight marker | BROADCAST_MARKER |
| F9 | Save camera preset | BROADCAST_PRESET_SAVE |
| F10 | Roster | BROADCAST_ROSTER_TOGGLE |
| F11 | Operator HUD | BROADCAST_OPERATOR_HUD |
| F12 | Safe-area guides | BROADCAST_SAFE_AREA_TOGGLE |
| **M** | Multiview on/off | BROADCAST_MULTIVIEW |
| **=** | Layout editor | BROADCAST_LAYOUT_EDITOR |
| **'** | Gauge on/off (Shift: everything / speed + rubber / speed only) | BROADCAST_GAUGE_TOGGLE |
| **,** | Team view on/off (third monitor) | BROADCAST_TEAMVIEW |
| **.** | Team view: next team (Shift: previous) | BROADCAST_TEAMVIEW_NEXT_TEAM |
| Alt + 1–9 | Take team view player 1–9 | BROADCAST_TEAMVIEW_TAKE_1 … _9 |
| **`\`** (backslash) | Swap PiP and program | BROADCAST_PIP_SWAP |
| **-** | PiP size | BROADCAST_PIP_SIZE |
| Shift + shot letter | That shot in the PiP | BROADCAST_PIP_SHOT_… |
| Ctrl + 1–9 | That multiview tile in the PiP | BROADCAST_PIP_TILE_1 … _9 |
| Shift + [ / ] | PiP previous / next player | BROADCAST_PIP_PLAYER_PREV / _NEXT |
| (unbound) | Rubber meter, brake meter, speed dial on/off | BROADCAST_GAUGE_RUBBER_TOGGLE, _BRAKE_TOGGLE, _SPEED_TOGGLE |
| (unbound) | Cut after captures on/off | BROADCAST_CAPTURE_CUT_TOGGLE |
| (unbound) | Fortress cam: still or following | BROADCAST_FORTRESS_FOLLOW_TOGGLE |
| 1–9, 0 | Follow slot 1–10, or take tile 1–9 while the multiview is open (Shift swaps) | BROADCAST_PLAYER_1 … _10 |
| **Z** | Fortress (again: next fortress) | BROADCAST_SHOT_FORTRESS |
| Q | Chase | BROADCAST_SHOT_CHASE |
| W | High chase | BROADCAST_SHOT_HIGH |
| E | POV | BROADCAST_SHOT_POV |
| R | Tracking | BROADCAST_SHOT_TRACKING |
| T | Tactical | BROADCAST_SHOT_TACTICAL |
| Y | Orbit | BROADCAST_SHOT_ORBIT |
| U | Action | BROADCAST_SHOT_ACTION |
| I | Free camera | BROADCAST_SHOT_FREE |
| O | Fixed cameras / presets | BROADCAST_SHOT_FIXED |
| P | Duel | BROADCAST_SHOT_DUEL |
| / | Next shot | BROADCAST_SHOT_NEXT |
| N | Glide or cut | BROADCAST_TRANSITION_TOGGLE |
| [ / ] | Previous / next player | BROADCAST_PLAYER_PREV / _NEXT |
| C | Follow the score leader | BROADCAST_FOLLOW_LEADER |
| X | Follow the last killer | BROADCAST_FOLLOW_KILLER |
| V | Show name card | BROADCAST_NAME_CARD |
| ; | Move the PiP corner | BROADCAST_PIP_CORNER |
| Backspace / End | Reset the shot | BROADCAST_CAMERA_RESET |
| Up / Down | Zoom (free camera: fly) | BROADCAST_UP / _DOWN |
| Left / Right | Previous / next player (free camera: strafe) | BROADCAST_LEFT / _RIGHT |
| Page Up / Down | Raise / lower | BROADCAST_RAISE / _LOWER |
| Insert / Delete | Leader / last killer | |
| Home | Spectator mode (stock key) | |
| Keypad keys | Same as v1.0, for keyboards that have them | |

Your driving keys (S D F, J K L, Space, G H B) are not used by the broadcast layout.

Shift, Ctrl and Alt only change what a broadcast key does; they are not bound to anything themselves.

**Restoring the layout.** A fresh profile, or one from v1.0 or v2.0, gets this layout automatically on the next start. To load it again later, type `INCLUDE broadcast_keys.cfg` in the console, or set `BROADCAST_KEYS_VERSION 0` and restart.

---

## 13. Settings reference

The v1.0 settings are unchanged (title, team names, camera feel, director timing, PiP, HTTP port and so on). New in v2.0:

| Setting | Default | Meaning |
|---|---|---|
| BROADCAST_GAUGE | 1 | Speed / rubber / brake gauge. |
| BROADCAST_FORTRESS_STATUS | 1 | Fortress panels under the score bug. |
| BROADCAST_FORTRESS_HEIGHT | 1 | Height factor of the fortress camera. |
| BROADCAST_MULTIVIEW | 0 | Multiview window open. |
| BROADCAST_MULTIVIEW_DISPLAY | −1 | Monitor for the multiview (−1 = first one the game is not on). |
| BROADCAST_MULTIVIEW_WINDOWED | 0 | Ordinary window instead of borderless full screen. |
| BROADCAST_MULTIVIEW_FPS | 20 | Tile refreshes per second. |
| BROADCAST_MULTIVIEW_TILE_WIDTH | 640 | Tile width in pixels (16:9). |
| BROADCAST_MULTIVIEW_TILES_PER_FRAME | 2 | Most tiles drawn in one game frame. |
| BROADCAST_MULTIVIEW_TILE_1 … _9 | see section 3 | Tile shots. |
| BROADCAST_NUMBER_KEYS | 2 | 0 slots, 1 tiles, 2 tiles while the multiview is open. |
| BROADCAST_LAYOUT_… | empty | Widget placements from the layout editor. |
| BROADCAST_KEYS_VERSION | 3 | Key layout version the profile has received. |

New in v2.1:

| Setting | Default | Meaning |
|---|---|---|
| BROADCAST_BORDERLESS_FULLSCREEN | 1 | 0 exclusive full screen, 1 borderless (capture friendly), 2 borderless exact size. |
| BROADCAST_GAUGE_HIDE_ON | TACTICAL | Shots on which the gauge hides itself (space separated). Empty: never. |
| BROADCAST_GAUGE_SPEED / _RUBBER / _BRAKE / _NAME | 1 | Parts of the gauge. |
| BROADCAST_FORTRESS_FOLLOW | 0 | 0 still wide fortress view, 1 follows the fight (v2.0). |
| BROADCAST_FORTRESS_DISTANCE | 1.25 | How far out the still fortress view is (1 = the base fills the frame). |
| BROADCAST_FORTRESS_ANGLE | 50 | Height of the still fortress view, in degrees. |
| BROADCAST_NAME_TAGS_ALWAYS | 1 | Name tags never fade and show in every camera. |
| BROADCAST_CAPTURE_CUT | 0 | Let the cameras change by themselves when a fortress falls. |
| BROADCAST_FOLLOW_ON_DEATH | 1 | When the watched player dies, move to the killer (never right after a capture unless CAPTURE_CUT is on). |
| BROADCAST_DIRECTOR_FORTRESS_ALARM | 1 | The auto-director cuts to a fortress about to fall. |
| BROADCAST_PIP_SOURCE | TACTICAL | What the PiP shows (section 8). |
| BROADCAST_PIP_SUBJECT | RIVAL | Who player shots in the PiP follow. |
| BROADCAST_PIP_CYCLE | TACTICAL;CHASE RIVAL;POV TARGET;FORTRESS ZONE1;FORTRESS ZONE2;ACTION | Shift + F7 presets. |
| BROADCAST_PIP_SIZES | 0.2 0.26 0.34 | Sizes for the **-** key (fraction of the screen width). |
| BROADCAST_PIP_SHIFT_KEYS | 1 | Shift + shot letter goes to the PiP. |
| BROADCAST_INTERMISSION… | | Section 8b. |
| BROADCAST_TEAMVIEW… | | Section 3b. |

All of the main options are also in *Display Settings > Broadcast / Observer*.

---

## 14. Limitations and notes

- **v2.1 testing** (Wine on Linux, Fortress map, three AI teams): borderless full screen, gauge hidden on tactical, still fortress camera, Shift + letter PiP shots, PiP swap and size, name tags in every camera, the team view (window, team switching, Alt + number takes, ON AIR tally) and the between-rounds graphic with a logo all worked. Clicks in the team view and multiview windows, and capture in OBS / Discord, need a check on your Windows PC with real monitors.

- The fortress panels read the zones' colours and spin, because the server does not send fortress ownership directly. If a server gives zones colours that are not team colours, the client gives each zone to the team whose players start nearest to it.
- With more teams than fortresses, the server may give two zones to the same team. The panels then show the zones under the team the server chose.
- The multiview draws each tile on the game's own graphics card, so it costs some frame time. The per-frame limit keeps this bounded, but check performance on your PC before an event.
- There is no instant replay in the game; use the OBS replay buffer with F8.
- Tested under Wine on Linux with a Fortress map and AI teams:
  - the clock and FPS panel are gone;
  - the gauge shows in the clean feed;
  - fortress status and capture banners work;
  - the multiview shows nine live tiles, number keys take them, and the ON AIR tally follows;
  - the layout editor drags, resizes and saves;
  - the game exits cleanly with the multiview open.

  **Clicking a tile could not be tested there**, because the test screen has a single monitor with the game covering it. It needs a quick check on your two-monitor setup.

---

## 15. What changed in the code (for developers)

Branch `broadcast-fortress`, built on `smooth-fixes`. It does not include the second-monitor companion, key overlay or perf HUD.

| File | Change |
|---|---|
| `src/tron/gBroadcast.cpp/.h` | Camera rig and shots (plus FORTRESS); auto-director (fortress-aware); events; graphics, with transformable widgets and a layout editor; speed / rubber gauge; fortress detection and panels; multiview tiles; data feed; key actions; settings. |
| `src/tron/gMultiview.cpp/.h` (new) | v2.1: any number of presenter windows (multiview and team view). The second-monitor window: shared RGBA canvas, worker thread with its own GL context, letterboxed presentation, focus handling, mouse mapping. |
| `src/tron/gBroadcastHttp.cpp/.h` | HTTP server for the data feed (as v1.0). |
| `src/tron/cockpit/cCockpit.cpp` | Filters out clock and FPS widgets at load time; falls back to the stock cockpit; clean feed. |
| `src/render/rFont.cpp` | Raw text helpers used by the graphics. |
| `src/tron/gArmagetron.cpp` | Input filter (editor, multiview clicks, free camera); key layout on first run and once after upgrading; closes the multiview before the game window. |
| `src/tron/gGame.cpp` | Calls into the broadcast module around rendering and rounds; v2.1 draws the between-rounds graphic where the screen used to be cleared to black. |
| `src/render/rScreen.cpp/.h` | v2.1: borderless full screen and rendering without focus, for OBS / Discord capture. |
| `src/tron/gMenus.cpp` | Broadcast menu, including multiview, gauge, fortress and layout editor items. |
| `src/engine/eCamera.cpp/.h`, `rConsoleGraph.cpp`, `gLogo.cpp`, `gCycle.cpp` | As v1.0. |
| `src/win32/aa_config.h` | Settings folder `%APPDATA%\Armagetron Broadcast`. |
| `config/broadcast_keys.cfg` | No-numpad key layout. |
| `language/english_base.txt` | Text for all keys, settings and menu items. |
| `broadcast/*.html` | Overlay, dashboard and minimap (the minimap now draws fortresses). |
