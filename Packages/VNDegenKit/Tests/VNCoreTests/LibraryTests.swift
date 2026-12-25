import Foundation
import TestSupport
import Testing
@testable import VNCore

private struct FakePlugin: EnginePlugin {
    let id: String
    let marker: String
    let confidence: DetectionConfidence
    var descriptor: EngineDescriptor { EngineDescriptor(id: EngineID(id), displayName: id, shortName: id, platforms: [.macOS]) }
    func detect(_ probe: FolderProbe) -> EngineMatch? {
        probe.contains(marker) ? EngineMatch(engine: descriptor.id, confidence: confidence, evidence: marker) : nil
    }
    func makeSession(_ launch: GameLaunch) throws -> any EngineSession { fatalError() }
}

private struct NeverAskedPlugin: EnginePlugin {
    var descriptor: EngineDescriptor { EngineDescriptor(id: EngineID("never"), displayName: "never", shortName: "never", platforms: [.macOS]) }
    func detect(_ probe: FolderProbe) -> EngineMatch? {
        Issue.record("asked after a certain match")
        return nil
    }
    func makeSession(_ launch: GameLaunch) throws -> any EngineSession { fatalError() }
}

private func makeTempLibrary() throws -> LibraryPaths {
    let base = TestFolders.root.appendingPathComponent(UUID().uuidString)
    return LibraryPaths(gamesRoot: base.appendingPathComponent("Games"), support: base.appendingPathComponent("Support"))
}

private func addGame(_ name: String, files: [String], to paths: LibraryPaths) throws {
    for file in files {
        let url = paths.gamesRoot.appendingPathComponent(name).appendingPathComponent(file)
        try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        try Data().write(to: url)
    }
}

@Test func detectionPrefersTheMostConfidentEngine() {
    let probe = FolderProbe(root: URL(fileURLWithPath: "/"), entries: ["Game.exe", "WWW/JS/rpg_core.js"])
    let plugins: [any EnginePlugin] = [
        FakePlugin(id: "exe", marker: "game.exe", confidence: .weak),
        FakePlugin(id: "mv", marker: "www/js/rpg_core.js", confidence: .certain),
    ]
    #expect(EngineDetector.detect(probe, using: plugins)?.engine == EngineID("mv"))
    // A plugin after a certain match can't change the answer, so it isn't asked. It can be slow on a large folder.
    #expect(EngineDetector.detect(probe, using: plugins + [NeverAskedPlugin()])?.engine == EngineID("mv"))
}

@Test func folderScanListsEveryLevelToItsDepthAndNothingHidden() throws {
    let root = TestFolders.root.appendingPathComponent(UUID().uuidString)
    defer { try? FileManager.default.removeItem(at: root) }
    try FileManager.default.createDirectory(at: root.appendingPathComponent("a/b/c/d"), withIntermediateDirectories: true)
    try FileManager.default.createDirectory(at: root.appendingPathComponent("empty"), withIntermediateDirectories: true)
    try Data().write(to: root.appendingPathComponent("a/.hidden"))
    try Data().write(to: root.appendingPathComponent("a/b/file"))
    try FileManager.default.createSymbolicLink(atPath: root.appendingPathComponent("a/dangling").path, withDestinationPath: "/nonexistent")
    #expect(FolderProbe(scanning: root, maxDepth: 0).entries == [])
    #expect(FolderProbe(scanning: root, maxDepth: 1).entries == ["a", "empty"])
    #expect(FolderProbe(scanning: root, maxDepth: 2).entries == ["a", "empty", "a/b", "a/dangling"])
    #expect(FolderProbe(scanning: root, maxDepth: 3).entries == ["a", "empty", "a/b", "a/dangling", "a/b/c", "a/b/file"])
    #expect(FolderProbe(scanning: root, maxDepth: 4).entries == ["a", "empty", "a/b", "a/dangling", "a/b/c", "a/b/file", "a/b/c/d"])
}

@Test func folderScanKnowsWhichEntriesAreFoldersWithoutAskingAgain() throws {
    let root = TestFolders.root.appendingPathComponent(UUID().uuidString)
    let outside = TestFolders.root.appendingPathComponent(UUID().uuidString)
    defer { try? FileManager.default.removeItem(at: root); try? FileManager.default.removeItem(at: outside) }
    let fm = FileManager.default
    try fm.createDirectory(at: root.appendingPathComponent("Game Data/Sub Folder/Deep"), withIntermediateDirectories: true)
    try fm.createDirectory(at: root.appendingPathComponent("100% 日本語 Ünï#?/www"), withIntermediateDirectories: true)
    try fm.createDirectory(at: outside.appendingPathComponent("js"), withIntermediateDirectories: true)
    try Data().write(to: outside.appendingPathComponent("js/rpg_core.js"))
    try Data().write(to: root.appendingPathComponent("Game.exe"))
    try Data().write(to: root.appendingPathComponent("Game Data/Sub Folder/file.dll"))
    try Data().write(to: root.appendingPathComponent("100% 日本語 Ünï#?/www/index.html"))
    try fm.createSymbolicLink(atPath: root.appendingPathComponent("Linked").path, withDestinationPath: outside.path)
    try fm.createSymbolicLink(atPath: root.appendingPathComponent("Game Data/exe link").path, withDestinationPath: root.appendingPathComponent("Game.exe").path)
    try fm.createSymbolicLink(atPath: root.appendingPathComponent("Game Data/Sub Folder/dangling").path, withDestinationPath: "/nonexistent")
    try fm.createSymbolicLink(atPath: root.appendingPathComponent("Game Data/Sub Folder/up").path, withDestinationPath: outside.path)

    let probe = FolderProbe(scanning: root)
    #expect(probe.entries == [
        "100% 日本語 Ünï#?", "100% 日本語 Ünï#?/www", "100% 日本語 Ünï#?/www/index.html", "Game Data", "Game Data/Sub Folder",
        "Game Data/Sub Folder/Deep", "Game Data/Sub Folder/dangling", "Game Data/Sub Folder/file.dll", "Game Data/Sub Folder/up",
        "Game Data/exe link", "Game.exe", "Linked", "Linked/js", "Linked/js/rpg_core.js",
    ])
    let folders = probe.entries.filter { probe.isDirectory($0) }
    #expect(folders == [
        "100% 日本語 Ünï#?", "100% 日本語 Ünï#?/www", "Game Data", "Game Data/Sub Folder", "Game Data/Sub Folder/Deep",
        "Game Data/Sub Folder/up", "Linked", "Linked/js",
    ])
    #expect(probe.isDirectory("Game Data/Sub Folder/Deep/missing") == false)
    #expect(probe.isDirectory("game data") == fm.fileExists(atPath: root.appendingPathComponent("game data").path))

    try fm.removeItem(at: root.appendingPathComponent("Game Data/Sub Folder/Deep"))
    #expect(probe.isDirectory("Game Data/Sub Folder/Deep"))
    let listed = FolderProbe(root: root, entries: probe.entries)
    #expect(listed.isDirectory("Game Data/Sub Folder/Deep") == false)
    #expect(listed.isDirectory("Game Data/Sub Folder/up"))
    #expect(listed.isDirectory("Game.exe") == false)
}

@Test @MainActor func eachGameKeepsItsOwnMatchWhenSeveralAreProbedAtOnce() async throws {
    let paths = try makeTempLibrary()
    let plugins: [any EnginePlugin] = [
        FakePlugin(id: "mz", marker: "js/rmmz_core.js", confidence: .certain),
        FakePlugin(id: "mv", marker: "www/js/rpg_core.js", confidence: .certain),
    ]
    for index in 0..<11 {
        let files = switch index % 3 { case 0: ["js/rmmz_core.js"]; case 1: ["www/js/rpg_core.js"]; default: ["readme.txt"] }
        try addGame("Game \(index)", files: files, to: paths)
    }
    let library = LibraryStore(paths: paths, engines: plugins)
    await library.refresh()
    let engines = Dictionary(uniqueKeysWithValues: library.games.map { ($0.id.rawValue, $0.engine?.rawValue ?? "none") })
    #expect(engines == [
        "Game 0": "mz", "Game 1": "mv", "Game 2": "none", "Game 3": "mz", "Game 4": "mv", "Game 5": "none",
        "Game 6": "mz", "Game 7": "mv", "Game 8": "none", "Game 9": "mz", "Game 10": "mv",
    ])
}

@Test @MainActor func libraryDetectsGamesAndKeepsUserChangesAcrossRestarts() async throws {
    let paths = try makeTempLibrary()
    let plugins: [any EnginePlugin] = [FakePlugin(id: "mz", marker: "js/rmmz_core.js", confidence: .certain)]
    try addGame("No Socks RPG", files: ["js/rmmz_core.js", "index.html"], to: paths)
    try addGame("Mystery", files: ["data.bin"], to: paths)

    let library = LibraryStore(paths: paths, engines: plugins)
    await library.refresh()
    #expect(library.games.map(\.id.rawValue).sorted() == ["Mystery", "No Socks RPG"])
    #expect(library.game(GameID("No Socks RPG"))?.engine == EngineID("mz"))
    #expect(library.game(GameID("Mystery"))?.engine == nil)

    library.update(GameID("Mystery")) { $0.engineOverride = EngineID("mz"); $0.isLocked = true }
    try library.setArtwork(Data([1, 2, 3]), fileExtension: "png", slot: .capsule, for: GameID("Mystery"))

    let reopened = LibraryStore(paths: paths, engines: plugins)
    await reopened.refresh()
    let mystery = try #require(reopened.game(GameID("Mystery")))
    #expect(mystery.engine == EngineID("mz"))
    #expect(mystery.isLocked)
    let art = try #require(reopened.artworkURL(.capsule, for: mystery.id))
    #expect(try Data(contentsOf: art) == Data([1, 2, 3]))

    try FileManager.default.removeItem(at: paths.folder(for: GameID("Mystery")))
    await reopened.refresh()
    #expect(reopened.games.map(\.id.rawValue) == ["No Socks RPG"])
}

@Test @MainActor func controlsPersistAndOlderLibrariesStillLoad() async throws {
    let paths = try makeTempLibrary()
    let plugins: [any EnginePlugin] = [FakePlugin(id: "mz", marker: "js/rmmz_core.js", confidence: .certain)]
    try addGame("No Socks RPG", files: ["js/rmmz_core.js"], to: paths)
    // A library.json from before control methods and button mappings existed.
    try FileManager.default.createDirectory(at: paths.support, withIntermediateDirectories: true)
    try Data("""
    [{"id": "No Socks RPG", "title": "No Socks RPG", "artwork": {}, "isLocked": true,
      "addedAt": "2025-01-01T00:00:00Z", "playTime": 60, "orientation": "portrait"}]
    """.utf8).write(to: paths.libraryFile)

    let library = LibraryStore(paths: paths, engines: plugins)
    await library.refresh()
    let id = GameID("No Socks RPG")
    let old = try #require(library.game(id))
    #expect(old.isLocked && old.orientation == .portrait)
    #expect(old.controlMethod == nil && old.buttonMapping == nil && old.menuButtonCorner == nil)

    let escape = KeyboardKey(key: "Escape", code: "Escape", keyCode: 27)
    let mapping: [ControlInput: ControlAction] = [.y: .key(escape), .r2: .click(.secondary), .x: .nothing, .a: .button(.cancel)]
    library.update(id) {
        $0.controlMethod = .controller(mouse: .cursor)
        $0.buttonMapping = mapping
        $0.menuButtonCorner = .bottomLeading
    }

    let reopened = LibraryStore(paths: paths, engines: plugins)
    await reopened.refresh()
    let game = try #require(reopened.game(id))
    #expect(game.controlMethod == .controller(mouse: .cursor))
    #expect(game.buttonMapping == mapping)
    #expect(game.menuButtonCorner == .bottomLeading)
    #expect(game.isLocked && game.playTime == 60)
}

@Test @MainActor func valuesFromANewerVersionCostOnlyThemselves() async throws {
    let paths = try makeTempLibrary()
    try addGame("Secret Game", files: ["data.bin"], to: paths)
    try addGame("Other Game", files: ["data.bin"], to: paths)
    try FileManager.default.createDirectory(at: paths.support, withIntermediateDirectories: true)
    try Data("""
    [{"id": "Secret Game", "title": "My Secret Title", "artwork": {"capsule": "capsule-1.png", "banner": "banner-1.png"},
      "isLocked": true, "addedAt": "2026-01-01T00:00:00Z", "lastPlayedAt": "2026-11-01T00:00:00Z", "playTime": 36000,
      "orientation": "upsideDown", "controlMethod": "telepathy", "menuButtonCorner": "middle",
      "buttonMapping": {"a": {"nothing": {}}, "b": {"teleport": {}}, "paddle1": {"nothing": {}}},
      "metadata": {"title": "Secret", "developers": ["Studio"], "publishers": [], "genres": [],
                   "refs": [{"source": "mobygames", "id": "1"}, {"source": "vndb", "id": "v2"}]}},
     {"title": "No ID"},
     {"id": "Other Game", "title": "Other Game", "artwork": {}, "isLocked": false, "addedAt": "2026-01-01T00:00:00Z",
      "playTime": 0}]
    """.utf8).write(to: paths.libraryFile)

    let library = LibraryStore(paths: paths, engines: [])
    await library.refresh()
    let secret = try #require(library.game(GameID("Secret Game")))
    #expect(secret.title == "My Secret Title" && secret.isLocked && secret.playTime == 36000)
    #expect(secret.lastPlayedAt != nil && secret.artwork == [.capsule: "capsule-1.png"])
    #expect(secret.orientation == nil && secret.controlMethod == nil && secret.menuButtonCorner == nil)
    #expect(secret.buttonMapping == [.a: .nothing])
    #expect(secret.metadata?.title == "Secret" && secret.metadata?.developers == ["Studio"])
    #expect(secret.metadata?.refs == [ExternalRef(source: .vndb, id: "v2")])
    #expect(library.games.map(\.id.rawValue).sorted() == ["Other Game", "Secret Game"])

    library.update(secret.id) { $0.playTime += 60 }
    await library.flush()
    let saved = try #require(JSONSerialization.jsonObject(with: Data(contentsOf: paths.libraryFile)) as? [[String: Any]])
    #expect(saved.contains { $0["id"] == nil && $0["title"] as? String == "No ID" })
    #expect(LibraryStore(paths: paths, engines: []).game(secret.id)?.playTime == 36060)
}

@Test @MainActor func aScanThatChangesNothingWritesNothing() async throws {
    let paths = try makeTempLibrary()
    try addGame("Game", files: ["data.bin"], to: paths)
    let library = LibraryStore(paths: paths, engines: [])
    await library.refresh()
    await library.flush()
    #expect(FileManager.default.fileExists(atPath: paths.libraryFile.path))
    try FileManager.default.removeItem(at: paths.libraryFile)
    await library.refresh()
    await library.flush()
    #expect(!FileManager.default.fileExists(atPath: paths.libraryFile.path))
    library.update(GameID("Game")) { $0.playTime = 1 }
    library.update(GameID("Game")) { $0.playTime = 2 }
    #expect(LibraryStore(paths: paths, engines: []).game(GameID("Game"))?.playTime == 2)
}

@Test @MainActor func aLibraryFileThatIsNotJSONIsSetAsideNotOverwritten() async throws {
    let paths = try makeTempLibrary()
    try addGame("Game", files: ["data.bin"], to: paths)
    try FileManager.default.createDirectory(at: paths.support, withIntermediateDirectories: true)
    let damaged = Data("[{\"id\": \"Game\", \"isLocked\": tr".utf8)
    try damaged.write(to: paths.libraryFile)
    try damaged.write(to: paths.foldersFile)

    let library = LibraryStore(paths: paths, engines: [])
    await library.refresh()
    #expect(library.games.map(\.id.rawValue) == ["Game"])
    let aside = try FileManager.default.contentsOfDirectory(atPath: paths.support.path).filter { $0.contains("unreadable") }
    #expect(aside.count == 2)
    for name in aside { #expect(try Data(contentsOf: paths.support.appendingPathComponent(name)) == damaged) }
}

@Test func controlMethodsSavedBeforeMouseStylesKeepTheirMeaning() throws {
    let saved = try JSONDecoder().decode([ControlMethod].self, from: Data(#"["touchGamepad", "touchMouse", "controllerOnly"]"#.utf8))
    #expect(saved == [.gamepad, .mouse(.cursor), .controller(mouse: .touch)])
    let all = try JSONDecoder().decode([ControlMethod].self, from: JSONEncoder().encode(ControlMethod.allCases))
    #expect(all == ControlMethod.allCases)
    #expect(Set(ControlMethod.allCases.map(\.rawValue)).count == ControlMethod.allCases.count)
}

@Test @MainActor func artworkIsReadableAtOnceAndReplacesTheOldFile() async throws {
    let paths = try makeTempLibrary()
    try addGame("Mystery", files: ["data.bin"], to: paths)
    let library = LibraryStore(paths: paths, engines: [])
    await library.refresh()
    let id = GameID("Mystery")

    try library.setArtwork(Data([1, 2, 3]), fileExtension: "png", slot: .capsule, for: id)
    let first = try #require(library.artworkURL(.capsule, for: id))
    #expect(try Data(contentsOf: first) == Data([1, 2, 3]))

    try library.setArtwork(Data([4, 5]), fileExtension: "jpg", slot: .capsule, for: id)
    try library.setArtwork(Data([6]), fileExtension: "jpg", slot: .capsule, for: id)
    try library.setArtwork(Data([9, 9]), fileExtension: "png", slot: .hero, for: id)
    let latest = try #require(library.artworkURL(.capsule, for: id))
    #expect(latest != first && latest.pathExtension == "jpg")
    #expect(try Data(contentsOf: latest) == Data([6]))
    await library.flush()
    let hero = try #require(library.artworkURL(.hero, for: id))
    #expect(try FileManager.default.contentsOfDirectory(atPath: paths.artworkDirectory(for: id).path).sorted()
        == [latest.lastPathComponent, hero.lastPathComponent].sorted())

    try library.setArtwork(Data([7]), fileExtension: "png", slot: .capsule, for: GameID("Nobody"))
    await library.flush()
    #expect(library.artworkURL(.capsule, for: GameID("Nobody")) == nil)
    #expect(!FileManager.default.fileExists(atPath: paths.artworkDirectory(for: GameID("Nobody")).path))
}

@Test @MainActor func artworkThatCannotBeWrittenLeavesTheOldArtworkInPlace() async throws {
    let paths = try makeTempLibrary()
    try addGame("Mystery", files: ["data.bin"], to: paths)
    let library = LibraryStore(paths: paths, engines: [])
    await library.refresh()
    let id = GameID("Mystery")
    try library.setArtwork(Data([1]), fileExtension: "png", slot: .capsule, for: id)
    let kept = try #require(library.artworkURL(.capsule, for: id))

    try library.setArtwork(Data([2]), fileExtension: "png/..", slot: .capsule, for: id)
    await library.flush()
    for _ in 0..<200 where library.artworkURL(.capsule, for: id) != kept { try await Task.sleep(for: .milliseconds(10)) }
    #expect(library.artworkURL(.capsule, for: id) == kept)
    #expect(try Data(contentsOf: kept) == Data([1]))
}
