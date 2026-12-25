# Development

How to build VNDegen, how the source is laid out, and how to add an engine. [engines.md](engines.md) describes how each engine runs today, and [roadmap.md](roadmap.md) the agreed plan.

## Building

You need a Mac with Xcode 27, [XcodeGen](https://github.com/yonaskolb/XcodeGen) (`brew install xcodegen`), Go (`brew install go`) for the rclone library that save sync uses, and rustup (`brew install rustup`) for the engines written in Rust. Run `scripts/build.sh` on that Mac:

```sh
scripts/build.sh test      # package tests
scripts/build.sh mac       # macOS app in build/mac/Build/Products/Debug/
scripts/build.sh ios-sim   # iOS simulator app in build/sim/Build/Products/Debug-iphonesimulator/
scripts/build.sh ipa       # unsigned build/VNDegen.ipa
```

`scripts/build.sh test` also runs the file name lookups' unit tests on a case-sensitive disk image. It prints every failing Swift test with its message and each test target's summary, and keeps the whole `swift test` output in `build/swift-test.log`. It exits non-zero when any test target's run failed, read from that log as well as from `swift test`'s status. A caller that pipes it, as `scripts/remote.sh scripts/build.sh test | tail`, gets the last command's status unless it sets `pipefail`.

### What a build makes first

- **KiriKiri.** Every app build first builds the KiriKiri engine into `build/kirikiri` with `scripts/kirikiri-engine.sh`, which does nothing when the engine is up to date. Its dependencies come from vcpkg, cached in `~/Library/Caches/VNDegen`, so the first build takes a while and later ones skip it.
- **Godot.** Every app build first builds Godot 3 and 4 into `build/godot` with `scripts/godot-engine.sh`, which does nothing when its inputs haven't changed. The Godot sources and SCons are cached in `~/Library/Caches/VNDegen/godot`, SCons in one venv per Python and SCons version that builds share and never change once made, and each build folder gets its own work folder there, so builds of different branches don't rebuild each other's objects. A first build in a new folder compiles Godot from scratch, which can take a Mac's load past 500, so run it where nothing else is going. `VNDEGEN_GODOT_CACHE` moves the cache.
- **Rust engines.** Every app build first builds the Artemis engine (`scripts/artemis-engine.sh`), siglus_rs (`scripts/siglus-engine.sh`) and the ANIM engine's E-mote library, eluna behind VNDegen's C interface in `Engines/ANIM/vnemote` (`scripts/anim-emote.sh`, into `build/anim/VNEmote.xcframework`). Each installs its pinned Rust toolchain and the Apple targets through rustup when they are missing, and does nothing when its inputs haven't changed. The E-mote library's crates are vendored in `Engines/ANIM/vendor`, so its build never fetches.
- **Alpha clips.** Every build makes the VP9 decoder the RPG Maker clip converter links, with `scripts/alpha-video.sh`, from the libvpx source in `Engines/Shared/third_party`. It builds the decoder alone, as a static library in `VPX.xcframework`, so libvpx links into the app's executable and the app embeds no framework for it.
- **rclone.** Every build first makes rclone's library from `Packages/VNDegenKit/Rclone/` for iPhone, iPad, the simulator, and the Mac (`scripts/rclone-runtime.sh`, kept until its sources or the Go version change).
- **Ren'Py.** The macOS build downloads the two Ren'Py SDKs once, checks their SHA-256, and copies the trimmed runtimes into the app (`scripts/renpy-runtime.sh`, cached in `~/Library/Caches/VNDegen/renpy-sdk`). iOS builds also download Ren'Py's iOS libraries (renios) and link them into the app. `scripts/build.sh` does that before it builds. In Xcode, run `scripts/renpy-runtime.sh build/renpy ios` once first.
- **Ruby.** Every build also makes the Ruby interpreter the RPG Maker XP, VX, and VX Ace runtime links, `Packages/VNDegenKit/build/RGSSRuby.xcframework`, with `scripts/rgss-ruby.sh`, which does nothing when it is up to date. It downloads Ruby's release, checks its SHA-256, applies the patches in `Engines/RGSSRuntime/patches`, and builds it static for the Mac, iPhone and iPad, and the simulator. The first build takes about 15 minutes. `Engines/RGSSRuntime/host` builds the runtime for Linux with a headless test tool, after `scripts/rgss-ruby.sh build/rgss linux`.

### License notices

Each bundled runtime writes the license notices of the code it links into `build/<runtime>/licenses/` (Ren'Py writes `build/renpy/licenses-mac/` and `build/renpy/licenses-ios/`): `scripts/rclone-runtime.sh` for rclone and its Go modules, `scripts/renpy-runtime.sh` for Ren'Py and its libraries, and `scripts/app-licenses.sh` for code built into the app itself. `scripts/build.sh` stops an app build when one of them wrote none. Where the texts come from is in `scripts/licenses/README.md`.

### Building from another machine

`scripts/remote.sh` copies the checkout to a Mac over SSH and runs a command there. Several arguments reach the command as they are, spaces and quotes included, and a single argument runs as a shell command line, such as `'make && make test'`. For example, `VNDEGEN_MAC=my-mac.local scripts/remote.sh scripts/build.sh ipa`. `scripts/sim.sh` boots a simulator, installs the app, copies a game in, and launches it. When [simslim](https://github.com/MobAI-App/simslim) is on the PATH, `sim.sh boot` slims a simulator it creates with `simslim on --except search`, before its first boot. The slim simulator runs about 90 processes and 1.2 GB with a game open instead of about 250 and 3 GB, and the setting survives later shutdowns and boots. The `search` services stay on because without them the Files picker opens on a Recents view that fails to load. Simulators that already exist are left as they are, and `simslim off <udid>` makes one stock again.

The DEBUG launch argument `-forceOrientation landscape` asks the scene to turn to landscape. iPadOS 26 and later refuse that request for an app that supports multitasking, as VNDegen does, so on an iPad simulator the app stays as it is and logs "FORCEORIENT refused" with the reason. Rotate an iPad simulator from outside the app instead, such as with agent-device's `orientation landscape-left`. A game then locks in landscape as it does when a real iPad is turned.

### Testing helpers

- `scripts/renpy-compat.sh <folder>` boots every Ren'Py game in a folder and prints which runtime each got and whether it reached its main menu.
- `scripts/renpy-hook-test.sh` checks VNDegen's Ren'Py hook on both runtimes.
- `scripts/case-check.sh` sets up the file name case check described [below](#file-name-case).

A DEBUG build takes `-libraryRoot <folder>`, which points the app at a separate library so test runs never touch `~/Games/VNDegen`, and `-autolaunch "<game folder name>"`, which starts a game directly.

On a Mac whose foreground belongs to another app, such as a shared build Mac, a DEBUG app launched from a shell is never the active app, so a web game's page never has focus. Launch it with `-ignoreOcclusion YES` for web engine checks there. The page then keeps running while no window shows, and `document.hasFocus()` reports true, as in a focused window. Without it, RPG Maker MZ advances no Effekseer animation, since it does that only while the page has focus, and a game that keeps its scene running without focus, as Fallen Kunoichi does, waits forever on an animation that says to wait (#195). Stock MZ stops its whole scene while the page has no focus, as on the PC.

### Installing your own build

`scripts/build.sh ipa` makes an unsigned IPA. Sideloadly or AltStore signs and installs it with a free Apple ID. Apps signed that way expire after 7 days and need to be installed again.

### Releases

`scripts/release.sh <version>` publishes a new release from `main` to the [Releases](https://github.com/ChronoStriker1/vndegen/releases) page and adds it to the AltStore source. `scripts/check-public.sh` must pass first, and `release.sh` runs it. `release.sh` refuses a checkout with changes or untracked files, because `remote.sh` sends the working tree to the Mac and the release would build files the tag doesn't hold. Each release's notes are in `releases/`. Packaged builds (`ipa` and `release`) delete the previous built app first, because Xcode keeps files in a built app that the project no longer makes. Compiled objects stay cached. Once a release is up, `release.sh` keeps only the two newest release folders in `build/release`, since every release is on GitHub.

## Project layout

```
App/                      app entry point, icons, Info.plist
Packages/VNDegenKit/
  Sources/VNCore/         shared types: games, the library, the engine plugin contract, input events
  Sources/WebRuntime/     shared host for HTML5 engines: WebKit view, game file serving, Node and NW.js layer
  Sources/FrameHost/      shows CPU-drawn engine frames through Metal and plays their PCM audio, and holds the display
                          link driver, -frameMonitor pacing log, session skeleton and macOS key table the native engines share
  Sources/EngineRPGMaker/ RPG Maker MV and MZ: detection, key mapping, save locations
  Sources/EngineTyrano/   TyranoScript: detection, Electron app.asar reading, save handling, controller mapping
  Sources/EngineRenPy/    Ren'Py: detection, runtime choice, the macOS helper process, the iOS in-app session, and the in-game hook
  Sources/CRenPy/         starts Python and runs Ren'Py inside the app on iOS
  Sources/RenPyCompat/    command-line boot test for a folder of Ren'Py games
  Sources/EngineKiriKiri/ KiriKiri: detection, save locations, and the in-process session on the engine framework
  Sources/CKiriKiri/      vnkk.h, the KiriKiri engine's C interface
  Sources/EngineRGSS/     RPG Maker XP, VX, and VX Ace: detection, the RTPs they need, saves, and the in-process session
  Sources/CRGSS/          VNDegen's RGSS runtime, in C, with vnrgss.h as its interface
  Sources/EngineArtemis/  Artemis: detection, save locations, input, audio, and the in-process session on the engine library
  Sources/CArtemis/       art3m1s_api.h, the Artemis engine's C interface, and the Ogg Vorbis decoder for its audio
  Sources/EngineGodot/    Godot 3 and 4: detection from the pack, save locations, and the in-process session
  Sources/CGodot/         vngd.h, the Godot engines' C interface
  Sources/EngineFlash/    Flash: detection, the projector and movie loading, fonts, and saves for Ruffle
  Sources/EngineNScripter/ NScripter: detection, input, Game commands, saves, and the in-process session
  Sources/CNScripter/     VNDegen's NScripter runtime in C++
  Sources/EngineWolfRPG/  Wolf RPG Editor: detection, input, saves, and the in-process session
  Sources/CWolfRPG/       VNDegen's Wolf RPG Editor runtime in C++
  Sources/EngineAliceSoft/ AliceSoft System 3 and 4: detection, save locations, input, and both sessions
  Sources/CSystem3/       VNDegen's System 3 runtime in C, with vns3.h, its C interface
  Sources/CSystem4/       VNDegen's AliceSoft System 4 runtime in C++, with vns4.h, its C interface
  Sources/EngineNekoSDK/  NekoSDK: detection, save locations, input, and the in-process session
  Sources/CNekoSDK/       VNDegen's NekoSDK runtime in C++, with vnneko.h, its C interface, and each game's menu table
  Sources/RuntimePackages/ downloading, checking, and unpacking runtime packages such as the RTPs, with an Inno Setup reader
  Sources/FontPack/       the Windows font substitutes: the Swift API, and the Chinese and Korean font downloads
  Sources/CVNFont/        links to Engines/Shared/vnfont.[ch], the table reader every engine shares
  Sources/CVNMidi/        links to Engines/Shared/vnmidi.[ch], the MIDI player native engines share
  Sources/CVNVideo/       links to Engines/Shared/vnvideo.[ch], the movie decoder native engines share, and its libraries
  Sources/CVNAlpha/       links to Engines/Shared/vnalpha.[h,mm], which converts VP9 clips with alpha for RPG Maker MV and MZ
  Sources/HubUI/          the library, game pages, settings, and the player screen
  Sources/GameInput/      game controllers, keyboard, and the touch overlay
  Sources/ControllerUI/   controller focus ring, the on-screen keyboard, and controller scrolling
  Sources/Metadata/       Steam, SteamGridDB, IGDB, and VNDB
  Sources/Lock/           Face ID, Touch ID, and passcode
  Sources/SaveSync/       Ludusavi backup and restore
  Sources/Rclone/         Swift calls into rclone's library
  Rclone/                 VNDegen's build of rclone: the Go library with the SMB, FTP, WebDAV and local backends
  Sources/ArchiveImport/  unpacking zip, RAR, and 7z archives into the library
Engines/RGSSRuntime/      the RGSS runtime's Ruby preludes, Ruby patches, Linux test host, and tools
Engines/Artemis/          the vendored art3m1s-core engine and its save format tools; UPSTREAM.md lists every change
Engines/KiriKiri/         the vendored krkrsdl3 engine and VNDegen's C interface to it; UPSTREAM.md lists every change
Engines/Godot/            VNDegen's Godot modules, patches, and test host; UPSTREAM.md lists the pinned sources
Engines/Flash/            Ruffle's web player, built by scripts/ruffle-web.sh, with its patches and licenses
Engines/NScripter/        the NScripter runtime's Linux test host and tools
Engines/WolfRPG/          the Wolf RPG Editor runtime's Linux test host
Engines/System3/          the System 3 runtime's Linux test host: a headless runner and an SDL player
Engines/System4/          the System 4 runtime's Linux test host and tools; UPSTREAM.md lists the vendored libraries
Engines/NekoSDK/          the NekoSDK runtime's Linux test host and tools
scripts/nekosdk/          laygen.py, which reads a PC save and prints a game's save layout
Engines/Shared/           code and data every engine shares: the font table reader and the bundled fonts in fonts/,
                          the MIDI player and SoundFonts, the movie decoder, and the case-insensitive path lookup
docs/                     user and engine docs, the engine survey, release notes, and screenshots
scripts/                  build, remote build, simulator, release, license, and runtime helpers
project.yml               XcodeGen project definition
```

## Adding an engine

An engine is a type conforming to `EnginePlugin` in `VNCore/Engine.swift`:

- `detect(_:)` inspects a folder listing and returns a match with a confidence level.
- `makeSession(_:)` starts the game and returns an `EngineSession`, whose view the hub shows full screen and which receives controller input. A session whose game then fails to start sets `failedToStart` before it calls `onExit`, and one the hub ends before its game has started sets it in `terminate`, so neither launch counts as played. A game that fails to start by itself gives the reason in `startFailureReason` when it knows one, in words the player can act on, such as a missing or unreadable file by name. Back in the library, the hub's alert says "<title> couldn't start." and the reason, made a sentence. Nothing shows when the player left before the game started.
- `saveLocations(folder:dataDirectory:)` tells Ludusavi sync where the engine keeps saves. A location's rule passes the path it maps through `SaveLocation.insideFolder`, which refuses one that names no file or could leave the folder, since restore writes each file at the path the rule returns. `SaveLocation.portableRelativePath` maps the `/VNDegen/<game>/<folder>/<rest>` path a first backup records, and another install's `GameData/<game>/<folder>/<rest>`, to `<rest>`.
- `registrySave(folder:dataDirectory:)`, optional, names one registry key the game's Windows version keeps, such as a Unity game's PlayerPrefs under `HKEY_CURRENT_USER\Software\<company>\<product>`, and a regedit 5 file in the data directory that holds that key's values on this device. Ludusavi sync restores the key's values from a backup's registry data into that file and backs them up from it, changing only that key and keeping every other key the backup holds. The engine applies the file before a launch and rewrites it after. `SaveSync/LudusaviStore+Registry.swift` has the rules, and the `RegistryFile` module reads and writes `.reg` files as Ludusavi does. Only Unity uses it.
- `playLabel(for:folder:dataDirectory:)`, optional, is what the game page's Play button says for that game, such as "Play in CrossOver". Nil keeps "Play". The page reads it off the main thread, as it reads `compatibilityNote`, so it may look at the game's folder.
- `engineFileList(_:)`, with `listsEngineFiles`, names the PC engine files a game can do without, for Remove engine files. It's an allowlist, and optional. List a file only after checking that nothing in VNDegen reads it, including detection, and only from what real games ship. It must not read the files it names, which may not be downloaded. `VNCore/EngineFiles.swift` does the rest, and decides there which kinds of folder are refused.

Add the new plugin to the `engines` list in `App/VNDegenApp.swift`. The detector picks the most confident match, asking plugins in that order and stopping at the first certain one, so `detect(_:)` must have no side effect another plugin relies on. Then add its entry to `PluginInfo.catalog` in `HubUI/Plugins.swift`, which Settings' Plugins page reads for the engine versions it covers, what runs its games, and its license.

An engine that looks fonts up by Windows name resolves them with `vnfont_resolve` from `Engines/Shared/vnfont.h`. It compiles `vnfont.c` into the engine and passes `vnfont_init` the table and folders that `FontPack.table` and `FontPack.folders` give. See [fonts.md](fonts.md).

An engine that plays MIDI music uses vnmidi from `Engines/Shared/vnmidi.h`. It compiles `vnmidi.c`, or depends on the `CVNMidi` package target, and loads the General MIDI SoundFont from `MIDISoundFont.url`, the player's from Settings or the bundled one, with `MIDISoundFont.fallbackURL` through `vnmidi_font_load_fallback`. See [midi.md](midi.md).

An engine that plays movies uses vnvideo from `Engines/Shared/vnvideo.h`, through the `CVNVideo` package target, for MPEG-1 and for Ogg Theora with Opus sound. See [video.md](video.md).

An engine whose runtime runs in VNDegen's process and draws its frames on the CPU, as the NScripter, System 3, System 4, NekoSDK, Wolf RPG and YU-RIS runtimes do, builds its session on `FrameDriver` in FrameHost. The driver owns the `FrameView` and the runtime's engine pointer, plays the sound the runtime mixes, steps it once per display refresh with the whole milliseconds that passed (`MillisecondClock`), and holds the start failure, pause, stop and quit logic those sessions share. The session gives it the runtime's pause and close calls, and keeps its input, its frame step and anything else of its own. `FrameView` draws from three textures made over shared buffers, so an upload is one copy into the next buffer, and it skips the upload and the draw when the next frame has the same size and the same bytes as the buffer on screen, so a runtime that hands over its frame on every tick, as System 4, RGSS and RealLive do, costs one memory compare a tick, and no upload, draw or window server work, while the picture is still. A frame whose draw failed, for want of a drawable or a size, is drawn on the next call even when its bytes haven't changed. Every session that steps on the display link, the GPU engines' too, starts it through `DisplayLinkDriver`. A display link keeps its target, so the session's step closure holds the session weakly. A game's own HTML page, such as NekoSDK's manual or ANIM's help page, which the PC opens in a browser, shows in a sheet over the game through `PageSheet` in FrameHost, and the game waits while it's open. The sheet's web view keeps nothing between visits and loads only files inside the page's folder. A content rule blocks every http, https, WebSocket and FTP load, pictures and scripts included, which navigation decisions alone don't see; WebKit's rule patterns have no alternation, so each scheme has a rule of its own, and the page loads only once the rule is in place, or not at all if it can't be made. A web link goes to the session's `onWebLink` when it gives one (NekoSDK asks before opening the browser, through `WebLinks` in FrameHost, which Godot's `OS.shell_open` uses too) and is refused otherwise (ANIM). However the sheet closes, with Done or a swipe down, its `done` runs once. In a DEBUG build launched with `-frameMonitor YES`, `FramePacing` logs each session's pacing every 10 seconds under its own tag, such as `S3FRAMES` or `KKFRAMES`: display link ticks per second on average and over the slowest 1%, frames drawn when the session reports them, the slowest step, and the target. RGSS's line counts the frames the game drew instead of the ticks, since an RGSS game draws at its own frame rate, often below the display's. On the Mac, every engine's view turns a key's macOS key code into its USB HID usage with `MacKeyCodes`, the one table they share. An engine leaves out what it doesn't want there, as Godot leaves out the backtick that opens the VNDegen menu, and its own input code maps the usage to the game's key.

### File name case

Windows ignores case in file and folder names, so Windows games often ask for `Img/Title.PNG` when the disk has `img/title.png`. iPhone and iPad disks, and case-sensitive Mac volumes, do not ignore case. Every engine plugin must find a game's files, folders, and archive members whatever case the game uses, for reads, writes, existence checks, and folder listings. A write to a name that exists in another case must replace that file rather than create a second one. Use the lookup of the engine's family rather than a new one:

- Swift code, including the web engines' `GameFolder`, uses `FileCase` in `VNCore/FileCase.swift`.
- C and C++ engines call `casepath_resolve` in `Engines/Shared/casepath.c` from their file layer, as the RGSS runtime's `fs.c` and KiriKiri's `unix_file.cpp` do.
- Ren'Py's Python side uses `EngineRenPy/Support/filecase.py`, which `launcher.py` installs. `scripts/renpy-case-test.sh` tests it.

Each looks a name up as written first and reads a folder's listing only when that misses, so games that use the right case pay nothing.

Windows also reads a backslash as a folder separator, and so does a URL parser on a game's `file://` page on the PC. WebKit keeps a backslash in a `vndegen://` path, as the URL standard says for a custom scheme, so `GameFolder` reads one as a slash when it opens a served path, before it confines the path and matches its case. The web engines' Node layer doesn't do this: `fs` and `path` there follow POSIX, and no game in the library's scan passes them a backslash.

Before a new engine plugin or a change to one ships, it passes the case check on its test games. `scripts/case-check.sh setup` copies each game into a library on a case-sensitive disk image with every name's case swapped. Each game must reach its title, start, save, and load there, on the Mac app and on an iPad simulator, both started with `-libraryRoot` on that library. The script's header has the commands.

### Frame rate

Games that aren't strictly visual novels, such as RPG Maker games and others with real-time movement, battles, or animation, and visual novels with video, such as movies, animated clips, or Live2D, must reach the frame rate they target and hold it. Before a new engine plugin or a change to one ships, show for each such test game that it reaches its target (read it from the game or engine: 60 fps for RPG Maker MV and MZ, the game's `Graphics.frame_rate` in RGSS, and so on) and holds it on average through normal play, including the heaviest scene you can reach. In a visual novel, measure its video scenes. Scenes of text, still images, and transitions need no measurement.

Report the target, the average, the 1% low, and how long you measured, on the Mac app and an iPad simulator, with what else was running on the machine. If a game falls short, find out whether VNDegen or the plugin causes it before blaming the machine: profile the app (Instruments' Time Profiler or Metal System Trace, or WebKit's timeline for web engines), compare runs under lighter load, and compare with the game on its own engine where you can. Simulator timing is not device timing, so say which one a number comes from.

[frame-rate.md](frame-rate.md) has the results of the check of every engine plugin and the cause of each shortfall.
