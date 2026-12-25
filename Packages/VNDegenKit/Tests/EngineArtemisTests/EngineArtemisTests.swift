import AVFoundation
import CArtemis
import Foundation
import FrameHost
import TestSupport
import Testing
import VNCore
@testable import EngineArtemis

@Suite struct ArtemisLayoutTests {
    private func folder(_ files: [String: Data]) throws -> URL {
        let root = TestFolders.root.appending(path: "artemis-\(UUID().uuidString)")
        for (path, data) in files {
            let url = root.appending(path: path)
            try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
            try data.write(to: url)
        }
        return root
    }

    @Test func findsTheBaseArchiveAFolderDown() throws {
        let root = try folder([
            "Game/root.pfs": Data("pf8 index".utf8),
            "Game/root.pfs.000": Data("pf8 patch".utf8),
            "Game/Game.exe": Data(),
        ])
        defer { try? FileManager.default.removeItem(at: root) }
        let layout = try #require(ArtemisLayout(scanning: root))
        #expect(layout == ArtemisLayout(root: "Game", data: .archive("Game/root.pfs", version: .pf8)))
        #expect(layout.saveVersion == 1002)
        #expect(ArtemisPlugin().detect(FolderProbe(scanning: root))?.evidence == "Game/root.pfs")
    }

    @Test func olderArchivesSaveInVersion1000() throws {
        let root = try folder(["data.pfs": Data("pf2 index".utf8)])
        defer { try? FileManager.default.removeItem(at: root) }
        #expect(ArtemisLayout(scanning: root)?.saveVersion == 1000)
    }

    @Test func findsAnUnpackedGameAndIgnoresOtherFiles() throws {
        let root = try folder([
            "notes.pfs": Data("not an archive".utf8),
            "system.ini": Data("[WINDOWS]\nWIDTH = 1280\nBOOT = system/first.iet\n".utf8),
        ])
        defer { try? FileManager.default.removeItem(at: root) }
        #expect(ArtemisLayout(scanning: root) == ArtemisLayout(root: "", data: .folder))
        let other = try folder(["system.ini": Data("[Settings]\nvolume=3\n".utf8)])
        defer { try? FileManager.default.removeItem(at: other) }
        #expect(ArtemisLayout(scanning: other) == nil)
    }
}

@Suite struct ArtemisSettingsTests {
    @Test func readsTheWindowsSection() throws {
        let ini = "[IOS]\nWIDTH = 960\n[WINDOWS]\nWIDTH = 1024\nHEIGHT = 768\n//SAVEPATH = Old\nSAVEPATH = Studio\\ゲーム\nSAVEPATH_CSIDL = 26\n"
        let settings = ArtemisSettings(ini: try #require(ini.data(using: ArtemisSettings.windowsJapanese)))
        #expect(settings.width == 1024 && settings.height == 768)
        #expect(settings.savePath == "Studio/ゲーム")
        #expect(settings.inUserFolder)
        // ゲ is 83 51, ー is 81 5B, and ム is 83 80 in Shift_JIS, which cp1252 reads as ƒQ, the undefined 81 kept as
        // U+0081 followed by [, and ƒ€.
        #expect(settings.windowsSavePath == "Studio/ƒQ\u{81}[ƒ€")
    }

    @Test func defaultsToTheEnginesFolder() {
        let settings = ArtemisSettings(ini: Data("[WINDOWS]\nBOOT = system/first.iet\n".utf8))
        #expect(settings.savePath == "save" && !settings.inUserFolder && settings.windowsSavePath == nil)
    }
}

@Suite struct ArtemisSaveLocationTests {
    let directory = URL(filePath: "/data/game/saves/", directoryHint: .isDirectory)
    let spellings = ["Studio/Game", "Studio/Gâme"]

    @Test func mapsAPCBackupInEitherSpellingAndAnyCase() {
        #expect(ArtemisPlugin.saveRelativePath("C:/Users/x/AppData/Roaming/STUDIO/game/qsave01.dat", directory: directory,
                                               spellings: spellings) == "STUDIO/game/qsave01.dat")
        #expect(ArtemisPlugin.saveRelativePath("C:\\Users\\x\\AppData\\Roaming\\Studio\\Gâme\\system.dat", directory: directory,
                                               spellings: spellings) == "Studio/Gâme/system.dat")
        #expect(ArtemisPlugin.saveRelativePath("/data/game/saves/Studio/Game/saveg.dat", directory: directory,
                                               spellings: spellings) == "Studio/Game/saveg.dat")
        #expect(ArtemisPlugin.saveRelativePath("C:/Games/Studio/Game.exe", directory: directory, spellings: spellings) == nil)
        #expect(ArtemisPlugin.saveRelativePath("C:/Games/Studio/Game/", directory: directory, spellings: spellings) == nil)
    }
}

@Suite struct ArtemisInputTests {
    @Test func buttonsPressTheKeysArtemisGamesBind() {
        var router = ArtemisInputRouter()
        #expect(router.translate(.button(.confirm, pressed: true)) == [.key(VirtualKey.return, down: true)])
        #expect(router.translate(.button(.menu, pressed: true)) == [.click(VirtualKey.rightButton, down: true)])
        #expect(router.translate(.button(.menu, pressed: false)) == [.click(VirtualKey.rightButton, down: false)])
        #expect(router.translate(.button(.pageDown, pressed: true)) == [.key(VirtualKey.wheelDown, down: true)])
        #expect(router.releaseAll().count == 2)
    }

    @Test func aKeyHeldByTwoButtonsGoesUpWithTheLast() {
        var router = ArtemisInputRouter()
        #expect(router.translate(.button(.confirm, pressed: true)).count == 1)
        #expect(router.translate(.key(KeyboardKey(key: "Enter", code: "Enter", keyCode: 13), pressed: true)).isEmpty)
        #expect(router.translate(.button(.confirm, pressed: false)).isEmpty)
        #expect(router.translate(.key(KeyboardKey(key: "Enter", code: "Enter", keyCode: 13), pressed: false))
            == [.key(VirtualKey.return, down: false)])
    }

    @Test func theWheelPressesItsKeys() {
        var router = ArtemisInputRouter()
        #expect(router.scroll(ArtemisInputRouter.pointsPerNotch) == [.key(VirtualKey.wheelDown, down: true), .key(VirtualKey.wheelDown, down: false)])
        #expect(router.scroll(-ArtemisInputRouter.pointsPerNotch * 2).filter { $0 == .key(VirtualKey.wheelUp, down: true) }.count == 2)
    }

    @Test func usagesBecomeVirtualKeys() {
        #expect(VirtualKey.forUsage(4) == 65) // A
        #expect(VirtualKey.forUsage(39) == 48) // 0
        #expect(VirtualKey.forUsage(73) == VirtualKey.insert)
        #expect(VirtualKey.forUsage(58) == 112) // F1
        #expect(KeyboardKey(key: "a", code: "KeyA", keyCode: 65).virtualKey == 65)
    }
}

@MainActor
@Suite struct ArtemisPromptTests {
    private func key(_ code: String) -> ControllerEvent {
        .key(KeyboardKey(key: "", code: code, keyCode: 0), pressed: true)
    }

    @Test func keysFromTheKeyboardAndMouseLayoutStandForButtons() {
        #expect(ArtemisPrompt.button(for: key("Space")) == .confirm)
        #expect(ArtemisPrompt.button(for: key("KeyE")) == .cancel)
        #expect(ArtemisPrompt.button(for: key("Digit3")) == .down)
        #expect(ArtemisPrompt.button(for: key("KeyQ")) == nil)
        #expect(ArtemisPrompt.button(for: .gamepad(.a, pressed: true)) == .confirm)
        #expect(ArtemisPrompt.button(for: .button(.confirm, pressed: false)) == nil)
    }

    @Test func buttonsOfTheVisualNovelLayoutStandForButtons() {
        #expect(ArtemisPlugin().defaultControls == .visualNovel)
        #expect(ArtemisPrompt.button(for: key("Enter")) == .confirm)
        #expect(ArtemisPrompt.button(for: .click(.secondary, pressed: true)) == .cancel)
        #expect(ArtemisPrompt.button(for: .click(.secondary, pressed: false)) == nil)
        #expect(ArtemisPrompt.button(for: key("ControlLeft")) == .dash)
        #expect(ArtemisPrompt.button(for: key("Escape")) == .menu)
        #expect(ArtemisPrompt.button(for: key("ArrowUp")) == .up)
        #expect(ArtemisPrompt.button(for: key("ArrowDown")) == .down)
        #expect(ArtemisPrompt.button(for: key("ArrowLeft")) == .left)
        #expect(ArtemisPrompt.button(for: key("ArrowRight")) == .right)
    }

    @Test func aChoiceWithoutCancelStaysOnCancel() {
        var answers: [Bool] = []
        let prompt = ArtemisPrompt(title: "", message: "", cancels: false, text: nil) { accepted, _ in answers.append(accepted) }
        prompt.handle(.button(.cancel, pressed: true))
        #expect(answers.isEmpty)
        prompt.handle(.button(.confirm, pressed: true))
        prompt.handle(.button(.confirm, pressed: true))
        #expect(answers == [true])
    }

    @Test func typedTextIsTheAnswer() {
        var answers: [String?] = []
        let prompt = ArtemisPrompt(title: "Name", message: "", cancels: false, text: "An") { _, text in answers.append(text) }
        prompt.type(.text("na"))
        prompt.type(.deleteBackward)
        prompt.handle(.button(.cancel, pressed: true))
        #expect(answers.isEmpty)
        prompt.type(.newline)
        #expect(answers == ["Ann"])
    }

    @Test func cancellingAKeyboardGivesNoText() {
        var answers: [(Bool, String?)] = []
        let prompt = ArtemisPrompt(title: "", message: "Name", cancels: true, text: "An") { answers.append(($0, $1)) }
        prompt.handle(.click(.secondary, pressed: true))
        #expect(answers.count == 1)
        #expect(answers[0].0 == false)
        #expect(answers[0].1 == nil)
    }
}

@Suite struct ArtemisBrowserLinkTests {
    @Test func onlyWebPagesOpen() {
        #expect(ArtemisSession.browserURL("https://example.com/news")?.host() == "example.com")
        #expect(ArtemisSession.browserURL("HTTP://example.com") != nil)
        for link in ["file:///System/Applications/Calculator.app", "shortcuts://run-shortcut?name=x", "tel:123", "x.command",
                     "javascript:alert(1)", "https:///nohost", ""] {
            #expect(ArtemisSession.browserURL(link) == nil, "\(link)")
        }
        #expect(ArtemisSession.browserURL(nil) == nil)
    }
}

#if os(macOS)
@MainActor @Test func mapsMacKeyCodesAsTheOtherEnginesDo() {
    for keyCode in UInt16(0)...0x7F {
        #expect(ArtemisHostView.virtualKey(keyCode) == MacKeyCodes.hidUsage(keyCode).flatMap(VirtualKey.forUsage))
    }
}
#endif

@MainActor @Test func theViewReportsTheStageOnceForEachChange() {
    let host = ArtemisHostView()
    let changes = NotificationCount(.gamePictureSizeChanged, object: host)
    #expect((host as GamePictureSource).pictureSize == nil)
    host.pictureSize = CGSize(width: 1280, height: 720)
    host.pictureSize = CGSize(width: 1280, height: 720)
    #expect(changes.count == 1)
    #expect((host as GamePictureSource).pictureSize == CGSize(width: 1280, height: 720))
}

@MainActor
@Suite struct ArtemisAudioTests {
    @Test func missingOrUnreadableSoundReportsFinishedAtOnce() {
        let audio = ArtemisAudio { path in path == "bad.ogg" ? Data("not ogg".utf8) : nil }
        var finished: [String?] = []
        audio.onFinished = { finished.append($0) }
        audio.handle("audio_voice_play", ["id": "v1", "file": "missing.ogg"])
        audio.handle("audio_se_play", ["id": "se1", "file": "bad.ogg", "loop": false])
        audio.handle("audio_bgm_play", ["file": "missing_bgm.ogg"])
        #expect(finished == ["v1", "se1", nil])
    }

    private func silentWAV(samples: Int = 4410) -> Data {
        func le<T: FixedWidthInteger>(_ value: T, into data: inout Data) {
            withUnsafeBytes(of: value.littleEndian) { data.append(contentsOf: $0) }
        }
        let dataBytes = UInt32(samples * 2)
        var data = Data("RIFF".utf8)
        le(UInt32(36) + dataBytes, into: &data)
        data.append(contentsOf: "WAVEfmt ".utf8)
        le(UInt32(16), into: &data)
        le(UInt16(1), into: &data)
        le(UInt16(1), into: &data)
        le(UInt32(44100), into: &data)
        le(UInt32(88200), into: &data)
        le(UInt16(2), into: &data)
        le(UInt16(16), into: &data)
        data.append(contentsOf: "data".utf8)
        le(dataBytes, into: &data)
        data.append(Data(count: Int(dataBytes)))
        return data
    }

    private func flushMainQueue() async {
        await withCheckedContinuation { continuation in
            OperationQueue.main.addOperation { continuation.resume() }
        }
    }

    @Test func restartsEngineAfterConfigurationChangeUnlessPausedOrStopped() async {
        let wav = silentWAV()
        let audio = ArtemisAudio { path in path == "bgm.wav" ? wav : nil }
        audio.handle("audio_bgm_play", ["file": "bgm.wav", "loop": true])
        guard audio.engine.isRunning else { return }
        defer { audio.stopAll() }

        audio.engine.stop()
        NotificationCenter.default.post(name: .AVAudioEngineConfigurationChange, object: audio.engine)
        await flushMainQueue()
        #expect(audio.engine.isRunning)

        audio.setPaused(true)
        audio.engine.stop()
        NotificationCenter.default.post(name: .AVAudioEngineConfigurationChange, object: audio.engine)
        await flushMainQueue()
        #expect(!audio.engine.isRunning)

        audio.setPaused(false)
        #expect(audio.engine.isRunning)

        audio.stopAll()
        NotificationCenter.default.post(name: .AVAudioEngineConfigurationChange, object: audio.engine)
        await flushMainQueue()
        #expect(!audio.engine.isRunning)
    }
}

private enum FakeArtemisCore {
    nonisolated(unsafe) static var keys: [(UInt32, Int32)] = []
    nonisolated(unsafe) static var buttons: [(UInt32, Int32)] = []
    static let ini = Array("[WINDOWS]\nWIDTH = 1280\nHEIGHT = 720\n".utf8)

    static func reset() {
        keys = []
        buttons = []
    }

    static var core: ArtemisCore {
        var api = Art3m1sApiV1()
        api.host_events_create = { OpaquePointer(bitPattern: 2) }
        api.host_events_destroy = { _ in }
        api.host_events_enable = { _, _ in }
        api.host_events_next = { _ in 0 }
        api.poll_events = { _, _, _, _ in 0 }
        api.resources_create = { OpaquePointer(bitPattern: 1) }
        api.resources_destroy = { _ in }
        api.resources_mount_directory = { _, _ in 1 }
        api.resources_set_save_dir = { _, _ in 0 }
        api.resources_file_size = { _, path in
            guard let path, String(cString: path) == "system.ini" else { return -1 }
            return Int64(FakeArtemisCore.ini.count)
        }
        api.resources_read = { _, path, _, out, len in
            guard let path, String(cString: path) == "system.ini", let out else { return -1 }
            let count = min(len, FakeArtemisCore.ini.count)
            for i in 0..<count { out[i] = FakeArtemisCore.ini[i] }
            return Int64(count)
        }
        api.set_font_override = { _, _ in 0 }
        api.runtime_create = { _, _, _ in OpaquePointer(bitPattern: 3) }
        api.runtime_destroy = { _ in }
        api.runtime_set_resources = { _, _ in 0 }
        api.runtime_set_pc_save_version = { _, _ in 0 }
        api.runtime_load_project_bytes = { _, _, _, _ in 0 }
        api.runtime_stage_width = { _ in 1280 }
        api.runtime_stage_height = { _ in 720 }
        api.runtime_set_external_surface = { _, _, _, _, _ in 1 }
        api.runtime_advance_and_present = { _, _ in 0 }
        api.runtime_is_exit_requested = { _ in 0 }
        api.runtime_feed_key = { _, key, pressed in FakeArtemisCore.keys.append((key, pressed)) }
        api.runtime_feed_mouse = { _, _, _ in }
        api.runtime_feed_mouse_button = { _, button, pressed in FakeArtemisCore.buttons.append((button, pressed)) }
        api.runtime_submit_dialog = { _, _, _ in 0 }
        api.runtime_notify_lifecycle = { _, _ in }
        return ArtemisCore(api: api)
    }
}

@MainActor
@Suite(.serialized) struct ArtemisSessionDialogTests {
    @Test func openingADialogOrBrowserPromptReleasesHeldKeysAndButtons() throws {
        FakeArtemisCore.reset()
        let root = TestFolders.root.appending(path: "artemis-session-\(UUID().uuidString)")
        let data = TestFolders.root.appending(path: "artemis-data-\(UUID().uuidString)")
        try FileManager.default.createDirectory(at: root, withIntermediateDirectories: true)
        try FileManager.default.createDirectory(at: data, withIntermediateDirectories: true)
        defer {
            try? FileManager.default.removeItem(at: root)
            try? FileManager.default.removeItem(at: data)
        }
        let launch = GameLaunch(game: Game(id: GameID("Test Game")), folder: root, dataDirectory: data, onExit: {})
        let session = try ArtemisSession(launch, layout: ArtemisLayout(root: "", data: .folder), core: FakeArtemisCore.core)
        defer { session.terminate() }
        let host = try #require(session.view as? ArtemisHostView)
        host.frame = CGRect(x: 0, y: 0, width: 1280, height: 720)
        host.onReady?()

        session.send(.button(.confirm, pressed: true))
        session.send(.pointer(PointerEvent(phase: .began, location: CGPoint(x: 0.5, y: 0.5), button: .primary)))
        #expect(FakeArtemisCore.keys.map(\.0) == [UInt32(VirtualKey.return)])
        #expect(FakeArtemisCore.keys.map(\.1) == [1])
        #expect(FakeArtemisCore.buttons.map(\.0) == [UInt32(VirtualKey.leftButton)])
        #expect(FakeArtemisCore.buttons.map(\.1) == [1])

        session.showDialog(["title": "Confirm", "message": "Quit?", "hasCancel": true])
        #expect(FakeArtemisCore.keys.map(\.1) == [1, 0])
        #expect(FakeArtemisCore.buttons.map(\.1) == [1, 0])

        session.send(.button(.confirm, pressed: false))
        session.send(.button(.cancel, pressed: true))

        FakeArtemisCore.reset()
        session.send(.button(.confirm, pressed: true))
        #expect(FakeArtemisCore.keys.map(\.0) == [UInt32(VirtualKey.return)])
        #expect(FakeArtemisCore.keys.map(\.1) == [1])

        session.askToOpen(try #require(URL(string: "https://example.com")))
        #expect(FakeArtemisCore.keys.map(\.1) == [1, 0])
        host.onKey?(VirtualKey.return, false, false)
        session.send(.button(.cancel, pressed: true))

        FakeArtemisCore.reset()
        session.send(.button(.confirm, pressed: true))
        #expect(FakeArtemisCore.keys.map(\.0) == [UInt32(VirtualKey.return)])
        #expect(FakeArtemisCore.keys.map(\.1) == [1])
    }
}
