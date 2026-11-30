# SiglusEngine

VNDegen runs VisualArt's SiglusEngine and RealLive games on siglus_rs, an open-source Rust reimplementation of the engine (https://github.com/xmoezzz/siglus_rs, MPL-2.0), built as the VNSiglus framework the app embeds. The game draws inside VNDegen's window through wgpu's Metal backend, so the VNDegen menu and touch controls work as for the other engines. `Engines/Siglus/UPSTREAM.md` lists the pinned commit, the licenses, how the engine is built, and every change VNDegen made to it.

Tested with planetarian HD (SiglusEngine 1.1.132) and Harmonia (1.1.108), both the English Steam releases, in the Mac app and on the iPad and iPhone simulators: title, a new game, the story, saving, quitting, and loading after a restart, by touch, the touch gamepad, and on a case-sensitive disk.

## Games

A game is found by `Scene.pck` or `Gameexe.dat` in the copied folder or one folder down. siglus_rs finds the key each `Scene.pck` is encrypted with from the game's own files, in about a second, and writes it to `key.toml` in the game folder so the next start skips that step.

A RealLive game is found by `Gameexe.ini` beside a `SEEN.TXT` that doesn't start with `PACL` (AVG32's), in the game's folder or one below it, when that folder has no `Scene.pck` or `Gameexe.dat`. CLANNAD's Steam release ships a launcher named `SiglusEngine_Steam.exe` beside `RealLiveSteam.dll`, and is still RealLive. RealLive games have [a section of their own](#reallive).

## Languages

Steam releases such as planetarian HD ship one script and Gameexe per language beside the Japanese ones: `SceneEN.pck` and `GameexeEN.dat`, and the same for DE, FR, ES, ZH and ZHTW. The PC engine picks one by Steam's language. VNDegen picks the player's first preferred language (iOS and macOS Settings) that the game ships, and English when none matches, never Chinese. The plain `Scene.pck` is Japanese when the game ships an English pack and English otherwise, as in Harmonia. The script asks the engine for the language code (`GET_LANGUAGE`) and reads its text from the matching column of its database, so the code and the pack go to the engine together. A per-game language choice isn't offered yet.

## Saves

Saves are the PC engine's own files in the PC's folder beside the game: `savedata/` for the plain pack, and `savedata_en/` and so on for a language pack, as the PC version names them. A folder of another spelling, such as `SAVEDATA/` from a Windows backup, is used as it is. The files are `0000.sav` and up for the slots with `0000.bmp` thumbnails, `global.sav`, `read.sav` and `config.sav`; siglus_rs adds `twitter_state.dat`, which the PC ignores.

Checked against both games' own engines under Wine: Harmonia (1.1.108) and planetarian HD (1.1.132). planetarian HD's exe runs only `Scene.pck` or `SceneZH.pck` and picks the Chinese pack when Steam doesn't answer, so its checks used the Chinese pack on both sides; the slot layout doesn't depend on the language.

- PC to VNDegen: slots, `global.sav`, `read.sav` and `config.sav` load, and the story resumes at the saved line with the page's earlier lines in place. Saving a just-loaded PC slot again gives the same data byte for byte.
- VNDegen to PC: slots load and resume with their message text and play on, both from a playthrough VNDegen started and from one continued from a PC slot. `global.sav` and `read.sav` load. `config.sav` is written in the version the game's engine reads: the version of the one already there, or for a new one the version that goes with the game's `.exe` (1.2 up to build 132, 1.3 from 133, 1.4 from 141). Harmonia's engine refuses to start with any other version.

### Slot layout

A slot file is a header followed by the LZSS-packed payload. The header is the version (1.0), the save time, seven UTF-16 strings of 256 characters (append folder and name, scene title, message, full message, two comments), 256 flag values and the packed size, 4,652 bytes in both games. siglus_rs packs without matches, as literals only, which the PC engine reads. The payload holds the save id, the strings again, the local stream, the 44-byte extra stream and the selection snapshots.

The local stream is read in order with no field tags, so every record has to be the size the game's engine expects. The engines before build 133 use the older local layout: no script font name, a 344-byte local data block, no backlog check flag, and the `.gan` work after each object. What VNDegen settled against the PC versions:

- The current proc and the proc stack. A slot is taken at a save point while the script runs: the current proc is the script proc (type 1) and the stack holds one empty proc (type 0), 147 bytes each. With an empty current proc and no stack the PC loads the slot but never runs the script, and the message window stays empty.
- Fixed arrays are an end offset, a count and the records. The PC can write fewer records than the count: planetarian HD writes 90 of its 100 stage objects and puts the end offset after the 90th. A reader stops at the end offset.
- A world record before build 133 is the mode, the nine camera events (44 bytes each), the view angle, mono, and the xz camera rotation event: current time, end time, delay, loop type, speed type, start x and z, end x and z. That is 444 bytes. Newer engines save order, layer and the two wipe fields in place of the rotation, 424 bytes. A slot with the newer record crashes Harmonia's engine. Only the current time and the loop type (-1) differ from zero in either game, so the order of the other rotation fields is inferred.
- A message page's PARAM record holds the text cursor (0,36 after one line of Harmonia's 24-pixel text with 12 pixels between lines), the current talk margins (0 in every slot seen) and the template's name text size. The window's own message offset and margins are in the window record. Writing the offset as the cursor made the PC draw the first line of a page indented.

Differences the PC versions accept: siglus_rs writes some fixed arrays empty where the PC writes the full count from the Gameexe (scene properties, masks, g00 buffers, screen effects, PCM events, edit boxes, the frame's face and object lists), 11 counters where Harmonia writes 16, world mode 1 where the PC writes 0, and its own clock values in the message window's time fields.

## Text

Text is drawn in the game's own font when it ships one (planetarian HD's `NotoSansMonoCJKjp-Regular.otf`), and otherwise in the font pack's substitute for the Windows font it names (Harmonia's ＭＳ ゴシック), through the same table as the other engines ([fonts.md](fonts.md)). MS PGothic's substitute stands in for anything else.

Changes for the English releases, beyond the original engine's layout:

- Latin words wrap whole, in the message window and the backlog, where the original breaks lines by character cells.
- planetarian HD's English text stores most commas as a tab: before a space (1,918 times) or between digits as a thousands separator (20 times), with 4 real commas, where the German, Spanish and French texts have about 2,000 commas and no tabs. A tab before a space or between two digits shows as a comma in messages, names, the backlog and save descriptions. A tab used any other way is left alone.
- A message window whose Gameexe sets `NAME_DISP_MODE` 2 shows no speaker name, as both test games expect; planetarian's English script still names Yumemi in Japanese for its voice table.
- Confirmations the game's Gameexe doesn't word, such as loading a save, use the engine's English texts when the language isn't Japanese.

## Movies

`.omv` movies (Ogg Theora, as Harmonia's) play through siglus_rs's own decoder. `.wmv` movies (planetarian HD's opening, WMV3 and VC-1 with WMA sound) play through the app's FFmpeg: vnsiglus finds vnffmovie's functions in the KiriKiri framework with `dlsym`, as the NekoSDK runtime does ([video.md](video.md#vnffmovie-wmv-through-the-apps-ffmpeg)), and the engine takes the frame due at the movie clock and pulls the sound for kira. siglus_rs's own WMV and WMA decoder is LGPL and isn't in the app. Without the KiriKiri framework, `.wmv` movies are skipped.

## Controls

Games start on the "Visual novel" layout: A reads on (Return), B right-clicks, which opens the game's menu, X holds Control to skip, Y presses Escape, and the bumpers turn the wheel, back through the message history and on. Touches act as the mouse. A game's message box shows as a system alert; Confirm, Return or Space picks its first button, and Cancel, Escape or E its last.

While VNDegen's menu is open the game stops and its sound is muted. Kira 0.9 can't pause, so sounds keep playing unheard. The game writes its global save then, since iOS can end a paused app without warning.

## RealLive

RealLive games run on the `reallive` crate of siglus_rs, built into the same VNSiglus framework. The engine composes each frame on the CPU and VNDegen shows it, at the game's own size: 1280 by 960 for CLANNAD's HD release (`#SCREENSIZE_MOD=999,1280,960`). Sound plays through kira on Core Audio, and MPEG movies through siglus_rs's own decoder. Touches and the controller reach the game as they do for SiglusEngine games ([Controls](#controls)).

Tested with CLANNAD, the English HD Edition on Steam (`#REGNAME = "KEY\CLANNAD_ENHD"`), in the Mac app and on the iPad simulator: the title, a new game, the story with its voices, music and sound effects, choices, the opening movie the title plays when left alone (`op00.mpg`; the karaoke `op00_kfx.wmv` is WMV, which the RealLive engine doesn't decode), the Dangopedia from the title and from the in-game menu, the game's own save and load screens, the configuration screen, and a load after quitting and starting the app again. On Linux the story was played headless from the start to the fourth day (April 19), choosing the first answer at every choice, including the scene where a click stops Sunohara's spin. Its `Seen.txt` needs no second-level key: none of its 235 scenarios is encrypted with one.

Changes for CLANNAD, each checked against the PC version under Wine:

- Speaker names go through the Gameexe's `#NAMAE` table, which maps the Japanese names the script writes to the English ones shown (春原 to Sunohara), before name variables such as `＊Ｂ` are filled in.
- The name box is a type 4 frame stretched around the name, and long names stay inside it.
- A filter 0 window backing multiplies the picture by the window colour: the PC turns 153,148,154 under colour 100,100,160 at 200 into 81,78,109. The message window lets the scene show through as on the PC.
- Text is drawn in a font the game ships in `dat/` when it has one, CLANNAD's MigMix 1M, laid out in the game's character cells. The PC asks for a font the first time it starts on a system without MS Gothic and lists MigMix 1M among them.
- Latin words wrap whole, as on the PC.
- The window button sheet's patterns each fill the whole sheet, with unused entries left as zero; the decoder now stacks them.
- The Dangopedia's select opcode (`0:2:10`) and its variable bank (`intH`, bytecode bank 7) are read.
- Loading a game from the title redraws the screen; the load menu's manual drawing mode used to keep it on screen. A movie shows while drawing is manual.

A game that ships no font of its own is drawn in the font pack's substitute for the font its Gameexe names: MS Gothic for `#INIT_FONT_TYPE=0`, MS Mincho for 1, and `#INIT_FONT_NAME` for 2, the RLdev extension.

Saves are siglus_rs's own format, in `savedata_rs/` in VNDegen's data folder for the game. They restore to VNDegen on another device, but the PC version can't read them and VNDegen can't read the PC's `SAVEDATA/`, so the backup page warns about that.

### rlBabel

Fan translations made with RLdev, Haeleth's RealLive toolkit, ship `rlBabel.dll`, which RealLive loads through `#DLL.nnn = "rlBabel"` in the Gameexe. The scenarios hand each line of text to it, and it lays the text out: it breaks lines between words, places every character at the width the font gives it, and handles names and quotes. VNDegen emulates the DLL in `reallive/src/rlbabel.rs`.

Tested with Tomoyo After ~It's a Wonderful Life~, the Japanese 2005 release (RealLive 1.3.5.4, `#REGNAME = "KEY\智代アフター"`) with the Tomoyo After translation team's English patch, in the Mac app, on the iPad simulator, and played headless on Linux.

**Method.** RLdev, its manual and its Kepago library headers are GPL-2.0 or later ("Programs and documentation are copyright (C) 2006 Peter Jolly (Haeleth)"). `rlBabel.dll` carries no license text, and the patch's readme forbids changing or redistributing any part of it. VNDegen took format facts only from RLdev's manual (its rlBabel, Textout, control code and Gameexe chapters), and everything else from the game's own data and black-box runs of the patched PC game under Wine. Neither `rlBabel.dll`, `RealLive.exe` nor RLdev's rlBabel sources were read, disassembled or ported.

**How the scenarios call it.** Each line is a `strcpy` of the text into `strS[1900]` and a `gosub` to a routine that calls `CallDLL` on the DLL's slot:

- Function 10 takes the line, given as a string reference (bank byte times 65536 plus the index, so `0x12076c` is `strS[1900]`).
- Function 12 returns the next piece in `strS[1900]`, with the pen position in pixels in `intC[1]`, and a code the routine acts on: 1 end of the line, 2 text (`strout` and `TextPosX`), 3 a line break, 4 a new page (`page`, `TextPos(0, 0)`, then function 13), 5 `SetIndent`, 6 `ClearIndent`. The routine also handles 0, an error message, and 7, coloured text for RLdev's glosses, which Tomoyo After never asks for.
- Function 200 is called with the choice texts before a `select`; VNDegen leaves them as they are.

The text is Shift-JIS with a few control bytes: `\x01name\x02` names the speaker, `\x08` opens and closes a quote, and `\x05` followed by a code byte asks for that code (Tomoyo After uses `\x05\x03`, a line break, in its song lyrics).

**Layout.** What VNDegen matched against the PC version under Wine, with the font pack's Ume Gothic standing in for MS Gothic on both:

- Every character is placed at the font's own advance (11 pixels for Latin letters at Tomoyo After's 22-pixel size), not at RealLive's cell width (10 for half-width characters with `MOJI_REP` -1). VNDegen hands the characters to the script one at a time, each with its pen position, as the DLL does.
- A word moves to the next line when it and the space after it pass the window's width, `MOJI_CNT` columns of `MOJI_SIZE + MOJI_REP` pixels. A line that is full when the text goes on starts a new page.
- An opening quote takes a full-width cell, with the `"` in its right half, and the following lines of the speech are indented to after it. A closing quote is a half-width `"`.
- The speaker goes to the name box, and is shown again on a new page.
- While the DLL is loaded, choices and names are also drawn at the font's advances, as the PC draws them.

Other changes for Tomoyo After, each checked against the PC version under Wine:

- Name boxes drawn from an image place the name `NAME_MOJI_POS` pixels from the box's top left, centred in `NAME_MOJI_MIN` characters. Type 4 frames, as CLANNAD's, come out as before.
- Text output keeps its typing speed across consecutive text commands, and a click shows the rest of the text up to the next pause.
- The `CCOM_*` switches a `#CANCELCALL` menu sets end when the menu returns, a game is loaded or the game returns to the title. Tomoyo After's menu hides the message window for its save and load screens and returns without showing it again.
- A choice that opens on a window still running its closing animation opens it again; after skipping, Tomoyo After's first choice used to come up with no options.
- The mouse wheel and the window's Backward and Forward buttons open the backlog whatever `#WINDOW.nnn.MSGBK_USE` says. That key switches the window's own backlog button, which Tomoyo After turns off.

**The dungeon game.** On July 20 the story asks "I want to play." or "I don't want to play." The first leads, through `SEEN5010`, into Dungeons & Takafumis (`SEEN7030` and the 7000 scenes), which needs `dt00.dll`; the second goes on with the story. The title's fifth entry, which the game adds later, also starts it. VNDegen leaves the DLL out, so the dungeon screen comes up with every character at level 0 and can't be played; load a save from before the choice.

### rlvm

The `reallive` crate cites rlvm (GPL-3.0) in two comments. Both places were compared with rlvm's source (commit `e38cda7`, 2024-09-08) on 2026-11-30:

- `hik.rs` reads HIK animations by the tags, value counts and layer order that rlvm's notes (`doc/notes/HIK.txt`) and reader describe. Those are facts about the file format. The code isn't a translation of rlvm's: it reads the tags in one match with the skipped ones merged, resolves the clip area after reading, and picks frames, restarts animations and clips its own way.
- `modules/sys.rs` draws a `timetable2` `_JUMP` segment as the parabola `1 - (2p - 1)²` over each cycle, the formula rlvm uses. The code around it follows the command's segment rules but not rlvm's code: it handles segment kinds rlvm doesn't, counts `timetablelen2` durations from the start time, and has its own interpolation modes.

Neither is copied or translated code, so the GPL doesn't reach them, and they stay as they are.

## Known limits

- The language follows the system's preferred languages; there is no per-game choice.
- Sound keeps playing, muted, while VNDegen's menu is open.
- SiglusEngine games read a gamepad on the PC. VNDegen sends them keys and clicks instead, so a game's own gamepad prompts don't show.
- Network features, such as planetarian HD's Tweet button, do nothing.
- RealLive saves don't move to or from the PC version.
- CLANNAD's Steam achievements aren't reported anywhere. The achievement scene's MULTI_MESSAGE block (`0:3:112` with its texts in braces) isn't decoded, so that scene skips it and logs an error.
- RealLive's settings dialogs that the original draws itself, such as volume, aren't drawn; CLANNAD's own configuration screen works.
- Tomoyo After's dungeon game and Little Busters!' baseball game, which are RealLive DLLs, would not run: siglus_rs's ports of them are decompiled code with no license, and VNDegen leaves them out. Tomoyo After's story goes on without the dungeon game when the player answers "I don't want to play." on July 20.
- rlBabel's choice text function (200) leaves the choices as they are, and its glosses (code 7) aren't produced. Tomoyo After uses neither.
- Whether the PC draws Shift-JIS punctuation such as ’ (283 lines in Tomoyo After) at its full width, as VNDegen does, wasn't checked.
- Tomoyo After's `koe/z0713.nwk` has no voice 81, so that one line is silent.
- The backlog is VNDegen's own overlay of earlier pages. Tomoyo After's PC version pages back inside the message window instead.
