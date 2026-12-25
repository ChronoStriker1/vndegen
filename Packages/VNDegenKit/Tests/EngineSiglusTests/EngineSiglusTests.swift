import CSiglus
import Darwin
import Foundation
import TestSupport
import Testing
import VNCore
@testable import EngineSiglus

/// `VNDEGEN_TEST_DIR` puts the games on another volume, such as the case-sensitive disk image `scripts/build.sh test`
/// mounts.
private let scratch = ProcessInfo.processInfo.environment["VNDEGEN_TEST_DIR"].map { URL(fileURLWithPath: $0, isDirectory: true) }
    ?? FileManager.default.temporaryDirectory

private func folder(_ files: [String: Data]) throws -> URL {
    let root = scratch.appending(path: "siglus-\(UUID().uuidString)")
    for (path, data) in files {
        let url = root.appending(path: path)
        try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        try data.write(to: url)
    }
    return root
}

/// The first bytes of a RealLive `SEEN.TXT`, a table of scenario offsets and sizes.
private let seen = Data([0x00, 0x00, 0x00, 0x00, 0x40, 0x9c, 0x00, 0x00])

@Suite struct SiglusLayoutTests {
    @Test func findsSiglusEngineGamesAtTheTopOrAFolderDown() throws {
        let top = try folder(["Scene.pck": Data(), "Gameexe.dat": Data(), "SiglusEngine.exe": Data()])
        defer { try? FileManager.default.removeItem(at: top) }
        #expect(SiglusLayout(scanning: top) == SiglusLayout(engine: .siglus, root: "", evidence: "Gameexe.dat"))
        let down = try folder(["Summer Pockets/SCENE.PCK": Data(), "Summer Pockets/._Scene.pck": Data()])
        defer { try? FileManager.default.removeItem(at: down) }
        #expect(SiglusLayout(scanning: down) == SiglusLayout(engine: .siglus, root: "Summer Pockets", evidence: "Summer Pockets/SCENE.PCK"))
        #expect(SiglusPlugin().detect(FolderProbe(scanning: down))?.confidence == .certain)
        #expect(RealLivePlugin().detect(FolderProbe(scanning: down)) == nil)
    }

    @Test func siglusEngineWinsOverItsOwnGameexeIni() throws {
        let root = try folder(["Gameexe.ini": Data(), "Seen.txt": seen, "Scene.pck": Data()])
        defer { try? FileManager.default.removeItem(at: root) }
        #expect(SiglusLayout(scanning: root)?.engine == .siglus)
    }

    @Test func findsRealLiveGamesBesideOrAboveTheirScenarios() throws {
        let beside = try folder(["CLANNAD/Gameexe.ini": Data(), "CLANNAD/Seen.txt": seen, "CLANNAD/g00/BG001.g00": Data()])
        defer { try? FileManager.default.removeItem(at: beside) }
        #expect(SiglusLayout(scanning: beside) == SiglusLayout(engine: .realLive, root: "CLANNAD", evidence: "CLANNAD/Seen.txt"))
        #expect(RealLivePlugin().detect(FolderProbe(scanning: beside))?.evidence == "CLANNAD/Seen.txt")
        #expect(SiglusPlugin().detect(FolderProbe(scanning: beside)) == nil)
        let below = try folder(["GAMEEXE.INI": Data(), "DAT/SEEN.TXT": seen])
        defer { try? FileManager.default.removeItem(at: below) }
        #expect(SiglusLayout(scanning: below) == SiglusLayout(engine: .realLive, root: "", evidence: "DAT/SEEN.TXT"))
    }

    @Test func steamRealLiveWithASiglusEngineLauncherIsRealLive() throws {
        let clannad = try folder(["CLANNAD/Gameexe.ini": Data(), "CLANNAD/Seen.txt": seen, "CLANNAD/SiglusEngine_Steam.exe": Data(),
                                  "CLANNAD/RealLiveSteam.dll": Data(), "CLANNAD/dat/dangopedia.dbs": Data()])
        defer { try? FileManager.default.removeItem(at: clannad) }
        #expect(RealLivePlugin().detect(FolderProbe(scanning: clannad))?.evidence == "CLANNAD/Seen.txt")
        #expect(SiglusPlugin().detect(FolderProbe(scanning: clannad)) == nil)
    }

    @Test func leavesOutAVG32AndFoldersWithoutScenarios() throws {
        let avg32 = try folder(["Gameexe.ini": Data(), "SEEN.TXT": Data("PACL....".utf8)])
        defer { try? FileManager.default.removeItem(at: avg32) }
        #expect(SiglusLayout(scanning: avg32) == nil)
        let bare = try folder(["Gameexe.ini": Data(), "readme.txt": Data()])
        defer { try? FileManager.default.removeItem(at: bare) }
        #expect(SiglusLayout(scanning: bare) == nil)
        let deep = try folder(["a/b/Scene.pck": Data()])
        defer { try? FileManager.default.removeItem(at: deep) }
        #expect(SiglusLayout(scanning: deep) == nil)
    }
}

@Suite struct SiglusSaveTests {
    @Test func mapsSavesInTheSaveFolderWhateverItsCase() {
        #expect(SiglusPlugin.saveRelativePath("C:/Games/Rewrite/savedata/0001.sav", folder: "savedata") == "0001.sav")
        #expect(SiglusPlugin.saveRelativePath("C:\\Games\\Rewrite\\SaveData\\global.sav", folder: "savedata") == "global.sav")
        #expect(SiglusPlugin.saveRelativePath("/x/savedata/sub/read.sav", folder: "savedata") == "sub/read.sav")
        #expect(SiglusPlugin.saveRelativePath("C:/Games/Rewrite/Scene.pck", folder: "savedata") == nil)
        #expect(SiglusPlugin.saveRelativePath("C:/Games/Rewrite/savedata", folder: "savedata") == nil)
        #expect(SiglusPlugin.saveRelativePath("/data/game/savedata_rs/save001.sav", folder: "savedata_rs") == "save001.sav")
    }

    @Test func siglusEngineSavesBesideTheGameAndRealLiveInTheDataFolder() throws {
        let root = try folder(["Game/Scene.pck": Data(), "Game/SaveData/0001.sav": Data()])
        defer { try? FileManager.default.removeItem(at: root) }
        let data = root.appending(path: "data")
        let siglus = try #require(SiglusPlugin().saveLocations(folder: root, dataDirectory: data).first)
        // The folder as it is on disk, on a volume that doesn't ignore case.
        #expect(siglus.directory.lastPathComponent.lowercased() == "savedata")
        #expect(FileManager.default.fileExists(atPath: siglus.directory.appending(path: "0001.sav").path))
        let realLive = try #require(RealLivePlugin().saveLocations(folder: root, dataDirectory: data).first)
        #expect(realLive.directory == data.appending(path: "savedata_rs", directoryHint: .isDirectory))
        #expect(RealLivePlugin().backupWarning(for: Game(id: GameID("g")), dataDirectory: data) != nil)
        #expect(SiglusPlugin().backupWarning(for: Game(id: GameID("g")), dataDirectory: data) == nil)
    }
}

@Suite struct SiglusLanguageTests {
    private let planetarian = ["Scene.pck", "SceneDE.pck", "SceneEN.pck", "SceneES.pck", "SceneFR.pck", "SceneZH.pck",
                               "SceneZHTW.pck", "Gameexe.dat", "GameexeEN.dat"]
    private let harmonia = ["Scene.pck", "SceneZH.pck", "Gameexe.dat", "GameexeZH.dat"]

    @Test func picksTheFirstPreferredLanguageTheGameShips() {
        #expect(SiglusLanguage.choose(files: planetarian, preferred: ["en-US"]) == SiglusLanguage(code: "EN", pack: "EN"))
        #expect(SiglusLanguage.choose(files: planetarian, preferred: ["ko-KR", "de-DE", "en-US"]) == SiglusLanguage(code: "DE", pack: "DE"))
        #expect(SiglusLanguage.choose(files: planetarian, preferred: ["ja-JP"]) == SiglusLanguage(code: "JP", pack: ""))
        #expect(SiglusLanguage.choose(files: planetarian, preferred: ["zh-Hant-TW"]) == SiglusLanguage(code: "ZHTW", pack: "ZHTW"))
        #expect(SiglusLanguage.choose(files: planetarian, preferred: ["zh-Hans-CN"]) == SiglusLanguage(code: "ZH", pack: "ZH"))
    }

    @Test func fallsBackToEnglishNeverChinese() {
        #expect(SiglusLanguage.choose(files: planetarian, preferred: ["ko-KR", "it-IT"]) == SiglusLanguage(code: "EN", pack: "EN"))
        #expect(SiglusLanguage.choose(files: harmonia, preferred: ["ja-JP"]) == SiglusLanguage(code: "EN", pack: ""))
        #expect(SiglusLanguage.choose(files: harmonia, preferred: ["en-GB"]) == SiglusLanguage(code: "EN", pack: ""))
        #expect(SiglusLanguage.choose(files: ["Scene.pck", "Gameexe.dat"], preferred: ["en-US"]) == SiglusLanguage(code: "JP", pack: ""))
    }

    @Test func savesFollowTheLanguageAsOnThePC() {
        #expect(SiglusLanguage(code: "EN", pack: "EN").saveFolder == "savedata_en")
        #expect(SiglusLanguage(code: "EN", pack: "").saveFolder == "savedata")
        #expect(SiglusLanguage.packSuffix("scenezhtw.PCK") == "ZHTW")
        #expect(SiglusLanguage.packSuffix("Scene.pck") == nil)
        #expect(SiglusLanguage.packSuffix("Scene_old.pck") == nil)
    }
}

@Suite struct SiglusInputTests {
    @Test func buttonsPressTheGamesKeys() {
        var router = SiglusInputRouter()
        #expect(router.translate(.button(.confirm, pressed: true)) == [.key(VirtualKey.return, down: true)])
        #expect(router.translate(.button(.confirm, pressed: false)) == [.key(VirtualKey.return, down: false)])
        #expect(router.translate(.button(.menu, pressed: true)) == [.button(1, down: true)])
        #expect(router.translate(.button(.pageUp, pressed: true)) == [.wheel(1)])
        #expect(router.translate(.button(.pageUp, pressed: false)) == [])
        #expect(router.translate(.button(.dash, pressed: true)) == [.key(VirtualKey.control, down: true)])
        #expect(router.releaseAll() == [.button(1, down: false), .key(VirtualKey.control, down: false)])
    }

    @Test func aKeyHeldTwiceGoesUpWithTheLastRelease() {
        var router = SiglusInputRouter()
        #expect(router.translate(.button(.confirm, pressed: true)) == [.key(13, down: true)])
        #expect(router.hostKey(13, pressed: true, isRepeat: false) == [])
        #expect(router.hostKey(13, pressed: true, isRepeat: true) == [.key(13, down: true, repeat: true)])
        #expect(router.translate(.button(.confirm, pressed: false)) == [])
        #expect(router.hostKey(13, pressed: false, isRepeat: false) == [.key(13, down: false)])
    }

    @Test func unflaggedHostKeyRepeatsDoNotLeaveKeyStuckDown() {
        var router = SiglusInputRouter()
        #expect(router.hostKey(13, pressed: true, isRepeat: false) == [.key(13, down: true)])
        #expect(router.hostKey(13, pressed: true, isRepeat: false) == [.key(13, down: true, repeat: true)])
        #expect(router.hostKey(13, pressed: true, isRepeat: false) == [.key(13, down: true, repeat: true)])
        #expect(router.hostKey(13, pressed: false, isRepeat: false) == [.key(13, down: false)])
        #expect(router.hostKey(13, pressed: true, isRepeat: false) == [.key(13, down: true)])
    }

    @Test func scrollingTurnsTheWheel() {
        var router = SiglusInputRouter()
        #expect(router.scroll(30) == [])
        #expect(router.scroll(20) == [.wheel(-1)])
        // 10 points carry over from the last notch.
        #expect(router.scroll(-90) == [.wheel(2)])
    }

    @Test func pointsLandOnTheGamesScreen() {
        let screen = CGSize(width: 1280, height: 720)
        // A 4:3 view has bars above and below a 16:9 game.
        let view = CGSize(width: 1024, height: 768)
        #expect(SiglusSession.screenPoint(CGPoint(x: 0.5, y: 0.5), view: view, screen: screen) == CGPoint(x: 640, y: 360))
        #expect(SiglusSession.screenPoint(CGPoint(x: 0, y: 0.125), view: view, screen: screen) == CGPoint(x: 0, y: 0))
    }

    @Test func keysMapToVirtualKeys() {
        #expect(VirtualKey.forUsage(40) == VirtualKey.return)
        #expect(VirtualKey.forUsage(4) == 65)
        #expect(VirtualKey.forUsage(58) == 112)
        #expect(KeyboardKey(key: "a", code: "KeyA", keyCode: 65).virtualKey == 65)
        #expect(KeyboardKey(key: "ArrowUp", code: "ArrowUp", keyCode: 38).virtualKey == VirtualKey.up)
    }

    @Test func messageBoxesListTheirButtonsInTheEnginesOrder() {
        #expect(SiglusPrompt.buttons(0) == ["OK"])
        #expect(SiglusPrompt.buttons(1) == ["OK", "Cancel"])
        #expect(SiglusPrompt.buttons(3) == ["Yes", "No", "Cancel"])
    }
}

@MainActor @Test func theViewReportsTheGamesScreenOnceForEachChange() {
    let host = SiglusHostView()
    let changes = NotificationCount(.gamePictureSizeChanged, object: host)
    #expect((host as GamePictureSource).pictureSize == nil)
    host.pictureSize = CGSize(width: 1280, height: 720)
    host.pictureSize = CGSize(width: 1280, height: 720)
    #expect(changes.count == 1)
    #expect((host as GamePictureSource).pictureSize == CGSize(width: 1280, height: 720))
}

@MainActor @Test func realLiveMarksFailureWhenOpenFails() throws {
    let root = try folder(["Gameexe.ini": Data()])
    defer { try? FileManager.default.removeItem(at: root) }
    let data = root.appending(path: "data", directoryHint: .isDirectory)
    var api = VNSiglusApiV1()
    api.struct_size = UInt32(MemoryLayout<VNSiglusApiV1>.size)
    api.string_free = { free($0) }
    api.set_log_file = { _ in }
    api.set_default_font = { _ in 1 }
    api.add_font = { _, _, _ in }
    api.reallive_open = { _, _, error in
        error?.pointee = strdup("damaged SEEN.TXT")
        return nil
    }
    var exited = false
    let launch = GameLaunch(game: Game(id: GameID("rl")), folder: root, dataDirectory: data) { exited = true }
    let session = RealLiveSession(launch, root: root, core: SiglusCore(api: api))
    session.start()
    #expect(exited)
    #expect(session.failedToStart)
    #expect(session.startFailureReason == "damaged SEEN.TXT")
    #expect(!SiglusEngineLock.inUse)
}

private nonisolated(unsafe) var realLiveElapsedTotal: UInt32 = 0

@MainActor @Test func realLiveAccumulatesSubMillisecondFrameTime() throws {
    let root = try folder(["Gameexe.ini": Data()])
    defer { try? FileManager.default.removeItem(at: root) }
    let data = root.appending(path: "data", directoryHint: .isDirectory)
    var api = VNSiglusApiV1()
    api.struct_size = UInt32(MemoryLayout<VNSiglusApiV1>.size)
    api.string_free = { free($0) }
    api.set_log_file = { _ in }
    api.set_default_font = { _ in 1 }
    api.add_font = { _, _, _ in }
    api.reallive_open = { _, _, _ in OpaquePointer(bitPattern: 1) }
    api.reallive_step = { _, elapsed in
        realLiveElapsedTotal += elapsed
        return Int32(VNSIGLUS_RUNNING)
    }
    api.reallive_frame = { _, _, _ in nil }
    api.reallive_set_paused = { _, _ in }
    api.reallive_close = { _ in }
    let launch = GameLaunch(game: Game(id: GameID("rl-clock")), folder: root, dataDirectory: data) {}
    let session = RealLiveSession(launch, root: root, core: SiglusCore(api: api))
    session.start()
    defer { session.terminate() }

    realLiveElapsedTotal = 0
    session.step(at: 0)
    #expect(realLiveElapsedTotal == 16)
    realLiveElapsedTotal = 0
    for i in 1...128 { session.step(at: Double(i) / 128.0) }
    #expect(realLiveElapsedTotal == 1000)

    session.setPaused(true)
    session.setPaused(false)
    realLiveElapsedTotal = 0
    session.step(at: 10)
    realLiveElapsedTotal = 0
    for i in 1...60 { session.step(at: 10 + Double(i) / 60.0) }
    #expect(realLiveElapsedTotal == 1000)
}
