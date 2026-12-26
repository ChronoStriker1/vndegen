<img src="App/Assets.xcassets/AppIcon.appiconset/AppIcon-macOS.png" width="96" height="96" alt="VNDegen icon">

# VNDegen

VNDegen runs PC visual novels and RPG Maker games natively on Mac, iPhone, iPhone Duo, and iPad. Copy a game's folder into the library, and VNDegen detects its engine and lists it in a game hub modeled on Steam's Big Picture mode, with artwork from Steam and other sources. Play starts it.

The games run unmodified. VNDegen does not convert or repack them. For RPG Maker MV and MZ, TyranoScript, Visual Novel Maker, Construct 3, and Ren'Py games you can choose [Remove engine files](docs/library.md#removing-engine-files) to delete the PC runtime files VNDegen doesn't use and save space, after which that folder no longer runs on a PC. Most engines keep their saves in the PC version's own files, so saves move between VNDegen and a PC copy of the game. RealLive games use VNDegen's own save format, and Twine and Construct saves move between your devices but not to a PC. [docs/engines.md](docs/engines.md) has each engine's details.

<p align="center">
  <img src="docs/screenshots/hub-ipad.jpg" width="820" alt="The library on iPad in Capsule rows, the iPad default: a Recently played shelf with Siren's Call, CLANNAD, planetarian HD, Kamidori Alchemy Meister, and the placeholder tile VNDegen draws for Princess Colette's Great Adventure, which has no artwork, above the All games shelf, scrolled along to a placeholder tile for Cornelica, Town of Succubi, Give an Imp a Chance!, Kichikuou Rance, Sabbat of the Witch, and a placeholder tile for Shogun Princess Christianne">
  <br><sub>iPad: Capsule rows</sub>
</p>

<p align="center">
  <img src="docs/screenshots/hub-iphone.jpg" width="260" alt="The library on iPhone in portrait, in Header list, the iPhone default: header art for Barely Working, Siren's Call, CLANNAD, and planetarian HD">
  <img src="docs/screenshots/hub-mac.jpg" width="560" alt="The library on Mac in Featured, the Mac default: Siren's Call's hero art and Steam logo, a VN Maker badge, its description, and Play and Details buttons above the Recently played shelf, with CLANNAD, planetarian HD, Kamidori Alchemy Meister, a placeholder tile for Princess Colette's Great Adventure, and False Myth 2">
  <br><sub>iPhone in portrait: Header list &nbsp;·&nbsp; Mac: Featured</sub>
</p>

## Features

- **PC games on their own engines**, including RPG Maker, Ren'Py, KiriKiri, Godot, and Flash. See [Supported engines](#supported-engines).
- **Engine detection.** VNDegen recognizes each game by its files and shows which file identified it. You can assign an engine by hand. [Engines](docs/engines.md)
- **Artwork and metadata** from Steam, SteamGridDB, IGDB, and VNDB, with Steam's screenshots and trailers on each game's page, and any art slot can be replaced. [Library](docs/library.md#artwork-and-metadata)
- **Four library layouts**, Header list, Capsule rows, Featured, and Grid, that fit iPhone in portrait and landscape, iPhone Duo on its front display or open, iPad full screen or in a window, and Mac windows of any size. [Layouts](#layouts-on-each-device)
- **Touch, mouse and keyboard, and controllers** drive the hub and the games, with a library of controller layouts you can pick per game, edit, and add to, and a layout suggested from an RPG Maker MV, MZ, Godot, Artemis, or Wolf RPG Editor game's own files. [Controls](docs/controls.md)
- **More than one games folder**, such as an external drive or a server, and archives unpack straight into the library. [Library](docs/library.md#adding-games)
- **Game menu.** A long press, a right click, or X on a controller opens Play, Change artwork, Hide, Remove, and more. [Library](docs/library.md#the-game-menu)
- **Remove engine files.** RPG Maker MV and MZ, TyranoScript, Visual Novel Maker, Construct 3, and Ren'Py games can drop the PC engine files they don't need in VNDegen, about 88 to 295 MB a game on average. The game won't run on a PC from that folder afterwards. [Library](docs/library.md#removing-engine-files)
- **AirPlay.** An RPG Maker MV or MZ game plays on an Apple TV or any other AirPlay device from the game's own menu, without Screen Mirroring, and the iPhone or iPad becomes its gamepad or trackpad. [Controls](docs/controls.md#playing-on-a-tv)
- **Game commands.** Menus a game keeps in its window's menu bar, such as KiriKiri's, appear in the VNDegen menu. [Controls](docs/controls.md#game-commands)
- **Cheats** for RPG Maker MV, MZ, XP, VX, and VX Ace, Wolf RPG Editor, and AliceSoft System 3 and 4: gold, items, encounters, game speed, variables with a find by value, and switches. Godot and Flash games get game speed. [Controls](docs/controls.md#cheats)
- **Hidden games** behind Face ID, Touch ID, or a passcode. [Library](docs/library.md#hidden-games)
- **Links ask first.** A web page or mail address a game opens, such as a title's Discord or Patreon button, asks before it opens your browser or mail app. Godot and web games can't open files or run other programs. [Engines](docs/engines.md#rpg-maker-mv-and-mz)
- **Ludusavi saves.** Back up and restore through the SMB share, FTP server or WebDAV server your Ludusavi uses, so saves move between VNDegen and your PCs. [Ludusavi](docs/ludusavi.md)
- **Windows fonts.** Games that ask for MS Gothic, Arial, and other Windows fonts get free fonts with the same metrics. [Fonts](docs/fonts.md)
- **Movies and see-through clips.** Native engines decode their own movies, and RPG Maker MV and MZ clips with transparency are converted the first time they play. [Video](docs/video.md)
- **Hardware rendering** through Metal, directly or through WebGL, OpenGL, or ANGLE. [Engines](docs/engines.md)

## Layouts on each device

The view button in the top bar switches between Header list, Capsule rows, Featured, and Grid, and each device keeps its own choice. iPhone, iPhone Duo, iPad, and Mac each arrange the hub their own way.

### iPhone

Header list by default, in portrait as at the top of this page and in landscape.

<p align="center">
  <img src="docs/screenshots/hub-iphone-landscape.jpg" width="820" alt="iPhone in landscape in Featured: Barely Working's hero art and Steam logo, a Godot badge, and Play and Details buttons above the Recently played shelf">
  <br><sub>iPhone in landscape: Featured</sub>
</p>

### iPad

Capsule rows by default, full screen or in a window of any size, in either orientation.

<p align="center">
  <img src="docs/screenshots/hub-ipad-featured.jpg" width="820" alt="iPad in Featured: CLANNAD, a RealLive game, with its hero art, Steam logo, description, and Play and Details buttons above the Recently played shelf">
  <br><sub>iPad: Featured</sub>
</p>

### iPhone Duo

The iPhone Duo starts on Header list, like the iPhone, and arranges each display its own way. Closed, the front display puts the library's buttons in a side bar below the camera, upright or on its side. Open, the inner display shows an even number of columns, so the fold falls between two, and keeps its buttons in a side bar when held like a book. Closed and held on its side, a game uses the front display's full width by default, and the Game picture setting can fit it clear of the camera instead. Opening and closing the Duo keeps the library's place and a running game. [Library](docs/library.md#iphone-duo)

<p align="center">
  <img src="docs/screenshots/duo-front-portrait-library.jpg" width="300" alt="iPhone Duo closed and held upright, on the front display, in Header list: one column of header art with Siren's Call, CLANNAD, and planetarian HD, with the Add game, view, lock, and Settings buttons in a side bar below the camera">
  <img src="docs/screenshots/duo-front-portrait-game.jpg" width="300" alt="iPhone Duo closed and held upright, playing Asher, a Twine story, in portrait: the first page of Act I, a verse in a framed panel over a dark drawing of a clock and a vase, filling the front display">
  <br><sub>iPhone Duo closed, front display upright: library &nbsp;·&nbsp; Asher with in-game orientation set to Portrait</sub>
</p>

<p align="center">
  <img src="docs/screenshots/duo-front-landscape-library.jpg" width="410" alt="iPhone Duo closed and held on its side, on the front display, in Header list: two columns of header art with Siren's Call, CLANNAD, planetarian HD, and Kamidori Alchemy Meister, with the side bar of buttons below the camera on the left">
  <img src="docs/screenshots/duo-front-landscape-game.jpg" width="410" alt="iPhone Duo closed and held on its side, playing Kamidori Alchemy Meister, an Eushully AGE game, on its title screen: the game fills the full width with the camera over its top left corner, and the touch gamepad's D-pad, A B X Y, shoulder, and home buttons, labelled with the clicks and keys they send, sit over it across the full width">
  <br><sub>iPhone Duo closed, front display on its side: library &nbsp;·&nbsp; Kamidori Alchemy Meister at Full width with the touch gamepad</sub>
</p>

<p align="center">
  <img src="docs/screenshots/duo-inner-library.jpg" width="410" alt="iPhone Duo open and held like a book, on the inner display, in Header list: two columns of header art with Siren's Call, CLANNAD, planetarian HD, Kamidori Alchemy Meister, a placeholder tile for Princess Colette's Great Adventure, and False Myth 2, with the side bar of buttons on the right">
  <img src="docs/screenshots/duo-inner-game.jpg" width="410" alt="iPhone Duo open and held like a book, playing CLANNAD, a RealLive game: the tree-lined road up the hill to the school, with the opening credits and a line of narration in the message box, filling the inner display">
  <br><sub>iPhone Duo open, inner display held like a book: library &nbsp;·&nbsp; CLANNAD</sub>
</p>

### Mac

Featured by default, as at the top of this page, in a window of any size or full screen.

<p align="center">
  <img src="docs/screenshots/hub-mac-headers.jpg" width="820" alt="A wide Mac window in Header list: fifteen games in five columns, from Siren's Call (Visual Novel Maker), CLANNAD (RealLive), planetarian HD (SiglusEngine), Kamidori Alchemy Meister (Eushully AGE), False Myth 2 (Wolf RPG Editor), Barely Working and Warding Witches (Godot), Asher (Twine), Give an Imp a Chance! (Ren'Py), Kichikuou Rance (AliceSoft System 3), Sabbat of the Witch (KiriKiri), and Tsukihime (NScripter), to placeholder tiles for Princess Colette's Great Adventure, Cornelica, Town of Succubi, and Shogun Princess Christianne, which have no artwork">
  <br><sub>Mac, wide window: Header list</sub>
</p>

## Supported engines

| Engine | VNDegen detects | Platforms | Details |
|---|---|---|---|
| RPG Maker MZ | `js/rmmz_core.js` | Mac, iPhone, iPhone Duo, iPad | [engines.md](docs/engines.md#rpg-maker-mv-and-mz) |
| RPG Maker MV | `js/rpg_core.js` or `www/js/rpg_core.js` | Mac, iPhone, iPhone Duo, iPad | [engines.md](docs/engines.md#rpg-maker-mv-and-mz) |
| TyranoScript and TyranoBuilder | `tyrano/plugins/kag/kag.js`, also in NW.js and Electron builds | Mac, iPhone, iPhone Duo, iPad | [engines.md](docs/engines.md#tyranoscript) |
| Ren'Py 6.99 to 8 | `renpy/` beside a `game/` folder of scripts | Mac, iPhone, iPhone Duo, iPad | [engines.md](docs/engines.md#renpy) |
| RPG Maker XP, VX, and VX Ace | `Game.ini` beside a `Game.rgss*` archive or `Data/Scripts.*` | Mac, iPhone, iPhone Duo, iPad | [rgss.md](docs/rgss.md) |
| KiriKiri 2 and KiriKiri Z | `data.xp3`, `data/startup.tjs`, or an archive in the `.exe` | Mac, iPhone, iPhone Duo, iPad | [engines.md](docs/engines.md#kirikiri) |
| Artemis | a `.pfs` archive or a `system.ini` | Mac, iPhone, iPhone Duo, iPad | [artemis.md](docs/artemis.md) |
| SiglusEngine | `Scene.pck` or `Gameexe.dat` | Mac, iPhone, iPhone Duo, iPad | [siglus.md](docs/siglus.md) |
| RealLive | `Gameexe.ini` beside a `SEEN.TXT` | Mac, iPhone, iPhone Duo, iPad | [siglus.md](docs/siglus.md#reallive) |
| Godot 3 and Godot 4 | a `.pck` file, or a pack inside the game's `.exe` | Mac with Apple silicon, iPhone, iPhone Duo, iPad | [godot.md](docs/godot.md) |
| Flash (ActionScript 1, 2, and 3) | a projector `.exe`, a `.swf`, or an HTML page that launches movies | Mac, iPhone, iPhone Duo, iPad | [flash.md](docs/flash.md) |
| Visual Novel Maker | `index.html` with `data/ENGINE.js` and `data/SCRIPTS.js`, also in NW.js and Electron builds | Mac, iPhone, iPhone Duo, iPad | [htmlvn.md](docs/htmlvn.md) |
| Twine 1 and 2 | an HTML file holding the story, also in a Unity player's Embedded Browser pack | Mac, iPhone, iPhone Duo, iPad | [htmlvn.md](docs/htmlvn.md) |
| Construct 3 | `index.html`, `data.json` and `scripts/c3runtime.js`, also in Windows WebView2 builds | Mac, iPhone, iPhone Duo, iPad | [construct.md](docs/construct.md) |
| NScripter and Ponscripter | `nscript.dat`, or `0.txt`, `00.txt` or Ponscripter's `0.utf` beside NScripter archives | Mac, iPhone, iPhone Duo, iPad | [nscripter.md](docs/nscripter.md) |
| Wolf RPG Editor 2 and 3 | `Data.wolf`, `Data/BasicData`, or `Data/BasicData.wolf` | Mac, iPhone, iPhone Duo, iPad | [wolfrpg.md](docs/wolfrpg.md) |
| AliceSoft System 3.0 to 3.9 | `System39.ain` beside a scenario archive such as `RanceSA.ALD`, or `ADISK.DAT` | Mac, iPhone, iPhone Duo, iPad | [system3.md](docs/system3.md) |
| AliceSoft System 4 | an `.ain` code file beside `AliceStart.ini`, `System40.ini`, or `System40.exe` | Mac, iPhone, iPhone Duo, iPad | [system4.md](docs/system4.md) |
| NekoSDK (17 games) | `cfg.pak` beside `scr.pak` | Mac, iPhone, iPhone Duo, iPad | [engines.md](docs/engines.md#nekosdk) |
| YU-RIS | `yscfg.dat` or `ysbin.ypf` beside `.ypf` archives | Mac, iPhone, iPhone Duo, iPad | [yuris.md](docs/yuris.md) |
| Nitroplus N2System | `system.npa` beside `nss.npa` | Mac, iPhone, iPhone Duo, iPad | [n2system.md](docs/n2system.md) |
| Tmr-Hiro ADV System | `srp.pac` beside `Agrd.pac` | Mac, iPhone, iPhone Duo, iPad | [tmrhiro.md](docs/tmrhiro.md) |
| IPAC | `DATA/Scr.PAK` beside `DATA/Parts.PAK` | Mac, iPhone, iPhone Duo, iPad | [ipac.md](docs/ipac.md) |
| Ikura GDL | `SNR` beside `GRP` | Mac, iPhone, iPhone Duo, iPad | [ikura.md](docs/ikura.md) |
| EAGLS | `Script/SCPACK.idx` beside `CG/CGPACK.idx` | Mac, iPhone, iPhone Duo, iPad | [eagls.md](docs/eagls.md) |
| ExHibit | `ExHIBIT.ini` beside `resident.dll` and `rld/start.rld` | Mac, iPhone, iPhone Duo, iPad | [exhibit.md](docs/exhibit.md) |
| Bruns | `ams.cfg` beside `binary/bruns.exe` and `scene/brs009000.bso` | Mac, iPhone, iPhone Duo, iPad | [bruns.md](docs/bruns.md) |
| Eushully AGE | `SYS4INI.BIN` beside `DATA1.ALF` or `age.exe` | Mac, iPhone, iPhone Duo, iPad | [age.md](docs/age.md) |
| BISHOP BSX | `bsxx.dat` beside `bsxx.cfg` and `Graphics*.bsa` | Mac, iPhone, iPhone Duo, iPad | [bsx.md](docs/bsx.md) |
| PJADV | `archive.dat` holding `scenario.dat` and `textdata.bin` | Mac, iPhone, iPhone Duo, iPad | [pjadv.md](docs/pjadv.md) |
| ANIM | `<name>_sce.dat` beside `<name>_define.dat`, `<name>_system.dat` and `cg/psbpack.dat` | Mac, iPhone, iPhone Duo, iPad | [anim.md](docs/anim.md) |
| SystemAoi | `box.vfs` holding `init.box` and `pro.box` | Mac, iPhone, iPhone Duo, iPad | [systemaoi.md](docs/systemaoi.md) |
| Smile Game Builder (Princess Colette's Great Adventure, Sacred) | `data.sgbpack` beside `sgb_rpgplayer.exe` | Mac, iPhone, iPhone Duo, iPad | [smilegame.md](docs/smilegame.md) |
| Unity, opened outside VNDegen | `Game_Data/globalgamemanagers`, `mainData`, or `data.unity3d` | Mac, through the game's own Mac version or your CrossOver. iPhone, iPhone Duo, and iPad: the game's page says why not | [unity.md](docs/unity.md#mac-launcher) |

[docs/engines.md](docs/engines.md) has the exact detection rules and how each engine runs, saves, and what it can't do yet. Some RPG Maker XP, VX, and VX Ace games need the RTP, which VNDegen downloads from the RPG Maker website when you ask. [docs/engine-survey.md](docs/engine-survey.md) covers other engines and how each could be supported.

## Installing

- **Releases.** The [Releases](https://github.com/ChronoStriker1/vndegen/releases) page has an IPA for iPhone, iPhone Duo, and iPad and a zipped app for Mac, with install steps in each release's notes.
- **AltStore or SideStore.** Add this source to install VNDegen and get updates:

  ```
  https://raw.githubusercontent.com/ChronoStriker1/vndegen/main/altstore/source.json
  ```

- **Sideloadly.** Sideloadly or AltStore signs and installs the IPA with a free Apple ID. Apps signed that way expire after 7 days and need to be installed again.

To build VNDegen yourself, see [docs/development.md](docs/development.md).

## Adding games

Put each game in its own folder, named as you want it to appear. The folder name is the game's identity, so the same game on several devices keeps its artwork and settings on each.

- **iPhone, iPhone Duo, and iPad.** In the Files app, open On My iPhone (or iPad), VNDegen, Games, and copy the game folders there.
- **Mac.** Copy the game folders into `~/Games/VNDegen`, which sits outside `~/Documents` so iCloud Drive does not upload your games.
- **Archives.** Add game in the library unpacks a zip, RAR, or 7z. You can also drop an archive on VNDegen or open it in VNDegen from Files or Finder.
- **Installers and disc images.** Add game unpacks a game from its GOG installer, with any add-on beside it, or from an ISO disc image, without running the installer. [Library](docs/library.md#installers-and-disc-images)
- **Other folders.** Settings, Library folders adds a folder of games from an external drive, a server, or elsewhere on the Mac.

VNDegen rescans on launch, on pull to refresh, and when you return to the app. [docs/library.md](docs/library.md) covers archives VNDegen can't open directly, other folders, removing games, and more.

<p align="center">
  <img src="docs/screenshots/game-page-mac.jpg" width="560" alt="No Socks RPG's game page on Mac: Steam hero banner and logo, Play, Artwork, Find metadata, Saves, Hide, Show in Finder, Engine files, and Remove buttons, an RPG Maker MZ badge, the Steam description and tags, the Steam trailer as a card with a play button ahead of the Steam screenshots, with part of one screenshot blurred, and a details card with developer, publisher, release date, play time, folder, and the detected RPG Maker MZ engine">
  <img src="docs/screenshots/game-menu.jpg" width="260" alt="The menu a long press opens on Siren's Call, a Visual Novel Maker game, on iPhone: Play, Open game page, Change artwork, Find metadata, Hide, Open in Files, Remove engine files, and Remove from library">
  <br><sub>Mac: a game page &nbsp;·&nbsp; iPhone: a game's long-press menu</sub>
</p>

<p align="center">
  <img src="docs/screenshots/vndegen-menu.jpg" width="400" alt="The VNDegen menu over the title screen of Lilipalace, an NScripter game, on iPad: Resume, Game commands, Quit to library, the control methods, and Controller layout">
  <img src="docs/screenshots/game-commands.jpg" width="400" alt="Game commands for Lilipalace on iPad: the game's own Skip, Skip Setting, and Text Speed menu items">
  <br><sub>iPad: the VNDegen menu and its Game commands</sub>
</p>

## Hidden games

Games marked Hide leave the library until it is unlocked with Face ID, Touch ID, or the app passcode, and the library locks again when VNDegen goes to the background. [docs/library.md](docs/library.md#hidden-games) has the details.

<p align="center">
  <img src="docs/screenshots/unlock.jpg" width="200" alt="Passcode keypad for unlocking hidden games on iPhone, with a controller focus ring on the 4 key">
  <br><sub>iPhone: the passcode keypad, with controller focus on one key</sub>
</p>

## Controls

In a game, every button from the touch gamepad or a real controller reaches the game as an Xbox controller button, read by the game's own gamepad support. Engines that read no gamepad start with a layout of keys and clicks instead: "Visual novel" for most visual novel engines, such as KiriKiri, NScripter, Artemis, SiglusEngine, RealLive, AliceSoft, EAGLS, IPAC, Ikura GDL and SystemAoi, "Mouse" for Flash, Twine, PJADV and Eushully AGE, "RPG Maker controls" for RPG Maker XP, VX, VX Ace, and Smile Game Builder, and Steam's Keyboard and Mouse layout for TyranoScript. Each game has its own control method (Automatic, Touch gamepad, Mouse, or Controller) and its own button mapping, where any button can send another button, a key, a click, the mouse wheel, or mouse movement.

| In the library and the VNDegen menu | Controller | Keyboard |
|---|---|---|
| Move | D-pad or left stick | Arrows or WASD |
| Confirm | A | Return or Space |
| Cancel | B | Escape or Backspace |
| Menu | Y or Menu | Tab |
| Open the focused game's menu | X | |
| Previous and next page | LB and RB | Q and E, or Page Up and Page Down |
| Open the VNDegen menu in a game | Home, and View while the menu is open | Backtick (`` ` ``) |

A controller's Home button, the touch gamepad's house button, the small menu button in the corner, and the backtick always open the VNDegen menu, so a mapping cannot lock you out. On a Mac, the window's close, minimise and zoom buttons hide while a game plays and show again while the menu is open. The small menu button starts in the top right corner. Drag it to move it, and it settles in the nearest corner, which the game keeps the next time it starts. With VoiceOver, its Move to next corner action steps it round the corners. [docs/controls.md](docs/controls.md) has every layout, the controller layout sheet, and each engine's keys.

<p align="center">
  <img src="docs/screenshots/kamidori-iphone.jpg" width="820" alt="Kamidori Alchemy Meister, an Eushully AGE game, on its title screen in landscape on iPhone, played with the Mouse control method, where a tap clicks where it lands">
  <br><sub>iPhone in landscape: Kamidori Alchemy Meister</sub>
</p>

<p align="center">
  <img src="docs/screenshots/touch-controls.jpg" width="560" alt="The touch gamepad on iPhone in landscape, with a cross D-pad, Xbox A B X Y buttons, LB RB LT RT shoulder buttons, a home button, and View and Menu buttons, beside and over a story scene in False Myth 2, a Wolf RPG Editor game. LT and View show the Esc and V keys its suggested layout sends">
  <br><sub>iPhone in landscape: the touch gamepad over False Myth 2</sub>
</p>

## No Socks RPG on every device

This section is here because I really like the game and Socks is hot. No Socks RPG, an RPG Maker MZ game, needs no setup in VNDegen. Its Steam art, description, screenshots, and trailer arrive on their own through keyless Steam metadata, and the game runs unmodified from its PC folder, with its own save files.

<p align="center">
  <img src="docs/screenshots/nosocks-ipad-game-page.jpg" width="820" alt="No Socks RPG's game page on iPad in landscape: Steam hero banner and logo, Play, Artwork, Find metadata, Saves, Hide, Open in Files, Engine files, and Remove buttons, an RPG Maker MZ badge, the Steam description and tags, the Steam trailer as a card with a play button ahead of the Steam screenshots, with part of one screenshot blurred, and a details card with developer, publisher, release date, the detected RPG Maker MZ engine, and the in-game orientation">
  <br><sub>iPad: No Socks RPG's game page, with its Steam trailer ahead of the screenshots</sub>
</p>

<p align="center">
  <img src="docs/screenshots/nosocks-iphone-touch.jpg" width="820" alt="No Socks RPG in landscape on iPhone, loaded from a save on the beach map beside a tent and market stall, with the touch gamepad over it: LT, LB, home, View, Menu, RB, and RT buttons, a cross D-pad, and Xbox A B X Y buttons, with RT labelled Space">
  <br><sub>iPhone in landscape: No Socks RPG on the beach with the touch gamepad</sub>
</p>

<p align="center">
  <img src="docs/screenshots/nosocks-duo-portrait.jpg" width="420" alt="No Socks RPG in portrait on the iPhone Duo's inner display, loaded from a save in the snowy town of Frostwind with log cabins, wreaths, a candy cane, two nutcracker guards, and a pig, with the game across the top of the screen and the touch gamepad below it: LT, LB, home, View, Menu, RB, and RT buttons, a cross D-pad, and Xbox A B X Y buttons, with RT labelled Space">
  <br><sub>iPhone Duo inner display in portrait: No Socks RPG in Frostwind, with the touch gamepad below the game</sub>
</p>

<p align="center">
  <img src="docs/screenshots/nosocks-iphone-menu.jpg" width="820" alt="The VNDegen menu over No Socks RPG on iPhone in landscape: Resume, Cheats, and Quit to library, and the Controls section with Auto, Gamepad, Mouse, and Controller, and Controller layout">
  <br><sub>iPhone: the VNDegen menu over No Socks RPG</sub>
</p>

<p align="center">
  <img src="docs/screenshots/nosocks-skates.gif" width="360" alt="An animated clip from No Socks RPG, looping: a woman with animal ears seen from behind, her hands behind her head, swaying from side to side, with the bottom of the picture blurred">
  <br><sub>No Socks RPG's Skates clips, two of the game's see-through movies, which VNDegen converts the first time they play</sub>
</p>

## Documentation

- [library.md](docs/library.md): adding games, library folders, layouts, hidden games, and metadata sources
- [controls.md](docs/controls.md): control methods, controller layouts, a game's dialogs, and Game commands
- [cheats.md](docs/cheats.md): what the Cheats page does in each engine
- [engines.md](docs/engines.md): each engine's detection, runtime, saves, and known limits, with more in [rgss.md](docs/rgss.md), [artemis.md](docs/artemis.md), [siglus.md](docs/siglus.md), [godot.md](docs/godot.md), [flash.md](docs/flash.md), [htmlvn.md](docs/htmlvn.md), [construct.md](docs/construct.md), [nscripter.md](docs/nscripter.md), [wolfrpg.md](docs/wolfrpg.md), [system3.md](docs/system3.md), [system4.md](docs/system4.md), [nekosdk.md](docs/nekosdk.md), [yuris.md](docs/yuris.md), [n2system.md](docs/n2system.md), [tmrhiro.md](docs/tmrhiro.md), [ipac.md](docs/ipac.md), [ikura.md](docs/ikura.md), [eagls.md](docs/eagls.md), [exhibit.md](docs/exhibit.md), [bruns.md](docs/bruns.md), [age.md](docs/age.md), [bsx.md](docs/bsx.md), [pjadv.md](docs/pjadv.md), [anim.md](docs/anim.md), [systemaoi.md](docs/systemaoi.md), [smilegame.md](docs/smilegame.md), and [unity.md](docs/unity.md)
- [video.md](docs/video.md): movie decoding and the see-through clip converter
- [ludusavi.md](docs/ludusavi.md): setting up and using Ludusavi backups
- [fonts.md](docs/fonts.md): the Windows font substitutes
- [frame-rate.md](docs/frame-rate.md): frame rate checks of each engine
- The `*-cleanroom.md` files beside each engine's notes: where the knowledge behind VNDegen's own runtimes came from
- [development.md](docs/development.md): building, the project layout, and adding an engine
- [roadmap.md](docs/roadmap.md) and [releases/](docs/releases/): the plan and each release's notes

## License

VNDegen's own code is under the MIT License (`LICENSE`). The engines and libraries built into the app keep their own licenses. A build that includes a GPL component is distributed as a whole under that GPL. Settings, Licenses lists the license of every third-party component in the app, and where to get the source. The LGPL libraries are in frameworks of their own, and [docs/relinking.md](docs/relinking.md) says how to replace one; each release attaches their exact source. This is not legal advice.
