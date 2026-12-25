import Foundation
import Observation
import Synchronization
import TestSupport
import Testing
@testable import VNCore

private final class Gate: Sendable {
    private let state = Mutex((open: true, waiting: 0))
    private let opened = DispatchSemaphore(value: 0)

    func close() { state.withLock { $0.open = false } }

    func open() {
        let waiting = state.withLock { state in
            defer { state = (true, 0) }
            return state.waiting
        }
        for _ in 0..<waiting { opened.signal() }
    }

    func pass() {
        let wait = state.withLock { state in
            if !state.open { state.waiting += 1 }
            return !state.open
        }
        if wait { opened.wait() }
    }
}

private struct GatedPlugin: EnginePlugin {
    let gate: Gate
    var descriptor: EngineDescriptor { EngineDescriptor(id: EngineID("any"), displayName: "any", shortName: "any", platforms: [.macOS]) }
    func detect(_ probe: FolderProbe) -> EngineMatch? {
        gate.pass()
        for engine in ["mz", "mv"] where probe.contains("\(engine).txt") {
            return EngineMatch(engine: EngineID(engine), confidence: .certain, evidence: "\(engine).txt")
        }
        return nil
    }
    func makeSession(_ launch: GameLaunch) throws -> any EngineSession { fatalError() }
}

private struct Scratch {
    let base = TestFolders.root.appendingPathComponent(UUID().uuidString, isDirectory: true)
    let gate = Gate()
    var paths: LibraryPaths { LibraryPaths(gamesRoot: base.appendingPathComponent("Games"), support: base.appendingPathComponent("Support")) }

    func add(_ name: String, engine: String, in root: URL? = nil) throws {
        let folder = (root ?? paths.gamesRoot).appendingPathComponent(name, isDirectory: true)
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        for old in ["mz", "mv"] { try? FileManager.default.removeItem(at: folder.appendingPathComponent("\(old).txt")) }
        try Data().write(to: folder.appendingPathComponent("\(engine).txt"))
    }

    func remove(_ name: String, in root: URL? = nil) throws {
        try FileManager.default.removeItem(at: (root ?? paths.gamesRoot).appendingPathComponent(name, isDirectory: true))
    }

    @MainActor func library() -> LibraryStore { LibraryStore(paths: paths, engines: [GatedPlugin(gate: gate)]) }
}

@MainActor private func ids(_ library: LibraryStore) -> [String] { library.games.map(\.id.rawValue).sorted() }

@MainActor private func whenShown(_ library: LibraryStore) async throws {
    for _ in 0..<500 where library.games.isEmpty { try await Task.sleep(for: .milliseconds(10)) }
}

@Test @MainActor func theLastScansGamesShowBeforeDetectionEnds() async throws {
    let scratch = Scratch()
    for name in ["Kept", "Deleted", "Changes"] { try scratch.add(name, engine: "mz") }
    let first = scratch.library()
    await first.refresh()
    await StoredFiles.flush()
    first.update(GameID("Kept")) { $0.playTime = 7 }
    await StoredFiles.flush()
    #expect(FileManager.default.fileExists(atPath: scratch.paths.libraryJournal.path))

    try scratch.remove("Deleted")
    try scratch.add("Changes", engine: "mv")
    try scratch.add("New", engine: "mz")
    scratch.gate.close()
    let library = scratch.library()
    #expect(library.games.isEmpty)
    let scan = Task { await library.refresh() }
    try await whenShown(library)

    #expect(ids(library) == ["Changes", "Kept"])
    #expect(library.game(GameID("Kept"))?.playTime == 7)
    #expect(library.game(GameID("Changes"))?.engine == EngineID("mz"))
    #expect(library.game(GameID("Deleted")) != nil)
    for _ in 0..<500 where library.game(GameID("New")) == nil { try await Task.sleep(for: .milliseconds(10)) }
    #expect(library.game(GameID("New")) != nil && library.game(GameID("New"))?.detected == nil)
    #expect(ids(library) == ["Changes", "Kept"])
    library.update(GameID("Kept")) { $0.title = "Renamed during the scan" }
    library.update(GameID("New")) { $0.playTime = 3 }
    #expect(library.games.first { $0.id == GameID("Kept") }?.title == "Renamed during the scan")

    scratch.gate.open()
    await scan.value
    #expect(ids(library) == ["Changes", "Kept", "New"])
    #expect(library.game(GameID("Changes"))?.engine == EngineID("mv"))
    #expect(library.game(GameID("New"))?.engine == EngineID("mz"))
    #expect(library.game(GameID("New"))?.playTime == 3)
    #expect(library.game(GameID("Kept"))?.title == "Renamed during the scan")
    #expect(library.game(GameID("Kept"))?.playTime == 7)

    await library.flush()
    let reopened = scratch.library()
    #expect(reopened.game(GameID("Kept"))?.title == "Renamed during the scan")
    #expect(reopened.game(GameID("New"))?.playTime == 3)
    #expect(reopened.game(GameID("Changes"))?.engine == EngineID("mv"))
}

@Test @MainActor func aGameRememberedWithoutItsFolderNeverShows() async throws {
    let scratch = Scratch()
    for name in ["Here", "Gone"] { try scratch.add(name, engine: "mz") }
    let first = scratch.library()
    await first.refresh()
    try scratch.remove("Gone")
    await first.refresh()
    #expect(ids(first) == ["Here"])
    await first.flush()

    scratch.gate.close()
    let library = scratch.library()
    #expect(library.game(GameID("Gone")) != nil)
    let scan = Task { await library.refresh() }
    try await whenShown(library)
    #expect(ids(library) == ["Here"])
    scratch.gate.open()
    await scan.value
    #expect(ids(library) == ["Here"])
}

@Test @MainActor func aFirstImportAndAnEmptyLibraryShowNothingUntilDetectionEnds() async throws {
    let scratch = Scratch()
    scratch.gate.close()
    let empty = scratch.library()
    let emptyScan = Task { await empty.refresh() }
    try await Task.sleep(for: .milliseconds(200))
    #expect(empty.games.isEmpty)
    scratch.gate.open()
    await emptyScan.value
    #expect(empty.games.isEmpty)

    for name in ["One", "Two"] { try scratch.add(name, engine: "mz") }
    scratch.gate.close()
    let library = scratch.library()
    let scan = Task { await library.refresh() }
    try await Task.sleep(for: .milliseconds(200))
    #expect(library.games.isEmpty)
    #expect(library.game(GameID("One"))?.detected == nil)
    scratch.gate.open()
    await scan.value
    #expect(ids(library) == ["One", "Two"])
    #expect(library.games.allSatisfy { $0.engine == EngineID("mz") })
}

@Test @MainActor func anAddedFoldersGamesShowFromItsLastScan() async throws {
    let scratch = Scratch()
    let external = scratch.base.appendingPathComponent("External", isDirectory: true)
    for name in ["Away", "Removed"] { try scratch.add(name, engine: "mz", in: external) }
    try scratch.add("Local", engine: "mz")
    let first = scratch.library()
    try await first.addFolder(external)
    #expect(ids(first) == ["Away", "Local", "Removed"])
    await first.flush()

    try scratch.remove("Removed", in: external)
    try scratch.add("Arrived", engine: "mv", in: external)
    scratch.gate.close()
    let library = scratch.library()
    let scan = Task { await library.refresh() }
    try await whenShown(library)
    #expect(ids(library).contains("Local"))
    #expect(!ids(library).contains("Arrived"))
    #expect(library.folderProblems.isEmpty)
    scratch.gate.open()
    await scan.value
    #expect(ids(library) == ["Arrived", "Away", "Local"])
    #expect(library.game(GameID("Arrived"))?.engine == EngineID("mv"))
    #expect(library.folders.first?.lastSeen == ["Arrived", "Away"])
}

@Test @MainActor func aRescanThatChangesNothingLeavesTheListAlone() async throws {
    let scratch = Scratch()
    for name in ["A", "B", "C"] { try scratch.add(name, engine: "mz") }
    let library = scratch.library()
    await library.refresh()
    let before = library.games
    let changed = Mutex(false)
    withObservationTracking { _ = library.games } onChange: { changed.withLock { $0 = true } }
    await library.refresh()
    #expect(library.games == before)
    #expect(!changed.withLock { $0 })

    scratch.gate.close()
    let reopened = scratch.library()
    let scan = Task { await reopened.refresh() }
    try await whenShown(reopened)
    let early = reopened.games
    #expect(ids(reopened) == ["A", "B", "C"])
    let landed = Mutex(false)
    withObservationTracking { _ = reopened.games } onChange: { landed.withLock { $0 = true } }
    scratch.gate.open()
    await scan.value
    #expect(reopened.games == early)
    #expect(!landed.withLock { $0 })
}
