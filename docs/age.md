# Eushully AGE

VNDegen runs Eushully's AGE engine ("ARCGameEngine"), SYS4 generation, on a runtime of its own,
`Packages/VNDegenKit/Sources/CAGE`, written in C from the games' files, GARbro's MIT archive and picture readers,
OpenMaidEngine's MIT opcode notes read as hints and checked against the game, and the original engine under Wine. It is
MIT licensed like the rest of the app. `docs/age-cleanroom.md` lists where each part came from.

## Test games

| Game | Engine build | Notes |
|---|---|---|
| Kamidori Alchemy Meister (English, Aroduc 1.1 patch) | `age.exe` 4.33, scripts `SYS4433`, catalog `S4IC433` | The game's first chapter, its Prologue: logos and opening movie, title, New Game options, the opening story, the tutorial battle map through the exam, the workshop hub, the city map's events (Legunua, the Church and its shop, the Arena's list, the Bar), the world map, the Yuidora Woodland map to its stage clear, the expense report, crafting a potion, the Sales, Party, Mission and Config screens, Back Log, the BGM room, Save and Load, the original's saves both ways. After that, still under the Prologue title: the Light Pink Dye event recipe, the Bar's quest events and the Quest list, Enhance (one node bought), Remodel (furniture placed), the Mine's stage list, the Arena's deployment screen, and the Sunlit Clearing map, where a third ally joins: ranged magic attacks, three-unit turns to the 40 turn limit and its defeat back to the title, saves made and loaded inside that map, and its clear through the quest's scripted fight. Then Chapter 1: its workshop and city events, a fourth ally and her attack and healing skills, the Arena's Rank E fight to its stage clear and prize, the mine's Training Ground map to its clear (portals sealed, a locked door opened with Lockpick), the Lake Shisetika stages (Western Shore, a gathering map left through the field's Withdraw; Southern Shore, a battle with a neutral unit, lost twice to its Game Over and then cleared), Chapter 1 recipes and furniture crafted, the workshop's rank conditions, and the Manor's promotion into Chapter 2. Then Chapter 2: its events, the Forest of Souls map Polluted Upstream to its clear, a unit withdrawn in the mine's Bat Tunnel map and placed again from the Deploy screen, the Arena's Rank D fight, the store and workshop expansions, a batch of new recipes and weapons, a second Enhance purchase, the free maps Mountain in the Sky and Hidden Volcano Path, and the Manor's promotion into Chapter 3. Then Chapter 3: its opening events, the Yuma Lake map Lake Passage and its marsh rooms to a clear at 100% control, the Ancient Ruins free map, the Deadbeat Dungeon map to its clear by turn count, a weapon equipped, a store clerk assigned, shelves stocked and settled, a quest that ran out, the store and workshop at level 4, a batch across every Alchemy tab, the Arena's Rank C fight, the Bar, Home, Alley and Church story scenes, a fifth ally joining from a world map event, character events started from the workshop room, the Rosean Mountains map Baked Clay Foothills with its neutral unit to its clear, a scene set off by a tile on a revisited Woodland map and the Withdraw button there, and the Runic Forest Ruins map Scorched Battleground to its clear: event tiles that open its blockaded doors, monster portals sealed to open the last door, and the Reaper defeated with a ranged skill picked in the battle preview. Then the clear scene of the route the save is on and the Manor's promotion into Chapter 4. Then the start of Chapter 4: its opening events, the store and workshop at level 5, a batch of new recipes, the Bar and Arena events, and the new area's free map Jungle Tribeland to its clear at the turn limit. Then the rest of Chapter 4: another character event, the Arena's Rank B fight, gathering maps left through Withdraw with their harvest points claimed (Spiritual Woods twice, Peaceful Grounds), the second new area's free map Blockaded Area to its clear, an event recipe crafted from the gathered materials, the one-unit night map where a mare has to be caught before she reaches the exit (lost four times to its return to the city, then won), the mare joining as a sixth ally, two quest items crafted and handed over, the story map Prayer Grounds with its two preset units to its clear, and the Manor's promotion into Chapter 5. Then the start of Chapter 5: its hub and city events, the level 6 expansion prompts, a batch of recipes, and the new area's free map Monster Nest with six units to its clear at 100% control. Then the rest of Chapter 5: the Arena's Rank A fight and the one-unit fights of its Special tab (Ranks E to B, one of them with the unit charmed and the turn ended from the turn panel), the second new area's free map Stream Cave to its clear, excavation visits for the stone and clay of the level 6 expansions (Hidden Volcano Path, Underground Lake, the mine's Sediment Corridor), the store and workshop at level 6, an event recipe whose hand-over brings a seventh ally, an escort map offered as a choice at the city gate (lost once to its Game Over when a merchant fell, then cleared), the story maps Lake of Souls and Divergent River to their clears, the second with enemy portals to seal, a second event recipe and the scenes it opens, and the Manor's promotion into Chapter 6. Then the start of Chapter 6: its hub and city events, the store at level 7, a batch of new recipes with a Synthesis Rank up, a second escort map (lost once, then left unfinished after one of its two merchants got out), and the new area's free map Wartorn Ruins to its clear at the turn limit. Then the rest of Chapter 6: an event recipe that starts a character event in which an ally changes form, the workshop at level 7, a second event recipe and its hand-over, the Arena's three tournament fights with two units each, the story scenes they open, the mine's promotion exam map with its three challenges (chests opened and closed from the tile's menu, an enemy that only one ally's own skill defeats, six monsters killed together by an area skill aimed from the caster's tile) to its clear, and the Manor's promotion into Chapter 7. Then Chapter 7: its hub and city events, a batch of new recipes, its story map Unexplored Ruins, whose rooms are joined by Teleport Gates, to its clear, a second story map (Mausoleum) to its scripted clear, the escort map Road to Phema Mountains to its clear, materials refined in Alchemy, store sales over passed days, the store's and workshop's level 8, and the Manor's promotion into Chapter 8. Then Chapter 8: its hub, city and gate events, a character event, the store's and workshop's level 9, the Arena's Rank S fight, and the Manor's promotion into Chapter 9. Then Chapter 9 on Emelita's route: its Manor, Bar, Plaza and Alley scenes, Santaria, the story map Sealed Cave (a sealed gate that opens once its two guardians fall) to its clear, the defence of Yuidora (capture all rally points) and Yuidora Gate (control the northern area) to their clears, the final battle on Yuidora Outskirts (lost once to its Game Over, then won), the ending movie with its credits, Emelita's epilogue, the clear data, the title's Extra Stories, and a New Game+ with levels and party members inherited. Saves made at the hub and inside those maps load in a fresh process (on Lake Passage and Scorched Battleground the map's tile state after a load matched the state before the save, cell for cell), and Chapter 1, Chapter 2, Chapter 4, Chapter 5, Chapter 6, Chapter 7 and Chapter 8 saves and the clear data go both ways with the original |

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
  every one of the 269 opcodes Kamidori uses. The restart opcode (0x09), which the game clear, the Game Over scene,
  the menu's Return to title and the Extra Stories use, clears the display objects and the range transform before
  it runs `SYSTEM4.BIN` again, as the original's title shows; the title script draws only its own handles, so a fade
  cover left from the scene before would hide it.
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
  The button poll reports the buttons held at that moment. A press that began and ended between two polls of a loop
  that is running is reported once, so a tap shorter than a frame is not lost. A press that ended while no script
  was polling (more than 200 ms since the last poll) is dropped, as the original drops it. On Unexplored Ruins a
  click made during the enemy phase did nothing in the original, and a button still held when the player's turn
  began was taken as a click on its release. Before this VNDegen kept such a click and moved the next unit with it
  when the player's turn came, about ten seconds later.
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
saved from Chapter 1 loads in VNDegen. A Chapter 4 workshop slot went both ways the same way, and a slot VNDegen saved
inside Scorched Battleground gave the original the same battle preview numbers, the same battle result and the same
level up panel as VNDegen. A Chapter 5 workshop slot went both ways too, and a slot saved on the first turn of the
Chapter 4 night map opened in the original on the same turn with the same single move tile. A Chapter 6 workshop slot
went both ways with the same rank, evaluation, money, levels and item count on both sides. A slot saved in an Arena
fight on a turn where the only unit was charmed opened in the original on that turn with the unit marked Done; the
original waited there as VNDegen does, its own help text points at the turn panel as the way to advance the turn, and
a click on the panel started the enemy's turn. A Chapter 7 workshop slot went both ways with the same rank,
evaluation, money, levels, item count and mission list on both sides. A slot saved on a Chapter 7 map beside a
Teleport Gate opened in the original on the same turn with the same move tiles; a move onto the gate opened the same
Standby and Teleport menu there as in VNDegen, and Teleport put the unit on the paired gate and uncovered its room on
both. A Chapter 8 workshop slot went both ways with the same rank, evaluation, money, levels, sales income, item count
and mission list on both sides. After the game clear, the original read VNDegen's `SAVE.DAT` and showed the same
title with Extra Stories and the same Extra Stories opening; a Chapter 9 workshop slot it then saved, with its
`SAVE.DAT`, loads in VNDegen with the same rank, evaluation, money and levels, and VNDegen's title shows Extra Stories
from that file. A slot saved on the first turn of Sealed Cave opened in the original with the same turn-start view as
in VNDegen, the camera off the party over an unlit part of the map.

The original does not write a slot's summary (title, location, evaluation, money) into `SAVE.DAT` with the slot: a
few minutes after a save, when it was killed, the file still held the summary of what the slot held before. Its own
Load list then shows the new slot with that old summary, and VNDegen reading that `SAVE.DAT` shows the same. In a
later round the original wrote `SAVE.DAT` in the same second as the slot, so when it writes the file is not settled.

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
  and Scorched Battleground to its clear), through the promotion into Chapter 4 and through that chapter's start
  (its events, the level 5 expansions, a batch of recipes, and the free map Jungle Tribeland to its clear at 40
  turns), through the rest of Chapter 4 (the Arena's Rank B fight, three gathering visits, Blockaded Area, the
  night map with the mare, Prayer Grounds and the promotion), through the start of Chapter 5 (its events, a
  batch of recipes and the free map Monster Nest), through the rest of Chapter 5 (five Arena fights, Stream Cave,
  three excavation visits, the level 6 expansions, an escort map, Lake of Souls, Divergent River and the promotion),
  through the start of Chapter 6 (its events, the store's level 7, a batch of recipes, a second escort map and the
  free map Wartorn Ruins), through the rest of Chapter 6 (two event recipes, a character event, the workshop's level
  7, the Arena's tournament, the promotion exam map and the promotion), through Chapter 7 (its events, a batch of
  recipes, Unexplored Ruins, the Mausoleum, Road to Phema Mountains, the level 8 expansions and the promotion),
  through Chapter 8 (its events, a character event, the level 9 expansions, the Arena's Rank S fight and the
  promotion) and through Chapter 9 on Emelita's route to the ending (Sealed Cave, the two Yuidora maps, the final
  battle, the ending movie, the epilogue, the clear data and a New Game+ start). None of them met a missing opcode or
  a script problem. Those runs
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
  settlement script's own odds are a few percent per visitor with the clerk that was set. In Chapter 7 one
  settlement of nine days sold two items for 3091 S and four others sold none. Scorched Battleground,
  the chapter's showdown map, was cleared on turn 43 of 70 with the party's four stats at 60 and HP at 240, the
  lead unit's movement at 12 (the others' too for the last turns), SP and FS refilled, and the plain monsters at 1
  HP with no defence. Its boss, the Reaper, kept her own HP and stats: she killed the lead unit five times in five
  tries through the boost (her scythe carries the game's Death effect), ended one try in the Game Over screen, and
  fell to one Magic Missile battle, whose attack value came from the raised Int. Jungle Tribeland was played with
  the same boost and the same weakened monsters, with no movement change. The rest of Chapter 4 and the start of
  Chapter 5 were played the same way: the party raised and the plain monsters at 1 HP on the free and story maps,
  the Arena's Rank B enemies and the mare of the night map at their own HP, and the first unit's movement raised to
  6 on the three gathering visits and on Blockaded Area. The mare was chased four times without winning, three of
  them after the script's own click had spent the first turn, and once from the first turn with nothing raised: that
  run reached her on turn 7, took 8 of her 34 HP in one fight and lost her on turn 11. The winning run started from
  the same first turn with the lead unit's strength raised and ended in that one fight. The Evaluation the chapter
  asks for (2800) came from play: the Arena, the map clears, the quest rewards and three rounds of crafting. Two
  materials for one quest item (three Blue Mushrooms and a Darklight Flower, which the harvest tables put on maps
  already cleared) were set by hand; the Purple Mushrooms the chapter's event recipe needs were gathered in play,
  twice, and its Aromatic Herbs once, because a lost chase uses the item up. The rest of Chapter 5 and the start of
  Chapter 6 were played the same way, with the Arena's enemies and the enemy side of Divergent River at their own HP.
  The Evaluation the chapter asks for (3500) came from play: the Arena (Rank A and four Special ranks), two event
  recipes and their scenes, the two story maps and the rewards listed in one expense report; a crafting round after
  that brought it to 4044 at the promotion. The stone and clay of the level 6 expansions were dug in play on three excavation visits. Three
  materials were set by hand, each one found only on maps already cleared: two of the three Magic Sand of the first
  event recipe (the other one, its Fresh Mud and its Packed Mud were dug in the mine), and the Undine Tear and the
  Ripe Apple of the second. On the two escort maps the merchants' defence was raised like the party's; without
  that one fight killed a merchant on each map and the game went to its Game Over and the title. The second of those
  maps was not finished in Chapter 6: the replays never attacked its dragon, one merchant reached the exit on turn 23,
  and the other was still in the middle of the map on turn 33 of 50. It was cleared in Chapter 7, where the gate
  offers it again: both merchants walked out by turn 44 (the second one as soon as the party stopped standing in its
  way beside the dragon) and the map went on, because its victory flag is the scene that plays in a fight with the
  dragon once its HP is under half; two attacks took it from 300 to 150 on turn 45 and that scene cleared the map.
  The rest of Chapter 6 and the start of Chapter 7 were played the same way. The tournament's opponents and the
  exam map's challenge enemies kept their own HP; the exam map's portal monsters were at 1 HP from turn 10 of the
  first try. That try sent the lead unit straight to the
  southern room, was stopped at the first of three doors that only the challenges open, and was given up on turn 28;
  the second try, from a save of turn 1, solved the three challenges and cleared the map on turn 35 of 40. The
  Evaluation the chapter asks for (4500) came from play: the two event recipes, their quests and the character event
  brought it from 4200 to 4610. Five materials were set by hand, each one found only on maps already cleared: a Good
  Clay for the workshop's level 7, a Rotted Skin and two Sacred Branches for the first event recipe, a Silver Hair
  and two White Strings for the second (the White Strings twice, because a crafting round run before the recipe was
  registered used the first two). Unexplored Ruins was not finished: the party spent sixteen turns in its first
  room, where the scripted answers left every Teleport Gate unused, then took one gate and followed the east side to
  a dead end by turn 30 of 50. Its neutral unit starts at 25 of 80 HP and the run topped it up to 60. A later round
  went through the west gate and cleared it on turn 31; a unit entering Rosanna's room changes the victory to "All
  Enemies Defeated". The rest of Chapter 7 was played the same way. The Mausoleum ("Reach Target Location") ended
  on turn 6 of 40 in its scripted scene, where Emelita's magic stops every guardian. Each of its turns started with
  the camera away from the active unit, and a click on that unit's portrait did not move it while the unit was
  selected; selecting another unit and then that one did. The Mausoleum wasn't compared with the original, but
  Sealed Cave's first turn, loaded in the original, starts with the same view off the party as in VNDegen. The level 8
  expansions take Refined Stone, Grade A Stone, Refined Clay and Grade A Clay: Good Stone (1 to 6) and Good Clay (0
  to 9) were set by hand, both found only on maps already cleared, and refined into those in the game's Alchemy. The
  workshop's 26000 S were still short after 39 days of store sales; the money was set from 16924 to 26000 by hand.
  The Evaluation the promotion asks for (5000) came from play: the two story maps and the escort map's quest reward
  brought it from 4890 to 5070. Chapter 8's next Manor scene wants the store and workshop at level 9 and Evaluation
  6000; that gate was crossed with values set by hand: Santoeril 0 to 75000 for the two expansions (bought on the game's
  Remodel screen), Refined Stone 0 to 3, Grade A Stone 2 to 4, Refined Clay 0 to 5 and Grade A Clay 0 to 4, Santoeril
  4000 for the Arena's Rank S entry fee (its win and prize, 12000 S, were played), and Evaluation 5150 to 6000 after
  that fight. The Chapter 9 maps ran with the party raised and Sealed Cave's ordinary monsters at 1 HP; its guardians,
  the Yuidora armies and the final boss kept their own HP. The final battle, the epilogue and the clear were played
  again after the restart fix above, from a slot saved on the battle's first turn; the ending movie was watched to its
  last frame once. Emelita's is the only route played to its end: the clear scenes of the other two routes, the mine's
  remaining maps, the Arena's Element and Gauntlet tabs, the Extra Stories past their opening, and a New Game+ past its
  first map weren't reached; their opcodes run the paths the tested scenes confirmed or, where no scene reached them,
  follow the notes in `age-cleanroom.md`.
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

In the battle preview the list on the right holds Defend, the weapon and the unit's attack skills; a click on a row
selects it and Engage starts the fight. The weapon is selected to begin with, so a script that only presses Engage
fights with the weapon. A ranged skill is offered only when the target is within its range of the tile the unit
stands on, counted through open tile edges, so a wall or a separate corridor blocks it. A click on an enemy farther
away walks the unit next to it and offers the weapon alone, and a move ends the unit's turn, so a ranged attacker is
placed at range one turn and attacks the next. The attack value shown is already scaled by the target's resistance to
that kind of attack: against the Wights and the Reaper of Scorched Battleground every physical attack of a party
with its strength set to 60 showed 15, in red, and Magic Missile showed its full value. A level up writes the unit's
field stats back from its own values, and so did every battle in which the Reaper's scythe, a weapon with the Death
effect, killed a unit, so a boost written from outside is gone in the middle of that fight.

A blockaded door opens only from a scene. On Scorched Battleground two event tiles open the first pair, and the last
one opens when the three monster portals of the room before it are sealed, each by a unit standing on it, and the
room is empty; the scene on the tile behind that door sends the boss out of her base. A map with a home base is lost
when the base is: a script that sends the whole party away leaves one unit on it. Which clear scene plays after a
story map depends on the route flags the save carries (Scorched Battleground has one for Yuela's route and one for
the other two), so a flag that stays clear after a map is not by itself a scene that failed to start.

A harvest point is claimed by a unit that ends its move on it. The message gives the number of materials, the
materials themselves are drawn when the map ends, by a clear or by Withdraw, and the point can be claimed again on
the next visit. Once a map has been visited the world map lists what its harvest points, excavation points and
monsters give. The Alchemy list grows as recipes are added (a rise in Synthesis Rank added most of a page here), so
a recipe's row and page move; a script reads the list again before it clicks a row. A character event in the
workshop room starts from a click on the lower half of the sprite, not on the star above it.

The mission panel a map opens with closes on a click anywhere. A script closes it away from the middle of the
screen: on a map that starts with one unit off a base, a second click at the middle lands on that unit's tile and
stands it by, and the first turn is gone. On the night map of Chapter 4 a chase that starts a turn late never
reaches the mare. The map is a dark maze of small rooms. In every move seen there, a move into a room the party had
not taken ended on the room's first tile, so the unit gained about one room a turn, and a move back through rooms it
had taken went as far as its movement. The mare was never marked as a target and was not drawn two tiles ahead in a
room not yet entered; the tile she stood on was offered as a plain move tile, and a click on it walked the unit next
to her and started the fight. The party's other members are listed as standing by on that map and the Deploy button
does nothing, in VNDegen and in the original; the map has no base to deploy around. When she reaches the exit tile
the game goes back to the city with the perfume gone, and the Alley offers the map again as soon as another one is
held. The Load screen's last page lists the game's ten autosaves; the ones looked at were made on the world map.

The turn panel at the top right ends the player's turn. The game does not end a turn by itself while it holds a unit
that cannot act: in an Arena fight with one unit, an enemy's charm marked the unit Done at the start of its turn and
the field then waited until the panel was clicked. A script that finds no active unit reads the count of units left to
act before it clicks anything else; a click on an empty unit slot opens the Party screen. An excavation point was not
claimed by another ally that stood on it for four turns and was claimed by the lead unit in one move. A scene can set a
flag that holds back the day's other scenes (a Home scene after a Plaza scene here); the flag clears when the world map
is opened, not when a day is passed from the city map. A stage the save has passed by is listed greyed with its
required units and does not open. An event at the city gate can offer a map as a choice. Such a map starts with the
camera on its exit tiles, and a click on the active unit's portrait brings the camera back. On the escort maps of
Chapters 5 and 6 the merchants are neutral units that walk to the exit tiles on their own, one fight can kill one, and
the Chapter 6 map's dragon took no damage from any attack. On Divergent River the enemy side comes back through its
portals until a unit has stood on each of them.

A unit that ends a move on a Teleport Gate gets a Standby and Teleport menu; Teleport puts it on the paired gate and
ends its turn. A script that answers every tile menu with its first row never leaves a room whose only exits are
gates. A chest's tile menu is Standby, Open or Close, and Cancel; in the exam map of Chapter 6 the command was greyed
for an ally and offered to the lead unit. A Blockaded Door is offered as a move tile, and a click on it answers that
it needs a trigger; once open, a move into a door tile ends there. An area skill is not in the battle preview: it is
listed beside the Standby menu of the caster's own tile, a click on it shows the tiles it can be aimed at (at exactly
its range for the one used here), the pointer over one of them shows the footprint (every tile within two steps
through open edges), and a click casts it at once. Rooms of a dark map are not in the tile grid until a unit has
entered them, so a script cannot plan a path through them. The cells that name the scenes a stage waits for hold
each scene's number plus one.
