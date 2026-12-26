# The library

The library lists every game in VNDegen's games folders, with its artwork, and Play starts it. This page covers adding games, the library's layouts and menus, hidden games, and where artwork and metadata come from.

## Adding games

In an empty library, choose **Import a file** for an archive or installer, or **Add library folder** for a folder containing game folders. **Copy games manually** shows the built-in folder and the Rescan button.

Put each game in its own folder, named as you want it to appear. The folder name is the game's identity, so the same game copied to several devices keeps its artwork and settings on each. Renaming a game's folder only in case, such as `my game` to `My Game`, keeps its record. The one exception is a game whose folder name a game in another library folder already has, described under [Other folders](#other-folders).

- **iPhone and iPad.** Open the Files app, then On My iPhone (or iPad), VNDegen, Games, and copy the game folders there.
- **Mac.** Copy the game folders into `~/Games/VNDegen`. It sits outside `~/Documents` so iCloud Drive does not upload your games.
- **From an archive.** Add game in the library unpacks a zip, RAR, or 7z into the library. You can also drag an archive from Files or Finder onto VNDegen, or open it in VNDegen from the Files Share menu or with Open With on a Mac.
- **Archive copied into VNDegen's folder.** Copy a zip, RAR, or 7z into On My iPhone (or iPad), VNDegen, or its Games folder. On a Mac, copy it into `~/Games/VNDegen`. The library lists it under Ready to import, and its Import button opens the import with the archive chosen. "Delete archive after import" starts on for these archives. Use this when choosing an archive, dropping it, or opening it in VNDegen does nothing, which happens on some sideloaded installs.
- **From an installer, a disc image, or a packed .exe.** See [Installers and disc images](#installers-and-disc-images).

VNDegen rescans every library folder on launch, on pull to refresh, with Rescan in Settings, and when you return to the app from the background. Switching back to it otherwise, as after a Face ID prompt, Control Center, or another app on a Mac, rescans only when something was added to or removed from its own games folder meanwhile. During a rescan the library shows at once the games the last scan found whose folders are still there, with the engine that scan found, and games in an added folder as that folder last listed them until it answers. A game added since the last scan appears when the rescan has recognized its engine, so a library imported for the first time stays empty until then. A game with no confident metadata match is searched again only when its title changes or VNDegen restarts, or at the next rescan when a source didn't answer its search.

A rescan lists each game folder three levels deep, with whether each entry is a folder, and detection answers from that listing where it can. It looks at four games at a time, so a slow share or an old phone isn't asked for much at once.

## Installers and disc images

VNDegen adds a game from its GOG installer, from an ISO disc image, or from an RPG Maker game packed into one `.exe`, without running anything. It reads the installer like an archive and unpacks only the game's files into the library. Add game takes the installer the same ways it takes an archive: Choose file, a drop, Open in VNDegen, or Ready to import.

- **GOG installers** are `setup_<game>_<version>_(<number>).exe`, often with `-1.bin`, `-2.bin` parts beside it. Choose the `.exe`. On a Mac, and for files in VNDegen's own folder, VNDegen finds the `.bin` parts beside it. Elsewhere on an iPhone or iPad, choose the `.exe` and every `.bin` together. A missing part is named before anything is unpacked.
- **Add-ons.** Many GOG games come with a second installer, such as an "unrated" one, that adds files to the main game. When the add-on sits beside the main installer, or you choose both, the import shows "Include" with the add-on's name, on by default, and puts both into one game folder. An add-on chosen on its own is refused: choose it together with the main installer.
- **Inside an archive.** When an archive holds only an installer, such as a GOG download repacked as a RAR, VNDegen offers to unpack the game from it after extracting the archive. The game is named after the installer's title, such as Dark Elf Historia for `game-dark.elf.historia-(71868).rar`, unless you changed the folder name before the import. The installer and the game are both on the device until the import ends, so the space needed is about the installer's size plus the game's. The installer copy is deleted when the import ends.
- **Names and languages.** The game folder is named after the game's GOG title. A multi-language installer unpacks the files for your device's language when it has them, otherwise its default language.
- **What stays out.** Installer helpers, the uninstaller, GOG's support files, and redistributables such as DirectX are left out, and nothing is written to a registry. The games VNDegen runs don't need any of that.
- **Deleting the installer.** "Delete installer after import" works as for archives: it's offered for installers in VNDegen's own folders, starts on for ones under Ready to import, and deletes every part of each installer that was unpacked.
- **Games packed into one .exe.** Some RPG Maker MV and MZ games come as one large `.exe` made with Enigma Virtual Box, holding the whole game, usually in an archive with a readme and an empty `www/save` folder beside it. Choose the `.exe`, or the archive it came in. VNDegen reads the game's files out of the `.exe` and leaves out the NW.js files a PC needs to run it. From an archive, VNDegen offers to unpack the game after extracting the archive, also when the archive wraps the `.exe` in two folders, such as `GAME-RJ206092/Game ver1.00/`, keeps the archive's other files, such as saves in `www/save`, and deletes the `.exe` when the import ends, so the space needed is about the `.exe`'s size plus the game's. A game chosen as an `.exe` is named after the title in its data, and one from an archive after the archive. Saves stay in `www/save`, where the PC version writes them beside its `.exe`, so they move between the two. "Delete .exe after import" works as for installers.
- **ISO disc images** unpack like archives. A disc that holds its game as plain files, such as Mizuiro, becomes a game folder.
- **Electron installers.** Some RPG Maker MZ games ship as an Electron app inside an NSIS installer made with electron-builder, such as The Titjob Apparition of the Midnight School's `midnightschool.exe`. Choose the `.exe`, or the archive it came in. VNDegen reads the app out of the installer without running it, and from an archive unpacks it beside the archive's readme and deletes the `.exe`, as for a game packed into one `.exe`. Electron keeps the game in `resources/app.asar`, which VNDegen unpacks into `resources/app` when it holds an RPG Maker MV or MZ game, skipping the fake entries some games add to stop unpackers. The game's PC saves live in the Electron profile, not in files, so they can't be brought over.
- **RPG Maker VX Ace's compressed game data.** VX Ace can save a game as one `.exe`, a cabinet appended to a small extractor, such as Succubus Hunt!'s `SH_v180101.exe`. Choose the `.exe`, or the archive it came in. VNDegen reads the game out of the cabinet with a CAB and LZX reader of its own, and from an archive unpacks it beside the archive's readme and deletes the `.exe`, as for a game packed into one `.exe`. Cabinets compressed with MSZIP or Quantum, which VX Ace doesn't write, get a message saying so.
- **Games zipped for NW.js.** A Construct game exported for NW.js, such as Dungeon Vixens from GOG, keeps its web files zipped in `package.nw`. VNDegen unpacks that file into a folder of the same name when it imports the game, so the space needed is about twice the zip's size for a moment.
- **BIN/CUE disc images** unpack the same way: choose the `.cue`, and VNDegen reads the data track of the `.bin` it names (on an iPhone or iPad outside VNDegen's own folder, choose both). A CD that starts an installer from `autorun.inf` and keeps the game in one folder, such as Lightning Warrior Raidy's `RAIDY`, becomes a game folder of just that folder, leaving out the installer and extras such as trailers.

What VNDegen can't unpack, and says so when you choose it: other installer kinds (Inno Setup 6, NSIS installers other than electron-builder's, InstallShield, MSI, Setup Factory), repacked installers, whose files are packed with tools that only run on Windows, installers protected with a password, games packed with Enigma Virtual Box's file compression turned on, and MDF/MDS or UDF-only disc images, BIN/CUE images whose data track doesn't start its .bin file. Install those on a computer and copy the game's folder instead.

## Other folders

Settings, Library folders, Add folder adds a folder of game folders from anywhere the system's folder picker reaches: an external drive, a server connected in Files or Finder, or another folder on the Mac. Each game in it is a subfolder, as in VNDegen's own folder. Add game asks which library folder to unpack an archive into when there is more than one.

On iPhone and iPad, VNDegen keeps a bookmark with permission to read and write the folder, since games write their saves into their own folders, and keeps that permission from launch until you remove the folder. On a Mac the bookmark finds the folder again after it is moved or renamed.

A folder that can't be reached, such as an unplugged drive, keeps its games in the library, shown as unavailable with the reason, and they come back on the next rescan once the drive or server is back. Remove takes a folder's games out of the library and leaves its files alone. A removed folder that is added back gets its games' records back.

Two folders can each hold a game of the same name, even when the names differ only in case. The second one's library ID adds its folder's name, so each keeps its own artwork, saves, and settings, and that game's identity is local to the device.

Known limit: on a Mac, if an added folder is moved and another folder is made at its old path, VNDegen finds the new one there, because macOS resolves a bookmark by path first. Remove that folder and add the right one.

## What the library keeps

`library.json`, in VNDegen's Application Support folder, keeps each game's artwork, play time, hidden flag, metadata, and settings, and `folders.json` the folders you added. A value VNDegen doesn't know, such as a button action or metadata source from a newer version, is dropped from that one game, which keeps everything else. A record that can't be read at all is written back unchanged. A file that isn't JSON at all is set aside beside it as `library.unreadable-<time>.json` or `folders.unreadable-<time>.json` and never overwritten, and one that exists but can't be read leaves the library unsaved until the next launch.

A change to one game doesn't rewrite `library.json`. It goes as one line, with only the changed game's record, to `library.journal` beside it, and the journal is folded into `library.json` with an atomic write once it grows as large as `library.json` (at least 256 KB), 5 seconds after the last change, when the app goes to the background or quits, and at launch. Matching a new library therefore writes each record a few times instead of the whole library for every change. The journal's first line names the exact `library.json` it was written over, by size and a digest of its bytes, and a journal that doesn't match the `library.json` beside it is dropped, so a journal left by a quit between the fold's write and its removal of the journal, or by a VNDegen that was killed before an older version rewrote `library.json`, never overrides newer data. A line cut short by a kill or a full disk is skipped and never hides the lines after it. A change whose line couldn't be written goes again with the next change, and a fold that fails keeps both files. An older VNDegen reads only `library.json`, so after a kill it misses the changes still in the journal, which are at most those since the last fold.

## Removing a game

Remove from library, in a game's menu or on its page, deletes the game's folder after asking: on a Mac it goes to the Trash, and on iPhone and iPad it is deleted for good. Saves the game writes inside its own folder go with it. The saves VNDegen keeps in its own data folder for the game stay, and so do its artwork, play time, and settings, so copying the folder back restores it.

## Removing engine files

RPG Maker MV and MZ, TyranoScript, Visual Novel Maker, Construct 3, and Ren'Py games ship PC engine files that VNDegen doesn't use. Remove engine files, in a game's menu or on its page, lists them with the space they take and asks before removing anything. An archive you import asks once, when the game it adds has any. The game keeps running in VNDegen, but it won't run on a PC from that folder afterwards.

| Engine | Average saved per game | What goes |
|---|---|---|
| RPG Maker MZ | 295 MB | NW.js |
| RPG Maker MV | 148 MB | NW.js |
| TyranoScript | 183 MB | NW.js or Electron |
| Visual Novel Maker | 202 MB, one game | NW.js or Electron |
| Construct 3 | 150 MB, two games: 299 MB for Dungeon Vixens and 0.9 MB for Transpile Girl Rescue Operation! | NW.js, or the WebView2 wrapper's `.exe` and DLLs |
| Ren'Py | 88 MB | The Windows, Linux, and Mac libraries in `lib/`, and the `.exe` and `.app` launchers |

The averages come from the maintainer's library. Each plugin names exactly what it may remove, and anything else stays, including saves, the game's own data, and whatever a mod or a translation added, such as a picture or a settings file left in `lib/`. The exception is a program, Python, or certificate file a mod put in one of Ren'Py's `lib/` folders, which VNDegen can't tell from the engine's own. VNDegen loads nothing from those folders, so the game runs as before, but the mod's file is gone. An `.exe` under another name goes only when it's the one file of 30 MB or more beside the runtime's files. A Construct WebView2 game's wrapper `.exe` goes when it's the only `.exe` and under 10 MB. A game packed entirely inside its `.exe` isn't detected as these engines and offers nothing. Nothing is offered without the game's data on disk, and no `.exe` of 250 MB or more is offered. Known limit: a smaller `.exe` that holds more of the game than its loose files is treated as the runtime. No library game is laid out that way. An RPG Maker, TyranoScript, Visual Novel Maker, or Construct game inside wrapper folders, a Visual Novel Maker web export, or a Construct HTML5 export, offers nothing either, so its runtime stays. The other engines list nothing, because VNDegen reads their `.exe` and `.dll` files or names to recognize or run a game, or because there is little to gain.

Where the files go depends on where the game is:

- **Mac.** They go to the Trash. The space comes back when you empty it.
- **iPhone and iPad.** They are deleted for good.
- **iCloud Drive.** The removal reaches every device on that iCloud account. iCloud Drive's Recently Deleted should keep the files for about 30 days. Files not downloaded yet are measured and removed without downloading them.

VNDegen shows the reason and removes nothing for a folder that can't be reached, one it can't write to, a network share, or a cloud service other than iCloud Drive. On iPhone and iPad that also covers folders you added from On My iPhone or iPad outside VNDegen's own folder, because VNDegen can't tell those from another provider's. VNDegen's own Games folder isn't affected. If some files can't be removed, it lists them with what it did remove. A game whose engine you assigned by hand offers nothing.

## Video cache

RPG Maker MV and MZ clips with transparency are converted the first time they play, and kept in a cache outside the game folder. The cache holds up to 512 MB, dropping the clips used least recently, and isn't backed up. Clear video cache in Settings empties it, and a clip then converts again the next time it plays. [engines.md](engines.md#rpg-maker-mv-and-mz) has more.

## Layouts

The view button in the top bar, or in the side bar described below, steps the library through four layouts:

- **Featured** puts the focused game's hero art, logo, and Play button above the shelves.
- **Capsule rows** shows shelves of large portrait capsules.
- **Header list** stacks each game's wide header art, in as many columns as the screen allows, each at most 480 points wide.
- **Grid** shows every game's capsule in a dense grid, three to a row on iPhone and more on wider screens, with the number of games beside All games. Tiles stop growing at a little more than the shelves' capsule size, and a wider screen adds a column instead.

iPhone starts on Header list, iPad on Capsule rows, and Mac on Featured, and each device remembers its choice.

The hub adapts to iPhone portrait and landscape, both iPhone Duo displays, iPad, and Mac windows of any size. Folding the Duo or rotating the iPad keeps your place. On iPad, VNDegen also runs in a window of its own, at any size iPadOS allows. The library, game pages, the in-game menu, the touch gamepad, and every engine fit the window and keep clear of its window controls. On a Mac, a game fills the whole window, so the close, minimise and zoom buttons hide while it plays and come back in the library, on game pages, in Settings, and while the VNDegen menu is open. Command-W, Command-M, the menu bar and full screen work as usual.

### iPhone Duo

VNDegen follows the [DuoApps patterns](https://www.duoapps.com/patterns/) for the iPhone Duo, and decides by the space it has and the regions the system reserves, never by the device:

- **Side bar.** Where the system puts its own bars in a vertical column, the hub does too: on the outer display in both orientations, and on the inner display held as a book. The library's Add game, view, lock, and Settings buttons, and Back on game pages and in Settings, sit in that column on the camera's side, grouped on capsules and clear of the camera. When the column is too short for them all, the last ones move into a More menu. Held upright, the inner display keeps the top bar. Sheets put Done in the same column, and on the inner display, where sheets sit in the middle of the screen, keep it at the top.
- **The fold.** Partly folded, nothing VNDegen draws to be tapped sits on the fold. The VNDegen menu moves to the right half, or below a fold across the screen. Settings and the game page's buttons keep to the left half, and the passcode keypad sits below a fold across the screen, with its title above. Scrolling lists may pass over the fold.
- **Columns.** On a display that folds, the grid and the header list show an even number of columns, so the fold falls between two, and while partly folded the gap there widens to the fold's width. On the inner display held upright the grid shows six columns where it would otherwise show five.
- **Game page.** The banner follows the width, between 180 and 540 points tall, and never the screen's height.
- **The VNDegen menu** scrolls when it is taller than the screen, as on the closed Duo held on its side, so every button stays in reach.
- **Games held sideways.** Where the window keeps a column for a camera down one side, as on the closed Duo held on its side, a game uses the display's full width by default, fitted to its shape and centred, and the camera may cover a corner of it. **Game picture** in Settings, shown only in that pose, and the Picture row of the VNDegen menu switch to **Clear of the camera**: the game fits either the full width below the camera's housing (above it when the camera is at the bottom) or the area beside the camera's column, whichever shows its picture larger, so none of it is covered. A 4:3 game sits beside the column and a wider one below the housing. Every engine that draws a game in VNDegen's view reports its picture size: its own resolution, such as KiriKiri's and TyranoScript's `scWidth` and `scHeight`, Ren'Py's screen size, Godot's viewport, a Flash movie's stage, or a web game's canvas, and again when the game changes it. Until it has, the game sits beside the column. Twine stories, which are laid out as pages and fill either area, report none and sit beside it. At Full width the touch gamepad and the small menu button spread across the whole display as on an iPhone in landscape, with the same margin from each edge. A button that would cover the camera or its housing, which the system reports as regions to keep clear, moves the shorter way off it and never onto another button: with the camera at the bottom right, the A, B, X, Y cluster sits a few points further left, and the small menu button in the camera's corner sits just below the housing (above it when the camera is at the bottom). At Clear of the camera they stay inside the safe area. Switching, rotating, and opening or closing the Duo keep the game running.

Opening, closing, and folding keep the library's place, an open sheet, a game page's position, and a running game.

## The game menu

A long press on a game in any library layout, a right click on a Mac, or X on a controller opens a menu with Play, Open game page, Change artwork, Find metadata, Hide or Unhide, Show in Finder or Open in Files, Remove engine files for the engines that list any, and Remove from library.

<p align="center">
  <img src="screenshots/game-menu.jpg" width="260" alt="The menu a long press opens on Siren's Call, a Visual Novel Maker game, on iPhone: Play, Open game page, Change artwork, Find metadata, Hide, Open in Files, Remove engine files, and Remove from library">
</p>

## Hidden games

Games marked Hide disappear from the library until it is unlocked with Face ID, Touch ID, or an app passcode. The library locks again when the app goes to the background.

Once a passcode or Face ID or Touch ID guards the library, the unlock screen never offers to set a new passcode instead. When neither can be used at that moment, such as Touch ID on a MacBook with its lid closed, or a passcode the Keychain can't read yet, it asks for the device passcode or the Mac's password, and so does setting a passcode in Settings. After five wrong passcodes, each further try waits longer, from 30 seconds up to 15 minutes, also across relaunches.

## In-game orientation

On iPhone, games lock to landscape by default. On iPad the lock applies only when VNDegen is full screen. In a window, tiled or not, a game follows the window's shape. You can change the setting globally or per game: Landscape, Portrait, or Follow device.

A game starts only once the screen has turned to its orientation, so its first frame is drawn at its final size. Games that read the screen size only once at start, such as Warding Witches, would otherwise keep a portrait layout on a landscape screen when started from an iPhone held upright. On an iPad held the wrong way in full screen, the game waits behind the rotate hint until the iPad is turned. In a window it starts at once. When iOS refuses to turn the screen, as iOS 27.4 beta does on the iPhone Duo, the game starts in the orientation the screen has.

## Artwork and metadata

VNDegen fetches capsule, hero, logo, header, and icon art plus descriptions, developers, release dates, genres, screenshots, and trailers from the Steam store, SteamGridDB, IGDB, and VNDB. Every artwork slot can be replaced with another source's image or one imported from Photos or Files.

Steam and VNDB work without setup. SteamGridDB and IGDB need keys, entered in Settings, Metadata Sources. The keys are stored in the Keychain.

- **SteamGridDB.** An API key from your SteamGridDB profile preferences.
- **IGDB.** The client ID and secret of a Twitch developer application.

The hub decodes each image off the main thread at the size it is drawn and keeps the decoded copies in memory, up to 256 MB of pixels. Core Animation keeps its own copy of each image it has drawn, so the hub's artwork can take about twice that. Past the limit, the least recently used images go first and are decoded again if they come back into view. That keeps about the last eight screens of the Grid layout on a 4K Mac display, five on a 5K one, and eleven on a 13 inch iPad. While the Grid stays open, SwiftUI keeps the tiles that have scrolled past, with their images, so the limit governs what stays once you leave it.

Games without metadata are looked up one at a time, the most recently added first, so a game you add is looked up next, even while VNDegen is still going through others. Games added in the same minute, such as a whole folder, go in library order.

A game page's About section takes its description, genres, and screenshots from Steam, or from IGDB when Steam has none, and its trailers from Steam. The match you confirm in Find metadata supplies the other details, and the remaining sources fill any gaps. A game matched before trailers existed gets them the next time its page opens, and keeps the rest of its details.

When a source stops answering, as when its server hangs, the first game to reach it pays one 20 second timeout, and the games after it skip that source at once. VNDegen tries it again after 10 seconds, then less and less often up to once a minute, and uses it again as soon as it answers. A game matched meanwhile gets what the other sources have. `library.json` marks it, and VNDegen looks it up again after the pass that matched it, at each rescan, and at the next launch, until every source has answered. That fills what was missing and replaces only art VNDegen picked during the outage, never art or a match you chose. While the source is still down, each of those tries stops at the first game. A search, a match, or an artwork pick you start yourself always asks every source.

The trailers and screenshots fill a grid whose column count follows the window: two on an iPhone held upright, and more on an iPad or a wide Mac window, where tiles drawn wider than Steam's thumbnails load the full-size image. Trailers come first, each a card with a play button and the trailer's name. A long list shows two rows and a Show all button. A tap, a click, or A on a screenshot opens it full screen. Swipes, the arrow buttons and keys, and a controller's left and right move between screenshots, and B, Escape, or the close button go back to the page.

A tap, a click, or A on a trailer plays it full screen in Apple's own player, streamed from Steam, with the player's controls for touch and the pointer. A, Return, or Space pauses and plays, a controller's left and right, LB and RB, or the arrow keys skip back and forward ten seconds, and B, Escape, or the close button stop the trailer and go back to the page.
