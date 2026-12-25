import Foundation
import TestSupport
import Testing
@testable import VNCore

private let base = #"[{"id": "A", "playTime": 5}, {"id": "B", "playTime": 6}]"#
private let baseHeader = #"{"digest":"7bc7d9d273ecfc33","size":56}"#
private let folded = #"[{"id": "A", "playTime": 10}, {"id": "B", "playTime": 6}]"#
private let withUnreadable = #"[{"title": "No ID"}, {"id": "A", "playTime": 5}]"#
private let withUnreadableHeader = #"{"digest":"8d7342f6a11a321c","size":48}"#

private func change(_ id: String, playTime: Int) -> String {
    #"{"id":"\#(id)","value":{"id":"\#(id)","playTime":\#(playTime)}}"#
}

private func makeLibrary(_ library: String, journal: [String]? = nil) throws -> LibraryPaths {
    let root = TestFolders.root.appendingPathComponent(UUID().uuidString)
    let paths = LibraryPaths(gamesRoot: root.appendingPathComponent("Games"), support: root.appendingPathComponent("Support"))
    try FileManager.default.createDirectory(at: paths.support, withIntermediateDirectories: true)
    try Data(library.utf8).write(to: paths.libraryFile)
    if let journal { try Data(journal.joined(separator: "\n").utf8).write(to: paths.libraryJournal) }
    return paths
}

@MainActor private func playTimes(_ paths: LibraryPaths) -> [String: TimeInterval] {
    Dictionary(uniqueKeysWithValues: LibraryStore(paths: paths, engines: []).allGames.map { ($0.id.rawValue, $0.playTime) })
}

private func savedPlayTimes(_ paths: LibraryPaths) throws -> [String: Double] {
    let saved = try #require(JSONSerialization.jsonObject(with: Data(contentsOf: paths.libraryFile)) as? [[String: Any]])
    var times: [String: Double] = [:]
    for record in saved { if let id = record["id"] as? String { times[id] = record["playTime"] as? Double } }
    return times
}

private func text(_ url: URL) throws -> String { String(decoding: try Data(contentsOf: url), as: UTF8.self) }

private func setPermissions(_ mode: Int, _ url: URL) throws {
    try FileManager.default.setAttributes([.posixPermissions: mode], ofItemAtPath: url.path)
}

@Test func theJournalDigestOfAFileStaysTheSame() {
    #expect(StoredList<Game>.digest(Data(base.utf8)) == "7bc7d9d273ecfc33")
    #expect(StoredList<Game>.digest(Data(withUnreadable.utf8)) == "8d7342f6a11a321c")
    #expect(StoredList<Game>.digest(Data()) == "cbf29ce484222325")
}

@Test @MainActor func aJournalLeftByAKillIsReplayedAndFolded() async throws {
    let paths = try makeLibrary(base, journal: [baseHeader, change("A", playTime: 10), #"{"id":"B"}"#, change("C", playTime: 3)])
    let library = LibraryStore(paths: paths, engines: [])
    #expect(library.allGames.map(\.id.rawValue).sorted() == ["A", "C"])
    #expect(library.game(GameID("A"))?.playTime == 10)
    await library.flush()
    #expect(!FileManager.default.fileExists(atPath: paths.libraryJournal.path))
    #expect(try savedPlayTimes(paths) == ["A": 10, "C": 3])
    #expect(playTimes(paths) == ["A": 10, "C": 3])
}

@Test @MainActor func aJournalOlderThanLibraryJSONIsIgnored() async throws {
    let paths = try makeLibrary(folded, journal: [baseHeader, change("A", playTime: 3), #"{"id":"B"}"#])
    #expect(playTimes(paths) == ["A": 10, "B": 6])
    await StoredFiles.flush()
    #expect(!FileManager.default.fileExists(atPath: paths.libraryJournal.path))
    #expect(try text(paths.libraryFile) == folded)
}

@Test @MainActor func aJournalWithoutItsLibraryJSONIsIgnored() async throws {
    let paths = try makeLibrary(base, journal: [baseHeader, change("A", playTime: 10)])
    try FileManager.default.removeItem(at: paths.libraryFile)
    let library = LibraryStore(paths: paths, engines: [])
    #expect(library.allGames.isEmpty)
    try FileManager.default.createDirectory(at: paths.folder(for: GameID("A")), withIntermediateDirectories: true)
    await library.refresh()
    await library.flush()
    #expect(!FileManager.default.fileExists(atPath: paths.libraryJournal.path))
    #expect(try savedPlayTimes(paths) == ["A": 0])
}

@Test @MainActor func aTornOrGarbledLineLosesOnlyItself() async throws {
    let paths = try makeLibrary(base, journal: [baseHeader, change("A", playTime: 10), "not json", "{\"id\":\"A\"",
                                                change("B", playTime: 7), #"{"id":"A","value":{"id":"A","pla"#])
    try setPermissions(0o555, paths.support)
    defer { try? setPermissions(0o755, paths.support) }
    let library = LibraryStore(paths: paths, engines: [])
    #expect(playTimes(paths) == ["A": 10, "B": 7])
    library.update(GameID("B")) { $0.playTime = 8 }
    await library.flush()
    #expect(try text(paths.libraryFile) == base)
    #expect(playTimes(paths) == ["A": 10, "B": 8])
    try setPermissions(0o755, paths.support)
    await LibraryStore(paths: paths, engines: []).flush()
    #expect(!FileManager.default.fileExists(atPath: paths.libraryJournal.path))
    #expect(try savedPlayTimes(paths) == ["A": 10, "B": 8])
}

@Test @MainActor func recordsThatCannotBeReadSurviveAReplayAndAFold() async throws {
    let paths = try makeLibrary(withUnreadable, journal: [withUnreadableHeader, change("A", playTime: 10)])
    let library = LibraryStore(paths: paths, engines: [])
    #expect(library.game(GameID("A"))?.playTime == 10)
    await library.flush()
    let saved = try #require(JSONSerialization.jsonObject(with: Data(contentsOf: paths.libraryFile)) as? [[String: Any]])
    #expect(saved.count == 2)
    #expect(saved.contains { $0["id"] == nil && $0["title"] as? String == "No ID" })
    #expect(try savedPlayTimes(paths) == ["A": 10])
}

@Test @MainActor func changesGoToTheJournalUntilAFlushFoldsThem() async throws {
    let paths = try makeLibrary(base)
    let library = LibraryStore(paths: paths, engines: [])
    library.update(GameID("A")) { $0.playTime = 1 }
    library.update(GameID("A")) { $0.playTime = 2 }
    await StoredFiles.flush()
    #expect(try text(paths.libraryFile) == base)
    #expect(try text(paths.libraryJournal).split(separator: "\n").first == Substring(baseHeader))
    #expect(playTimes(paths) == ["A": 2, "B": 6])
    library.update(GameID("B")) { $0.playTime = 9 }
    await library.flush()
    #expect(!FileManager.default.fileExists(atPath: paths.libraryJournal.path))
    #expect(try savedPlayTimes(paths) == ["A": 2, "B": 9])
}

@Test @MainActor func aFailedAppendIsRetriedInFullAtTheNextChange() async throws {
    let paths = try makeLibrary(base)
    let library = LibraryStore(paths: paths, engines: [])
    library.update(GameID("A")) { $0.playTime = 10 }
    await StoredFiles.flush()
    try setPermissions(0o444, paths.libraryJournal)
    library.update(GameID("B")) { $0.playTime = 7 }
    await StoredFiles.flush()
    #expect(try text(paths.libraryFile) == base)
    #expect(try text(paths.libraryJournal).split(separator: "\n").count == 2)
    try setPermissions(0o644, paths.libraryJournal)
    library.update(GameID("A")) { $0.playTime = 11 }
    await StoredFiles.flush()
    #expect(try text(paths.libraryFile) == base)
    #expect(playTimes(paths) == ["A": 11, "B": 7])
}

@Test @MainActor func aFoldThatFailsKeepsBothFiles() async throws {
    let paths = try makeLibrary(base)
    let library = LibraryStore(paths: paths, engines: [])
    library.update(GameID("A")) { $0.playTime = 10 }
    await StoredFiles.flush()
    try setPermissions(0o555, paths.support)
    defer { try? setPermissions(0o755, paths.support) }
    await library.flush()
    #expect(try text(paths.libraryFile) == base)
    #expect(try text(paths.libraryJournal).split(separator: "\n").count == 2)
    #expect(playTimes(paths) == ["A": 10, "B": 6])
}

@Test @MainActor func aRemovedRecordStaysRemoved() async throws {
    let paths = try makeLibrary(base)
    var list = StoredList<Game>(url: paths.libraryFile, journal: paths.libraryJournal)
    let games = list.load()
    list.save(games.filter { $0.id.rawValue == "A" })
    await StoredFiles.flush()
    #expect(try text(paths.libraryJournal) == [baseHeader, #"{"id":"B"}"#].joined(separator: "\n"))
    #expect(playTimes(paths) == ["A": 5])
    await LibraryStore(paths: paths, engines: []).flush()
    #expect(try savedPlayTimes(paths) == ["A": 5])
    #expect(playTimes(paths) == ["A": 5])
}

@Test @MainActor func aLibraryThatCannotBeReadIsNeverWritten() async throws {
    let paths = try makeLibrary(base, journal: [baseHeader, change("A", playTime: 10)])
    try setPermissions(0o000, paths.libraryJournal)
    defer { try? setPermissions(0o644, paths.libraryJournal) }
    let library = LibraryStore(paths: paths, engines: [])
    #expect(library.game(GameID("A"))?.playTime == 5)
    library.update(GameID("A")) { $0.playTime = 20 }
    await library.flush()
    #expect(try text(paths.libraryFile) == base)
    try setPermissions(0o644, paths.libraryJournal)
    #expect(try text(paths.libraryJournal) == [baseHeader, change("A", playTime: 10)].joined(separator: "\n"))
}
