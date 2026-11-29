# Eushully AGE

VNDegen runs Eushully's AGE engine ("ARCGameEngine"), SYS4 generation, on a runtime of its own,
`Packages/VNDegenKit/Sources/CAGE`, written in C from the games' files, GARbro's MIT archive and picture readers,
OpenMaidEngine's MIT opcode notes read as hints and checked against the game, and the original engine under Wine. It is
MIT licensed like the rest of the app. `docs/age-cleanroom.md` lists where each part came from.

## Test games

| Game | Engine build | Notes |
|---|---|---|
| Kamidori Alchemy Meister (English, Aroduc 1.1 patch) | `age.exe` 4.33, scripts `SYS4433`, catalog `S4IC433` | The game's first chapter, its Prologue: logos and opening movie, title, New Game options, the opening story, the tutorial battle map through the exam, the workshop hub, the city map's events (Legunua, the Church and its shop, the Arena's list, the Bar), the world map, the Yuidora Woodland map to its stage clear, the expense report, crafting a potion, the Sales, Party, Mission and Config screens, Back Log, the BGM room, Save and Load, the original's saves both ways. After that, still under the Prologue title: the Light Pink Dye event recipe, the Bar's quest events and the Quest list, Enhance (one node bought), Remodel (furniture placed), the Mine's stage list, the Arena's deployment screen, and the Sunlit Clearing map, where a third ally joins: ranged magic attacks, three-unit turns to the 40 turn limit and its defeat back to the title, saves made and loaded inside that map, and its clear through the quest's scripted fight. Then Chapter 1: its workshop and city events, a fourth ally and her attack and healing skills, the Arena's Rank E fight to its stage clear and prize, the mine's Training Ground map to its clear (portals sealed, a locked door opened with Lockpick), the Lake Shisetika stages (Western Shore, a gathering map left through the field's Withdraw; Southern Shore, a battle with a neutral unit, lost twice to its Game Over and then cleared), Chapter 1 recipes and furniture crafted, the workshop's rank conditions, and the Manor's promotion into Chapter 2. Then Chapter 2: its events, the Forest of Souls map Polluted Upstream to its clear, a unit withdrawn in the mine's Bat Tunnel map and placed again from the Deploy screen, the Arena's Rank D fight, the store and workshop expansions, a batch of new recipes and weapons, a second Enhance purchase, the free maps Mountain in the Sky and Hidden Volcano Path, and the Manor's promotion into Chapter 3. Then Chapter 3, short of its last map: its opening events, the Yuma Lake map Lake Passage and its marsh rooms to a clear at 100% control, the Ancient Ruins free map, the Deadbeat Dungeon map to its clear by turn count, a weapon equipped, a store clerk assigned, shelves stocked and settled, a quest that ran out, the store and workshop at level 4, a batch across every Alchemy tab, the Arena's Rank C fight, the Bar, Home, Alley and Church story scenes, a fifth ally joining from a world map event, character events started from the workshop room, the Rosean Mountains map Baked Clay Foothills with its neutral unit to its clear, a scene set off by a tile on a revisited Woodland map and the Withdraw button there, and the first fifteen turns of the Runic Forest Ruins map Scorched Battleground. Saves made at the hub and inside those maps load in a fresh process (on Lake Passage and Scorched Battleground the map's tile state after a load matched the state before the save, cell for cell), and Chapter 1 and Chapter 2 saves go both ways with the original |

The game is 1024x576.

## How the games are built

A game folder holds `age.exe`, `SYS4INI.BIN` (the catalog), `DATA1.ALF` to `DATA5.ALF` (plain concatenated archives),
append packs (`APPENDnn.AAI` with `APPENDnn.ALF`) and, in the English release, a `patch\` folder the patched exe reads
first. The plugin takes a folder as an AGE game when `SYS4INI.BIN` is beside `DATA1.ALF` or `age.exe`, up to one folder
down.

- **Catalog.** `SYS4INI.BIN` (`S4IC433`) holds the global bank sizes, an LZSS-packed directory of archive names and
  80-byte file records, and a trailer of engine settings (`SCREENX`, `FONT`, `SAVEVERSION`, `WHEELKEYUP` and the
  rest). Each `.AAI` (`S4AC433`) is the same directory for one append pack, addressed by its selector byte. A resource
  is a packed id: the high byte selects the catalog, the low 24 bits index its records. A file of the record's name in
  `patch\` or the game folder replaces the archived one.
- **Pictures.** AGF, an LZSS-packed BMP header and bottom-up pixels (8 or 24 bit) with an optional `ACIF` alpha
  plane. Some of the English patch's pictures are plain BMP files named `.AGF`.
- **Sound.** Ogg Vorbis and WAV in the archives; music is `BGMnnn.OGG` by number.
- **Movies.** MPEG-1 program streams with Layer II sound (logos, opening, ending) or Layer I sound (battle cut-ins).
- **Scripts.** Compiled SYS4 (`SYS4433 `): a 60-byte header with the local bank counts and three tables, then 32-bit
  words: an opcode and a fixed number of (type, value) operand pairs, then a string pool with every byte inverted.
  Operand types are immediates, inline strings, global and local integers and strings, and local references. The root
  script is catalog entry 0, `SYSTEM4.BIN`; it calls the data initialisers, the append autoruns, the logo and opening,
  and the title. The game's systems (story, battle map, workshop, menus, saving) are all scripts; the engine provides
  the script machine and its services.

## What the runtime does

- **Script machine.** 40 call frames with their own locals and 256-entry return stacks, preloaded script slots, the
  append launch queue, the scene coroutine of the hide-window button, value switches, integer queues and stacks, and
  every one of the 269 opcodes Kamidori uses.
- **Graphics.** A slot-addressed surface store and a retained object map drawn in handle order, with source
  rectangles, anchors, one-shot and cyclic scale, rotation, translation, colour and cell channels, the range transform
  the battle map's camera uses, four blend modes, render targets, queued alpha, pattern and blur transitions, and the
  legacy blocking fades and strip reveals.
- **Text.** ADV layouts that rasterise each line into the layout's surface and publish one glyph object per character
  at the configured delay, the fixed-cell aspect mode, wrapping with closing punctuation kept on the line, outline and
  shadow modes, the wait indicator, ruby, surface strings and formatted numbers, and decimal glyph styles. Fonts are the
  shared Windows substitutes (`docs/fonts.md`).
- **Input.** Logical actions from keys, mouse buttons and the wheel as the game maps them, the mouse and joystick
  callbacks, hotspots with enter, leave and click callbacks and bound keys, and the text wait's click, skip and auto.
- **Sound.** Thirteen channels (effects, music on 11, voices on 12), fades, delayed starts, routes and volumes.
- **Movies.** Through the shared MPEG-1 decoder, modal (logos and opening) or into a surface (cut-ins); the shared
  pl_mpeg decodes the cut-ins' Layer I sound (`Engines/Shared/UPSTREAM.md`).
- **History.** The native backlog records, its navigation and the History screen's renderer.

## Saves

The PC engine keeps its files in `%LOCALAPPDATA%\Eushully\神採りアルケミーマイスター\`: `SYS4REG.INI`, and in `SAVE\`
the shared profile `SAVE.DAT`, the read-text database `RT.DAT`, and numbered slots `SAVEnn.DAT` with their `SAVEnn.STH`
thumbnails. VNDegen keeps the same files in the game's data folder, `saves/` and `saves/SAVE/`, so Ludusavi backups
map both ways.

- **Container.** `S4SD`, the writer's engine version, the game id, the logical length, a time stamp, play time and
  the save version, then the payload with two CRCs, LZSS-packed and spread by a multiplier transform, with two more
  CRCs over the result.
- **Numbered slots.** Layout 3: the saved frames up to the one the game marked, as script ids with their message,
  call and return table indices; music and effect channels; the surface records; the saved prefix of each global bank;
  every retained graphics object as the engine's 0x2e4-byte record; the range transform; and the history tail.
- **Loading** clears the banks, restores the objects and sound, runs `CALLBACK_LOAD.BIN`, then starts each saved
  script from its entry so its prologue runs, and resumes it at the call or message its tables record when it reaches
  the restore opcode.
- **Profile.** `SAVE.DAT` keeps the cells the scripts store (slot titles, settings), the unlock tables of every
  resource opened (the CG and scene galleries read these), and `RT.DAT` the read flags per script message. The Save
  screen stores a slot's title, location, level, rank and money after the save opcode has run, so the profile is
  written again at the end of any frame that changed a cell, and when the app pauses the game. A game that is
  killed without a clean close keeps them.

`SYS4REG.INI` keeps the PC engine's 44 keys in its own order. VNDegen reads and writes the sound volumes and routes,
the message speed, window transparency, Auto times and read-text skip there, and leaves the other keys as it found
them; without a file it starts from the engine's registered defaults.

A slot the original wrote under Wine loads in VNDegen at the same point, and a slot VNDegen wrote loads in the
original. That was checked in the Prologue and again later: the original lists VNDegen's Chapter 1 and Chapter 2
slots with their titles and play times, loads a Chapter 1 workshop slot with the same rank, evaluation, money and
item counts, loads slots saved inside a Chapter 1 mine map and a Chapter 2 map at the same turn, and the slot it then
saved from Chapter 1 loads in VNDegen.

Under Wine the original needs a Japanese font in the prefix. Without one it stops with an error the moment the Load
screen opens, whatever the save folder holds, so a crash there says nothing about the saves.

## Known limits

- Kamidori was played by hand through its Prologue chapter, two battle maps, one craft and one shop. Three headless
  runs of random clicks, keys and wheel turns (`Engines/AGE/host`), about 18,000 inputs from the workshop and the
  Woodland map, went through the same screens, the battle map's fights and menus, saving and the title, and back.
  Later scripted runs went on through the Prologue's remaining workshop and city events and the Sunlit Clearing map,
  played to its turn limit and then cleared, through Chapter 1 (its events, the Arena's Rank E fight, the mine's
  Training Ground map to its clear, the two Lake Shisetika stages, crafting and the promotion), through Chapter 2
  (Polluted Upstream, the Bat Tunnel map with a withdrawal and a redeployment, the Arena's Rank D fight, two free
  maps, the workshop's expansions and the promotion) and through most of Chapter 3 (its opening events, Lake Passage
  to its clear, the Ancient Ruins map, the Deadbeat Dungeon map to its clear, the store's shelves and settlements,
  the level 4 expansions, the Arena's Rank C fight, the chapter's story scenes, Baked Clay Foothills to its clear,
  and fifteen turns of Scorched Battleground). None of them met a missing opcode or a script problem. Those runs
  keep long maps short by setting monsters' HP to 1 and topping up the allies' HP from outside the game; the
  scripts, skills, cut-ins, rewards and transitions run as written. Sunlit Clearing is
  won by its quest, not by its tiles: the lead unit claims the map's three gathering points, one of them in a hidden
  room, a unit finds the scene in the middle room, and the round script then starts the scripted fight that clears the
  stage. The run set one of those three claim counters by hand after the other two were claimed in play. Bat Tunnel's
  clear came from that shortcut: its boss was set to 1 HP like the other monsters, which meets the map's victory
  condition, and three tries against the boss at full strength were lost, one of them through the fall of the home
  base to the Game Over and the title. Lake Passage was not cleared in four earlier runs and then cleared on
  turn 49 of 50 at 100% control, with the party's strength, defence and HP raised from outside, the monsters at 1
  HP, and the lead unit's movement raised for the last ten turns. From the Arena's Rank C fight on the monsters
  kept their own HP and only the party was raised. The workshop's level 4 needs a material this party had not
  gathered and the chapter's story an Evaluation it had not earned; one item and the Evaluation were set by hand,
  and the expansion, the scenes and the maps they open then ran as written. No item sold in four settlements; the
  settlement script's own odds are a few percent per visitor with the clerk that was set. Scorched Battleground,
  the chapter's showdown map, was left on turn 15 of 70 with its boss not yet reached, so the promotion into
  Chapter 4 was not played. The later chapters, their battle maps and skills, the mine's remaining maps, the
  Arena's ranks above C, and the endings weren't reached; their opcodes run the paths the tested scenes confirmed
  or, where no scene reached them, follow the notes in `age-cleanroom.md`.
- The menu bar, the AGERC dialogs (version, settings, exit) and the developer menus are not there.
- Text is drawn with the shared substitute fonts through stb_truetype, so glyph shapes and some advances differ
  slightly from Windows GDI's.
- The resource-reload records of numbered saves are written empty; the game marks none in the tested scenes.

## Linux host

`Engines/AGE/host` builds `agrun`, which plays a game headless from a list of commands (`wait:ms`, `click:x,y`,
`rclick:x,y`, `move:x,y`, `key:vk`, `wheel:n`, `pages:n`, `shot:name`, `shots:every,count`, `state`) and writes PNGs;
`-` reads more commands from standard input. `AG_TRACE=op,op,...` logs those opcodes with their operands. `agplay`
plays a game in an SDL window.

`agrun` draws every frame it steps, as the app does. The animation wait starts an object's clock when the object is
first sampled, and a drawn frame samples every object, so a run that never drew took many times longer to leave a
battle than the app does. Kamidori's menus compute the item under the pointer only when the pointer has moved, so a
script moves the pointer (`move:`) before a `click:` at a place it already clicked. On the battle map a click on the
active unit's own tile stands it by at once when Standby is its only command; the Standby and Withdraw menu opens only
where there is a second command, as on the home base, so a script checks for the menu before it sends the menu's
click. A locked door opens the same way, through an Open and Cancel menu, for a unit with Lockpick. A map can hold
neutral units (the unit's side is its own value, apart from allies and monsters); losing one can be a scripted defeat,
so a script that weakens monsters leaves them alone. A script that rewrites a unit's HP does it only while the map is
idle: written during a fight, the HP bar never reaches its target and the fight doesn't end. The game brings HP back
down to the unit's maximum when the round turns over, so a value above the maximum doesn't last. In the one map where
a withdrawn unit was placed again, the Deploy button did nothing in the turn the unit left, and on the next turn it
showed the deploy tiles around the home base. Some doors are opened from the tile itself, through a Standby and Open
menu. On the world map a click selects a place and moves the view to it, and a second click at the middle of the
screen opens it, so the place a script clicked before is somewhere else on the next visit. The click goes on a
place's picture; its label is drawn to one side and can sit over a neighbour.

Control of a map goes by room. A room turns to a side when every base and unit in it belongs to that side; monsters
never turn a room and own only the tile they stand on. So a map won by control wants each room emptied and visited
once, not every tile walked. Lake Passage has seven marsh rooms that only the lead unit is offered, and entering
the last of them uncovers two more rooms. A map with many units spends a long time in the other sides' turns (two
minutes of wall time a turn on Scorched Battleground under `agrun` on the Linux VM), so a script waits on the
field's idle state and not on a fixed time. The minimap grows with the map, and a click that falls on it does
nothing. Character events start from a star over a sprite in the workshop room, and the sprites change places after
each one.
