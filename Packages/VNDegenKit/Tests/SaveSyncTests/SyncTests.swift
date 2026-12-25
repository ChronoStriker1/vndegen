import EngineRPGMaker
import Foundation
import Rclone
import TestSupport
import Testing
import VNCore
@testable import SaveSync

/// How a setup logs in to the test share.
enum Login {
    case guest
    /// The user `player`, with this password.
    case password(String)
}

/// A VNDegen library with No Socks RPG, and a save service whose store is a test server reached through rclone: a local
/// folder through rclone's local backend, or a folder on the test SMB share through the smb backend, as in the app.
@MainActor
struct Setup {
    let base: URL
    let library: LibraryStore
    let service: SaveSyncService
    let locations: [SaveLocation]
    let server: TestServer
    let hooks = Hooks()
    let id = GameID("No Socks RPG")
    let game = "No Socks RPG"

    /// `server` shares another setup's store, as a second device does. Without one, the store is a new local folder.
    /// On SMB, each setup gets an rclone remote of its own, as another device has: tests run in parallel, and rclone
    /// rebuilds a remote's config whenever it is created again. `appConnector` uses the app's own connector instead,
    /// which reads the kept password and names the remote from the login.
    init(saves: [String: String] = [:], metadata: GameMetadata? = nil, manifest: URL? = nil, otherGames: [String: String] = [:],
         server shared: TestServer? = nil, login: Login = .guest, appConnector: Bool = false, port: Int? = nil) async throws {
        base = try TestFolders.make("savesync")
        locations = try makeGame(in: base, saves: saves)
        library = LibraryStore(paths: LibraryPaths(gamesRoot: base.appendingPathComponent("Games"), support: base.appendingPathComponent("Support")),
                               engines: [RPGMakerPlugin(.mz)])
        await library.refresh()
        if let metadata { library.update(GameID("No Socks RPG")) { $0.metadata = metadata } }
        let server = if let shared { shared } else { try await TestServer.make(.local) }
        self.server = server
        // Other games already in the store, by title, each with one save at the given path.
        for (title, path) in otherGames {
            var mapping = LudusaviMapping(name: title, drives: ["drive-0": ""])
            mapping.backups = [FullBackup(name: "backup-1", when: Timestamp.epoch, os: "linux", locked: false,
                                          files: [path: FileEntry(hash: sha1("x"), size: 1)], registryHash: nil, children: [])]
            try await server.write(Data(mapping.yamlString().utf8), to: "\(LudusaviMapping.escapeFolderName(title))/mapping.yaml")
        }
        service = SaveSyncService(library: library, connector: Self.connector(hooks, server, library: library,
                                                                            remoteName: appConnector ? nil : "test-\(UUID().uuidString.prefix(8))"),
                                  manifest: manifest, configRetention: nil)
        let share = smbTest ?? (host: "server", port: SMBRemote.defaultPort)
        switch (server.kind, login) {
        case (.ftp, _), (.webdav, _):
            try service.setServer(server.remote(port: port), password: try #require(serverTestPassword), path: server.path)
        case (_, .guest): try service.setServer(host: share.host, port: port ?? share.port, guest: true, username: "", password: "", path: server.path)
        case let (_, .password(password)):
            try service.setServer(host: share.host, port: port ?? share.port, guest: false, username: "player", password: password, path: server.path)
        }
        await service.testConnection()
        #expect(service.connection == .connected)
        await service.refresh()
        await service.manifestRefreshed()
    }

    /// The local store as it is; for remote stores, a test remote using the test password when `remoteName` is given,
    /// or the app's own connector when `remoteName` is nil. The hooks sit around every rc call either way.
    static func connector(_ hooks: Hooks, _ server: TestServer, library: LibraryStore, remoteName: String? = nil) -> SaveSyncService.Connector {
        let production = SaveSyncService.serverConnector(directory: library.paths.support.appendingPathComponent("SaveSync", isDirectory: true))
        return { settings in
            try await hooks.connect {
                switch server.kind {
                case .local: return RemoteAccess(root: server.root)
                case .smb, .ftp, .webdav:
                    if let remoteName {
                        let password = server.kind == .smb ? smbPassword : serverTestPassword
                        return try await RemoteAccess.connect(settings, password: password, name: remoteName)
                    }
                    return try await production(settings)
                }
            }
        }
    }

    var mappingPath: String { "\(game)/mapping.yaml" }

    /// Ludusavi on the Steam Deck backing up its own saves of the game: it downloads the game folder, backs up into it,
    /// and syncs it back up through its own rclone remote, as Ludusavi does.
    func deckBacksUp(_ saves: [String: String], at hour: Double, comment: String? = nil) async throws {
        let deck = base.appendingPathComponent("Deck/NoSocksRPG", isDirectory: true)
        try fm.createDirectory(at: deck.appendingPathComponent("js"), withIntermediateDirectories: true)
        try Data().write(to: deck.appendingPathComponent("js/rmmz_core.js"))
        let deckLocations = RPGMakerPlugin(.mz).saveLocations(folder: deck, dataDirectory: base.appendingPathComponent("Deck/Data"))
        try? fm.removeItem(at: deckLocations[0].directory)
        try write(saves, to: deckLocations[0])
        let copy = try await server.download(game)
        _ = try LudusaviStore(root: copy).backUp(folder: game, title: game, game: id, locations: deckLocations,
                                                 retention: Retention(full: 3, differential: 2),
                                                 now: Date(timeIntervalSince1970: 1_800_000_000 + hour * 3600), os: "linux", comment: comment)
        try await server.upload(copy, game: game)
    }

    /// Ludusavi on the Steam Deck with full retention 1, which writes its one full backup into the game folder itself
    /// (`.`) and replaces it at each backup.
    func deckReplacesItsSoloBackup(_ saves: [String: String], at hour: Double) async throws {
        let copy = try await server.download(game)
        let gameDir = copy.appendingPathComponent(game, isDirectory: true)
        try? fm.removeItem(at: gameDir.appendingPathComponent("drive-0"))
        var files: [String: FileEntry] = [:]
        for (name, content) in saves {
            let url = gameDir.appendingPathComponent("drive-0" + deckSave + name)
            try fm.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
            try Data(content.utf8).write(to: url)
            files[deckSave + name] = FileEntry(hash: sha1(content), size: UInt64(content.utf8.count))
        }
        var mapping = LudusaviMapping(name: game, drives: ["drive-0": ""])
        mapping.backups = [FullBackup(name: ".", when: Timestamp.format(Date(timeIntervalSince1970: 1_800_000_000 + hour * 3600)), os: "linux",
                                      locked: false, files: files, registryHash: nil, children: [])]
        try Data(mapping.yamlString().utf8).write(to: gameDir.appendingPathComponent("mapping.yaml"))
        try await server.upload(copy, game: game)
    }

    /// The backup folders in the game folder on the server.
    func serverFolders() async throws -> Set<String> {
        try await server.names(in: game).filter { $0.hasPrefix("backup-") }
    }

    /// Fails unless every backup the server's mapping.yaml lists has every file, with the recorded hash, and, with
    /// `strays` false, no backup folder is left that it does not list.
    func expectStoreIsWhole(strays: Bool = false, sourceLocation: SourceLocation = #_sourceLocation) async throws {
        let copy = try await server.download(game)
        let mapping = try LudusaviStore(root: copy).mapping(game)
        let gameDir = copy.appendingPathComponent(game)
        for summary in mapping.summaries {
            for (path, stored) in mapping.effectiveFiles(summary.name) ?? [:] {
                let url = gameDir.appendingPathComponent(mapping.storedPath(of: path, in: stored.backup) ?? "")
                let hash = (try? Data(contentsOf: url)).map(LudusaviStore.sha1)
                #expect(hash == stored.entry.hash, "\(summary.name) \(path)", sourceLocation: sourceLocation)
            }
        }
        if !strays {
            #expect(try await serverFolders() == Set(mapping.summaries.map(\.name).filter { $0 != "." }), sourceLocation: sourceLocation)
        }
    }

    func serverMappingData() async throws -> Data { try #require(try await server.read(mappingPath)) }

    func serverMapping() async throws -> LudusaviMapping {
        try LudusaviMapping(yaml: String(decoding: try await serverMappingData(), as: UTF8.self))
    }
}

// MARK: - Manifest and matching

@Test func normalizesTitlesLikeLudusavi() {
    for title in ["foo bar", "Foo Bar", "Foo Bar: Any Arbitrary Edition", "Foo Bar - Any Arbitrary Edition", "Foo Bar™ Any Arbitrary Edition",
                  "Foo Bar® - Any Arbitrary Edition", "Foo Bar Game of the Year Edition", "Foo Bar Special Edition", "Foo Bar (2000)",
                  "Foo:Bar", "Foo: Bar", "Fo'o Bar", "Foo \"Bar\"", "  Foo  Bar  "] {
        #expect(LudusaviTitle.normalize(title) == "foo bar", "\(title)")
    }
    #expect(LudusaviTitle.letters("No Socks RPG") == LudusaviTitle.letters("NoSocksRPG"))
}

@Test func normalizesIrregularTitlesLikeLudusavi() {
    let cases: [(String, String)] = [
        ("Game (\u{FF12}\u{FF10}\u{FF11}\u{FF19})", "game"), ("Game (\u{0661}\u{0662})", "game"), ("Game (12)\u{301}", "game (12)\u{301}"),
        ("x (1) (2)", "x (1)"), ("(1)", "(1)"), ("Foo Edition", "foo edition"), ("edition", "edition"), (" edition", "edition"),
        ("Foo \u{2122} x edition", "foo"), ("\u{DC}n\u{EF}c\u{F6}d\u{E9} \u{2014} Edition", "\u{FC}n\u{EF}c\u{F6}d\u{E9}"),
        ("It\u{2019}s \u{201C}quoted\u{201D}", "its quoted"), ("\u{2122}\u{AE}\u{A9}:-", ""), ("", ""), ("   ", ""),
        ("-\u{301}", "-\u{301}"), ("A \u{301} B", "a \u{301} b"), ("\u{FF26}\u{FF35}\u{FF2C}\u{FF2C}\u{FF1A}\u{FF37}", "\u{FF46}\u{FF55}\u{FF4C}\u{FF4C}\u{FF1A}\u{FF57}"),
        ("\u{130}stanbul", "i\u{307}stanbul"), ("a\u{A0}\u{A0}b", "a\u{A0}\u{A0}b"), ("x\tedition", "x\tedition"),
        ("a: b edition\nc", "a b edition\nc"),
    ]
    for (title, normalized) in cases {
        #expect(LudusaviTitle.normalize(title) == normalized, "\(title.debugDescription)")
    }
}

@Test func theFirstSortedManifestTitleWinsACollision() {
    let index = ManifestIndex(games: ["b game": ManifestGame(), "a game": ManifestGame(), "B Game": ManifestGame(), "A-Game": ManifestGame()])
    #expect(index.title(matching: "a game") == "A-Game")
    #expect(index.title(matching: "AGAME") == "A-Game")
    #expect(index.title(matching: "B GAME") == "B Game")
    #expect(index.title(matching: "bgame") == "B Game")
}

@Test func scansTheManifestFormat() throws {
    let index = ManifestIndex(scanning: try String(contentsOf: fixtures.appendingPathComponent("manifest-excerpt.yaml"), encoding: .utf8))
    #expect(index.games.count == 4)
    #expect(index.game("Test Game 01") == ManifestGame(steamIDs: [1_000_001], installDirs: ["TestGame01"], saveRules: ["<base>/save/*.rmmzsave"]))
    #expect(index.game("Test Game 02") == ManifestGame(steamIDs: [1_000_003, 1_000_004, 1_000_005], installDirs: ["Test Game 02"],
                                                       saveRules: ["<home>/.local/share/testgame02"]))
    #expect(index.title(steamID: 1_000_002) == "Test Game 01")
    #expect(index.title(steamID: 1_000_005) == "Test Game 02")
    #expect(index.title(matching: "test game 03") == "Test Game 03 (2019)")
    #expect(index.title(matching: "TestGame02") == "Test Game 02")
    #expect(index.title(matching: "Test Game 04") == nil)
    let decoded = try JSONDecoder().decode(ManifestIndex.self, from: JSONEncoder().encode(index))
    #expect(decoded.title(steamID: 1_000_001) == "Test Game 01")
}

@MainActor
@Test func aFirstBackupGoesWhereTheDeckKeepsTheGame() async throws {
    let metadata = GameMetadata(title: "Something Else", refs: [ExternalRef(source: .steam, id: "1000002")])
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"], metadata: metadata,
                                manifest: fixtures.appendingPathComponent("manifest-excerpt.yaml"),
                                otherGames: ["Test Game 02": "/home/deck/.local/share/Steam/steamapps/common/Test Game 02/save/file0.rmmzsave",
                                             "Test Game 04": "C:/Program Files (x86)/Steam/steamapps/common/Four/save/file0.rmmzsave",
                                             "Test Game 05": "/home/deck/.local/share/Steam/steamapps/common/Five/www/save/file1.rpgsave"])
    let match = try #require(setup.service.match(for: setup.id))
    #expect(match == GameMatch(folder: "Test Game 01", title: "Test Game 01", source: .steamID(1_000_002), inStore: false))
    #expect(setup.service.manifestRules(for: setup.id) == ["<base>/save/*.rmmzsave"])
    #expect(setup.service.foundGames == 3)

    let report = try await setup.service.checkedBackUp(setup.id)
    #expect(report.paths == [.pcFolder: 1])
    let store = try #require(setup.server.folder)
    let mapping = try LudusaviStore(root: store).mapping("Test Game 01")
    #expect(mapping.name == "Test Game 01")
    #expect(mapping.backups.first?.files.keys.sorted() == ["/home/deck/.local/share/Steam/steamapps/common/TestGame01/save/file1.rmmzsave"])
    // The Deck path runs through a hidden folder, and the bytes must reach the server under it.
    let backup = try #require(mapping.backups.first)
    for (path, entry) in backup.files {
        let stored = store.appendingPathComponent("Test Game 01").appendingPathComponent(try #require(mapping.storedPath(of: path, in: backup.name)))
        #expect(LudusaviStore.sha1(try Data(contentsOf: stored)) == entry.hash)
    }
    #expect(setup.service.match(for: setup.id)?.inStore == true)
}

@MainActor
@Test func storeGamesMatchByTitleAndTheUserCanPickAnother() async throws {
    let setup = try await Setup(otherGames: ["No Socks RPG": deckSave + "file1.rmmzsave", "Other Game": "/x/save/file1.rmmzsave"])
    #expect(setup.service.match(for: setup.id) == GameMatch(folder: "No Socks RPG", title: "No Socks RPG", source: .storeTitle, inStore: true))

    let model = GameSavesModel(service: setup.service, game: setup.id)
    model.choosingGame = true
    // The filter hides the matched folder, where focus would otherwise start, so it starts on the search row above
    // Match automatically.
    model.query = "Other"
    _ = model.handle(.down)
    #expect(model.isFocused(.search))
    _ = model.handle(.down)
    _ = model.handle(.down)
    #expect(model.isFocused(.folder("Other Game")))
    _ = model.handle(.confirm)
    #expect(setup.service.match(for: setup.id) == GameMatch(folder: "Other Game", title: "Other Game", source: .picked, inStore: true))
}

@MainActor
@Test func gameFoldersGoneFromTheServerLeaveTheMirror() async throws {
    let setup = try await Setup(otherGames: ["Other Game": "/x/save/file1.rmmzsave", "Test Game [Deluxe]": "/x/save/file2.rmmzsave"])
    #expect(Set(setup.service.storeGames.keys) == ["Other Game", "Test Game [Deluxe]"])
    try fm.removeItem(at: try #require(setup.server.folder).appendingPathComponent("Other Game"))
    await setup.service.refresh()
    #expect(Set(setup.service.storeGames.keys) == ["Test Game [Deluxe]"])
}

@MainActor
@Test func aNewServiceReadsItsCopyOfTheStoreOffTheMainActorAndWaitsForIt() async throws {
    let title = "No Socks RPG: Deluxe Edition", folder = LudusaviMapping.escapeFolderName(title)
    let setup = try await Setup(otherGames: [title: deckSave + "file1.rmmzsave"])
    #expect(setup.service.match(for: setup.id)?.folder == folder)

    let service = SaveSyncService(library: setup.library, connector: Setup.connector(setup.hooks, setup.server, library: setup.library),
                                  manifest: nil, configRetention: nil)
    #expect(service.storeGames.isEmpty)
    #expect(try await service.backups(for: setup.id).count == 1)
    #expect(service.storeGames == [folder: title])
    #expect(service.match(for: setup.id)?.folder == folder)
}

@MainActor
@Test func theSavesPageListsTheGamesBackupsBeforeTheStoreListAndRestoresOnceItIsIn() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"])
    try await setup.deckBacksUp(["file1.rmmzsave": "deck"], at: 1)
    await setup.service.refresh()
    let released = Locked(false)
    setup.hooks.before("sync/sync") {
        while !released({ $0 }) { try await Task.sleep(for: .milliseconds(10)) }
    }

    let model = GameSavesModel(service: setup.service, game: setup.id)
    let opening = Task { await model.open() }
    for _ in 0 ..< 200 where model.sync == nil { try await Task.sleep(for: .milliseconds(25)) }
    #expect(model.backups.count == 1)
    #expect(model.sync == .conflict(try #require(model.backups.last)))

    model.perform(.restore(try #require(model.backups.last?.name)))
    try await Task.sleep(for: .milliseconds(200))
    #expect(model.busy)
    #expect(try contents(of: setup.locations[0]) == ["file1.rmmzsave": "one"])

    released { $0 = true }
    await opening.value
    for _ in 0 ..< 200 where model.busy { try await Task.sleep(for: .milliseconds(25)) }
    #expect(try contents(of: setup.locations[0]) == ["file1.rmmzsave": "deck"])
    #expect(model.status?.isError == false)
}

@MainActor
@Test func theSavesPageMovesToTheFolderTheFreshStoreListMatchesAndRefusesActionsOnTheOldOne() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "mine"])
    func store(_ folder: String, title: String, backup: String) async throws {
        var mapping = LudusaviMapping(name: title, drives: ["drive-0": ""])
        mapping.backups = [FullBackup(name: backup, when: Timestamp.epoch, os: "linux", locked: false,
                                      files: [deckSave + "file1.rmmzsave": FileEntry(hash: sha1("x"), size: 1)], registryHash: nil, children: [])]
        try await setup.server.write(Data(mapping.yamlString().utf8), to: "\(folder)/mapping.yaml")
    }
    try await store("No Socks RPG", title: "Ein Anderes Spiel", backup: "backup-stale")
    await setup.service.refresh()
    #expect(setup.service.match(for: setup.id)?.folder == "No Socks RPG")
    try await store("Zz Folder", title: "No Socks RPG", backup: "backup-fresh")

    let released = Locked(false)
    setup.hooks.before("sync/sync") {
        while !released({ $0 }) { try await Task.sleep(for: .milliseconds(10)) }
    }
    let model = GameSavesModel(service: setup.service, game: setup.id)
    let opening = Task { await model.open() }
    for _ in 0 ..< 200 where model.backups.isEmpty { try await Task.sleep(for: .milliseconds(25)) }
    #expect(model.backups.map(\.name) == ["backup-stale"])

    model.perform(.restore("backup-stale"))
    released { $0 = true }
    await opening.value
    for _ in 0 ..< 200 where model.busy { try await Task.sleep(for: .milliseconds(25)) }
    #expect(setup.service.match(for: setup.id)?.folder == "Zz Folder")
    #expect(model.backups.map(\.name) == ["backup-fresh"])
    #expect(model.status?.text == "This game's backups changed when the server's game list finished loading. Check them and try again.")
    #expect(try contents(of: setup.locations[0]) == ["file1.rmmzsave": "mine"])
}

@MainActor
@Test func theSavesPageSaysLoadingUntilTheStoreListIsInWhenTheGameHasNoBackupsYet() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "mine"])
    let released = Locked(false)
    setup.hooks.before("sync/sync") {
        while !released({ $0 }) { try await Task.sleep(for: .milliseconds(10)) }
    }
    let model = GameSavesModel(service: setup.service, game: setup.id)
    let opening = Task { await model.open() }
    for _ in 0 ..< 200 where model.sync == nil { try await Task.sleep(for: .milliseconds(25)) }
    #expect(model.sync == .noBackups)
    #expect(model.loading)
    released { $0 = true }
    await opening.value
    #expect(!model.loading)
    #expect(model.backups.isEmpty)
}

@MainActor
@Test func theSavesPageTriesAnUnreachableServerOnceForTheGameAndOnceForTheStoreList() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "mine"])
    setup.hooks.beforeConnect = { _ in throw SaveSyncError.timedOut }
    let before = setup.hooks.connections
    let model = GameSavesModel(service: setup.service, game: setup.id)
    await model.open()
    #expect(setup.hooks.connections - before == 2)
    #expect(model.backups.isEmpty)
    #expect(!model.loading)
    #expect(model.status?.isError == true)
}

// MARK: - Sync

@MainActor
@Test(arguments: StoreKind.all) func backsUpRestoresAndTracksWhoChangedWhat(_ kind: StoreKind) async throws {
    try await TestServer.with(kind) { server in
        let setup = try await Setup(saves: ["file1.rmmzsave": "one", "global.rmmzsave": "g"], server: server)
        let service = setup.service, id = setup.id
        #expect(try await service.status(for: id) == .noBackups)

        let first = try await service.checkedBackUp(id)
        #expect(first.backup != nil && !first.isDifferential)
        #expect(try await service.status(for: id) == .inSync)
        #expect(try await setup.serverMapping().backups.count == 1)

        // Automatic backup only when it is on, and only of saves that changed here.
        try write(["file1.rmmzsave": "two"], to: setup.locations[0])
        #expect(try await service.status(for: id) == .localChanged)
        await service.sessionEnded(id)
        #expect(try await setup.serverMapping().summaries.count == 1)
        service.autoBackup = true
        await service.sessionEnded(id)
        #expect(try await setup.serverMapping().summaries.count == 2)
        #expect(try await service.status(for: id) == .inSync)

        // The Deck backs up newer saves. The game here did not change, so the newer backup is offered before launch.
        try await setup.deckBacksUp(["file1.rmmzsave": "deck", "global.rmmzsave": "g"], at: 1)
        let latest = try #require(try await setup.serverMapping().summaries.last)
        #expect(latest.os == "linux")
        #expect(await service.launchOffer(id) == .newerBackup(latest))
        let backups = try await service.backups(for: id)
        #expect(try await service.preview(id, backup: latest.name) == RestorePreview(replaced: ["file1.rmmzsave"], unchanged: ["global.rmmzsave"]))
        #expect(backups.last == latest)
        _ = try await service.restore(id, backup: nil)
        #expect(try contents(of: setup.locations[0]) == ["file1.rmmzsave": "deck", "global.rmmzsave": "g"])
        #expect(await service.launchOffer(id) == nil)

        // Both sides change: a conflict. Automatic backup leaves it for the user.
        try write(["file1.rmmzsave": "mine"], to: setup.locations[0])
        try await setup.deckBacksUp(["file1.rmmzsave": "deck 2", "global.rmmzsave": "g"], at: 2)
        let deck2 = try #require(try await setup.serverMapping().summaries.last)
        #expect(try await service.status(for: id) == .conflict(deck2))
        await service.sessionEnded(id)
        #expect(try await setup.serverMapping().summaries.last == deck2)

        // Keeping these saves backs them up on top at the next session end.
        service.keepLocalSaves(id, over: deck2)
        #expect(try await service.status(for: id) == .localChanged)
        await service.sessionEnded(id)
        #expect(try await setup.serverMapping().summaries.last?.os == "mac")
        #expect(try await service.status(for: id) == .inSync)

        // Ludusavi on the Mac or Deck can read every backup VNDegen wrote, with the files where mapping.yaml says.
        try await setup.expectStoreIsWhole()
    }
}

@MainActor
@Test func retentionDropsOldBackupsFromTheListAndLeavesTheirFolders() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "v0"])
    setup.service.manualRetention = Retention(full: 1, differential: 1)
    var pruned: [String] = []
    for version in 1 ... 4 {
        try write(["file1.rmmzsave": "v\(version)"], to: setup.locations[0])
        pruned += try await setup.service.checkedBackUp(setup.id).pruned
        try await Task.sleep(for: .seconds(1.1))
    }
    let mapping = try await setup.serverMapping()
    // With one full backup, Ludusavi keeps adding differentials and drops the oldest past the limit.
    #expect(mapping.backups.count == 1 && mapping.backups[0].children.count == 1)
    #expect(pruned.count == 2)
    // Ludusavi deletes the dropped folders at its next backup of the game. VNDegen leaves them.
    #expect(try await setup.serverFolders() == Set(mapping.summaries.map(\.name) + pruned))
    #expect(try contents(of: setup.locations[0]) == ["file1.rmmzsave": "v4"])
}

@MainActor
@Test func theServiceRunsOneOperationAtATime() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"])
    let judged = try await setup.service.check(setup.id).revision
    let attempts = (0 ..< 3).map { _ in Task { try await setup.service.backUp(setup.id, judged: judged) } }
    var made = 0, refused = 0
    for attempt in attempts {
        switch await attempt.result {
        case .success: made += 1
        case .failure(SaveSyncError.changedSinceCheck): refused += 1
        case let .failure(error): Issue.record(error)
        }
    }
    // The first one changes the server, so the others no longer start from the state that was checked.
    #expect(made == 1 && refused == 2)
}

@Test func forgettingExcessBackupsMatchesLudusavi() {
    func full(_ name: String, locked: Bool = false, _ children: [String] = []) -> FullBackup {
        FullBackup(name: name, when: Timestamp.epoch, locked: locked, files: [:], registryHash: nil,
                   children: children.map { DifferentialBackup(name: $0, when: Timestamp.epoch, locked: false, files: [:], registry: nil) })
    }
    var mapping = LudusaviMapping(name: "G", drives: ["drive-0": ""])
    mapping.backups = [full(".", ["d0"]), full("f1", locked: true), full("f2", ["d1", "d2", "d3"]), full("f3")]
    #expect(mapping.forgetExcessBackups(Retention(full: 2, differential: 2)) == ["drive-0", "d0", "d1"])
    #expect(mapping.backups.map(\.name) == ["f1", "f2", "f3"])
    #expect(mapping.backups[1].children.map(\.name) == ["d2", "d3"])
}

// MARK: - Other devices at the same time

/// Locks the differential backup `name` in the mapping.yaml at `url`, as Ludusavi on another device would, and trims
/// that backup's comment so the file keeps its size. Then puts the modification time back: a change that size and
/// whole-second time can't show. Runs inside the service's operation, outside the test's task, so it throws rather
/// than records issues.
private func lockKeepingSizeAndTime(_ url: URL, backup name: String) throws {
    struct Unexpected: Error {}
    let original = try Data(contentsOf: url)
    guard let modified = try fm.attributesOfItem(atPath: url.path)[.modificationDate] as? Date else { throw Unexpected() }
    var mapping = try LudusaviMapping(yaml: String(decoding: original, as: UTF8.self))
    guard let full = mapping.backups.firstIndex(where: { $0.children.contains { $0.name == name } }),
          let diff = mapping.backups[full].children.firstIndex(where: { $0.name == name }),
          let comment = mapping.backups[full].children[diff].comment else { throw Unexpected() }
    mapping.backups[full].children[diff].locked = true
    let excess = mapping.yamlString().utf8.count - original.count
    mapping.backups[full].children[diff].comment = String(comment.dropLast(excess))
    let text = Data(mapping.yamlString().utf8)
    guard text.count == original.count, text != original else { throw Unexpected() }
    try text.write(to: url)
    try fm.setAttributes([.modificationDate: modified], ofItemAtPath: url.path)
}

@MainActor
@Test(arguments: StoreKind.all) func twoDevicesBackingUpInTheSameSecondNeverShareAFolder(_ kind: StoreKind) async throws {
    try await TestServer.with(kind) { server in
        let a = try await Setup(saves: ["file1.rmmzsave": "one"], server: server)
        let b = try await Setup(saves: ["file1.rmmzsave": "one"], server: server)
        _ = try await a.service.checkedBackUp(a.id)
        let second = Date(timeIntervalSince1970: 1_800_000_000)
        a.service.clock = { second }
        b.service.clock = { second }
        try write(["file1.rmmzsave": "from a"], to: a.locations[0])
        try write(["file1.rmmzsave": "from b, longer"], to: b.locations[0])

        // Device B backs up from the same mapping in the same second, while device A's folder is on the server and its
        // mapping.yaml is not yet.
        let other = b.service, otherID = b.id
        let made = Locked<String?>(nil)
        a.hooks.after("sync/copy") {
            let name = try await other.checkedBackUp(otherID).backup
            made { $0 = name }
        }
        await #expect(throws: SaveSyncError.changedDuringBackup) { try await a.service.checkedBackUp(a.id) }

        let mapping = try await a.serverMapping()
        let bName = try #require(made { $0 })
        #expect(mapping.summaries.last?.name == bName)
        #expect(bName.hasSuffix("-" + b.service.deviceID))
        try await a.expectStoreIsWhole()
        #expect(try await b.service.status(for: b.id) == .inSync)
    }
}

@MainActor
@Test func aChangeThatKeepsSizeAndTimeStopsTheBackupAndItsDeletions() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "v0"])
    setup.service.manualRetention = Retention(full: 1, differential: 1)
    _ = try await setup.service.checkedBackUp(setup.id)
    try await setup.deckBacksUp(["file1.rmmzsave": "deck"], at: 1, comment: String(repeating: "x", count: 40))
    let deckDiff = try #require(try await setup.serverMapping().summaries.last?.name)
    try write(["file1.rmmzsave": "v1"], to: setup.locations[0])

    // The Deck locks its backup, which this backup's retention would drop, while this device's folder goes up.
    let url = try #require(setup.server.folder).appendingPathComponent(setup.mappingPath)
    setup.hooks.after("sync/copy") { try lockKeepingSizeAndTime(url, backup: deckDiff) }
    await #expect(throws: SaveSyncError.changedDuringBackup) { try await setup.service.checkedBackUp(setup.id) }

    let mapping = try await setup.serverMapping()
    #expect(mapping.backups[0].children.map(\.name) == [deckDiff])
    #expect(mapping.backups[0].children[0].locked)
    #expect(try await setup.serverFolders().contains(deckDiff))
    try await setup.expectStoreIsWhole()
}

@MainActor
@Test(arguments: StoreKind.all) func aMappingReplacedRightAfterTheBackupKeepsEveryOldBackup(_ kind: StoreKind) async throws {
    try await TestServer.with(kind) { server in
        let setup = try await Setup(saves: ["file1.rmmzsave": "v0"], server: server)
        setup.service.manualRetention = Retention(full: 1, differential: 1)
        _ = try await setup.service.checkedBackUp(setup.id)
        try write(["file1.rmmzsave": "v1"], to: setup.locations[0])
        let first = try #require(try await setup.service.checkedBackUp(setup.id).backup)
        try write(["file1.rmmzsave": "v2"], to: setup.locations[0])
        try await Task.sleep(for: .seconds(1.1))

        // Another device sends the mapping it started from, which still lists `first`, just after this device's goes up.
        let stale = try await setup.serverMappingData(), path = setup.mappingPath
        setup.hooks.after("vndegen/replacefile") { try await server.write(stale, to: path) }
        await #expect(throws: SaveSyncError.changedAfterBackup) { try await setup.service.checkedBackUp(setup.id) }

        #expect(try await setup.serverMappingData() == stale)
        #expect(try await setup.serverFolders().contains(first))
        // The new folder stays too: the mapping might have named it. Ludusavi deletes it once none does.
        #expect(try await setup.serverFolders().count == 3)
        try await setup.expectStoreIsWhole(strays: true)
    }
}

@MainActor
@Test func aReplacedSoloBackupCountsAsNewer() async throws {
    let setup = try await Setup()
    try await setup.deckReplacesItsSoloBackup(["file1.rmmzsave": "deck 1"], at: 1)
    _ = try await setup.service.restore(setup.id, backup: nil)
    #expect(try await setup.service.status(for: setup.id) == .inSync)

    // The Deck replaces `.` with newer saves. The name stays the same.
    try await setup.deckReplacesItsSoloBackup(["file1.rmmzsave": "deck 2"], at: 2)
    let newer = try #require(try await setup.serverMapping().summaries.last)
    #expect(try await setup.service.status(for: setup.id) == .newerBackup(newer))
    _ = try await setup.service.restore(setup.id, backup: nil)
    #expect(try contents(of: setup.locations[0]) == ["file1.rmmzsave": "deck 2"])

    // With saves changed here too, it is a conflict, and automatic backup leaves the Deck's backup alone.
    try await setup.deckReplacesItsSoloBackup(["file1.rmmzsave": "deck 3"], at: 3)
    let newest = try #require(try await setup.serverMapping().summaries.last)
    try write(["file1.rmmzsave": "mine"], to: setup.locations[0])
    #expect(try await setup.service.status(for: setup.id) == .conflict(newest))
    setup.service.autoBackup = true
    await setup.service.sessionEnded(setup.id)
    #expect(try await setup.serverMapping().summaries == [newest])
}

@MainActor
@Test func aSyncRecordFromBeforeBackupTimesAsksInsteadOfBackingUp() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"])
    _ = try await setup.service.checkedBackUp(setup.id)
    try write(["file1.rmmzsave": "two"], to: setup.locations[0])

    // The record as VNDegen wrote it before: the latest backup by name only.
    let url = setup.library.paths.support.appendingPathComponent("SaveSync/settings.json")
    var settings = try #require(try JSONSerialization.jsonObject(with: Data(contentsOf: url)) as? [String: Any])
    var synced = try #require(settings["synced"] as? [String: [String: Any]])
    var record = try #require(synced[setup.id.rawValue])
    let latest = try #require(try await setup.serverMapping().summaries.last)
    record["latest"] = nil
    record["backup"] = latest.name
    synced[setup.id.rawValue] = record
    settings["synced"] = synced
    try JSONSerialization.data(withJSONObject: settings).write(to: url)

    let service = SaveSyncService(library: setup.library, connector: Setup.connector(setup.hooks, setup.server, library: setup.library),
                                 manifest: nil, configRetention: nil)
    #expect(try await service.status(for: setup.id) == .conflict(latest))
    service.autoBackup = true
    await service.sessionEnded(setup.id)
    #expect(try await setup.serverMapping().summaries == [latest])
}

@MainActor
@Test func anAutomaticBackupNeverLandsOnABackupItsCheckDidNotSee() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"])
    _ = try await setup.service.checkedBackUp(setup.id)
    try write(["file1.rmmzsave": "two"], to: setup.locations[0])
    setup.service.autoBackup = true

    // The Deck backs up after the check found only local changes, before the backup reaches the store.
    let opened = Locked<Int?>(nil)
    setup.hooks.beforeConnect = { index in
        let first = opened { start in
            if start == nil { start = index }
            return start!
        }
        if index == first + 1 { try await setup.deckBacksUp(["file1.rmmzsave": "deck"], at: 1) }
    }
    await setup.service.sessionEnded(setup.id)
    setup.hooks.beforeConnect = nil

    let latest = try #require(try await setup.serverMapping().summaries.last)
    #expect(latest.os == "linux")
    #expect(try await setup.service.status(for: setup.id) == .conflict(latest))
}

@MainActor
@Test func aDifferentialWithNothingToStoreGoesUp() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "v1", "file2.rmmzsave": "two"])
    setup.service.manualRetention = Retention(full: 1, differential: 2)
    _ = try await setup.service.checkedBackUp(setup.id)
    try write(["file1.rmmzsave": "v2"], to: setup.locations[0])
    _ = try await setup.service.checkedBackUp(setup.id)
    try await Task.sleep(for: .seconds(1.1))

    // Back to what the full backup holds, so the new differential inherits every file and stores none.
    try write(["file1.rmmzsave": "v1"], to: setup.locations[0])
    let report = try await setup.service.checkedBackUp(setup.id)
    let name = try #require(report.backup)
    #expect(report.isDifferential && report.filesWritten == 0)
    let diff = try #require(try await setup.serverMapping().backups.last?.children.last)
    #expect(diff.name == name && diff.files.isEmpty)
    #expect(try await setup.server.names(in: "\(setup.game)/\(name)").isEmpty)
    #expect(try await setup.serverFolders().contains(name))
    #expect(try await setup.service.status(for: setup.id) == .inSync)
    try await setup.expectStoreIsWhole()
}

/// A Windows PC's Ludusavi backs up registry data beside a backup's files. VNDegen can't read or restore it, but its backups
/// must carry it, or Ludusavi on the PC would restore the latest backup without it.
@MainActor
@Test func aSoloBackupsRegistryComesDownAndMovesIntoTheNextFullBackup() async throws {
    let setup = try await Setup()
    setup.service.manualRetention = Retention(full: 1, differential: 0)
    var mapping = LudusaviMapping(name: setup.game, drives: ["drive-C": "C:"])
    let save = "C:/Games/NoSocksRPG/save/file1.rmmzsave"
    mapping.backups = [FullBackup(name: ".", when: Timestamp.epoch, os: "windows", locked: false,
                                  files: [save: FileEntry(hash: sha1("pc"), size: 2)], registryHash: "reghash", children: [])]
    try await setup.server.write(Data("pc".utf8), to: "\(setup.game)/drive-C/Games/NoSocksRPG/save/file1.rmmzsave")
    try await setup.server.write(Data("Windows Registry Editor Version 5.00\r\n".utf8), to: "\(setup.game)/registry.reg")
    try await setup.server.write(Data(mapping.yamlString().utf8), to: setup.mappingPath)
    await setup.service.refresh()

    try write(["file1.rmmzsave": "mine"], to: setup.locations[0])
    let report = try await setup.service.checkedBackUp(setup.id)
    let name = try #require(report.backup)
    #expect(!report.isDifferential)
    #expect(try await setup.serverMapping().backups.map(\.registryHash) == ["reghash"])
    #expect(try await setup.server.read("\(setup.game)/\(name)/registry.reg") == Data("Windows Registry Editor Version 5.00\r\n".utf8))
}

extension SaveSyncService {
    /// A backup on top of what a status check just saw, as automatic backup and the game page do.
    func checkedBackUp(_ id: GameID) async throws -> BackupReport {
        try await backUp(id, judged: check(id).revision)
    }
}

@MainActor
@Test(arguments: StoreKind.all) func aMappingChangedJustBeforeItsCommitIsNeverOverwritten(_ kind: StoreKind) async throws {
    try await TestServer.with(kind) { server in
        let setup = try await Setup(saves: ["file1.rmmzsave": "one"], server: server)
        _ = try await setup.service.checkedBackUp(setup.id)
        try write(["file1.rmmzsave": "two"], to: setup.locations[0])
        let before = try await setup.serverFolders()

        // The Deck backs up right before this device replaces mapping.yaml.
        let deck = Locked<Data?>(nil)
        setup.hooks.before("vndegen/replacefile") {
            try await setup.deckBacksUp(["file1.rmmzsave": "deck"], at: 1)
            let written = try await setup.serverMappingData()
            deck { $0 = written }
        }
        await #expect(throws: SaveSyncError.changedDuringBackup) { try await setup.service.checkedBackUp(setup.id) }

        // The Deck's mapping.yaml stands byte for byte, with no temporary file beside it, and this device's unlisted
        // folder is gone. Every other folder stays.
        #expect(try await setup.serverMappingData() == deck { $0 })
        #expect(try await setup.server.names(in: setup.game).filter { $0.hasPrefix(".") }.isEmpty)
        let after = try await setup.serverFolders()
        #expect(after.isSuperset(of: before) && after.subtracting(before).count == 1)
        #expect(try await setup.serverMapping().summaries.last?.os == "linux")
        try await setup.expectStoreIsWhole()
    }
}

@MainActor
@Test func aCommitWithNoAnswerDeletesNothingAndTheNextOneReplacesItsTemporaryFile() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"])
    _ = try await setup.service.checkedBackUp(setup.id)
    try write(["file1.rmmzsave": "two"], to: setup.locations[0])
    let mapping = try await setup.serverMappingData(), folders = try await setup.serverFolders()
    let temporary = ".mapping.yaml.vndegen-\(setup.service.deviceID).tmp"

    // The replace call fails without an answer, so VNDegen can't tell whether the rename happened.
    struct NoAnswer: Error {}
    setup.hooks.before("vndegen/replacefile") { throw NoAnswer() }
    do {
        _ = try await setup.service.checkedBackUp(setup.id)
        Issue.record("the backup succeeded")
    } catch SaveSyncError.commitUnconfirmed {}
    #expect(try await setup.serverMappingData() == mapping)
    #expect(try await setup.server.names(in: setup.game).contains(temporary))
    let stray = try await setup.serverFolders().subtracting(folders)
    #expect(stray.count == 1)

    // The next commit replaces the temporary file the failed one left.
    try await Task.sleep(for: .seconds(1.1))
    try write(["file1.rmmzsave": "three"], to: setup.locations[0])
    let report = try await setup.service.checkedBackUp(setup.id)
    #expect(try await setup.serverMapping().summaries.last?.name == report.backup)
    #expect(try await !setup.server.names(in: setup.game).contains(temporary))
    #expect(try await setup.serverFolders().isSuperset(of: stray))
    try await setup.expectStoreIsWhole(strays: true)
}

@MainActor
@Test(arguments: StoreKind.all) func aCommitWhoseAnswerIsLostKeepsWhatItPublished(_ kind: StoreKind) async throws {
    try await TestServer.with(kind) { server in
        let setup = try await Setup(saves: ["file1.rmmzsave": "one"], server: server)
        _ = try await setup.service.checkedBackUp(setup.id)
        try write(["file1.rmmzsave": "two"], to: setup.locations[0])
        let folders = try await setup.serverFolders()

        // The rename happens on the server, and then its answer is lost, so VNDegen can't tell that it happened.
        struct LostAnswer: Error {}
        setup.hooks.after("vndegen/replacefile") { throw LostAnswer() }
        do {
            _ = try await setup.service.checkedBackUp(setup.id)
            Issue.record("the backup succeeded")
        } catch SaveSyncError.commitUnconfirmed {}
        let added = try await setup.serverFolders().subtracting(folders)
        #expect(added.count == 1)
        #expect(try await setup.serverMapping().summaries.last?.name == added.first)
        #expect(try await setup.serverFolders().isSuperset(of: folders))
        try await setup.expectStoreIsWhole()

        // The next check reads the backup the lost answer published, and finds the saves here in it.
        #expect(try await setup.service.status(for: setup.id) == .inSync)
    }
}

@MainActor
@Test func theCommitNeverLeavesAMomentWithoutMappingYaml() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"])
    _ = try await setup.service.checkedBackUp(setup.id)
    try write(["file1.rmmzsave": "two"], to: setup.locations[0])
    let url = try #require(setup.server.folder).appendingPathComponent(setup.mappingPath)
    let old = try Data(contentsOf: url)

    // Another reader polls mapping.yaml for as long as the replace call runs.
    let stop = Locked(false), finished = Locked(false), seen = Locked<[Data?: Int]>([:])
    setup.hooks.before("vndegen/replacefile") {
        Thread.detachNewThread {
            while !stop({ $0 }) {
                let read = try? Data(contentsOf: url)
                seen { $0[read, default: 0] += 1 }
            }
            finished { $0 = true }
        }
        try await Task.sleep(for: .milliseconds(20))
    }
    setup.hooks.after("vndegen/replacefile") {
        try await Task.sleep(for: .milliseconds(20))
        stop { $0 = true }
    }
    _ = try await setup.service.checkedBackUp(setup.id)
    for _ in 0 ..< 200 where !finished({ $0 }) { try await Task.sleep(for: .milliseconds(10)) }

    let new = try Data(contentsOf: url)
    let reads = seen { $0 }
    #expect(reads[nil] == nil)
    #expect(Set(reads.keys) == [old, new])
}

@MainActor
@Test func backUpNowWaitsForAStatusCheck() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"])
    _ = try await setup.service.checkedBackUp(setup.id)
    try write(["file1.rmmzsave": "two"], to: setup.locations[0])

    // The page can't reach the server, so it never sees the Deck's backup that lands meanwhile.
    let model = GameSavesModel(service: setup.service, game: setup.id)
    let refusals = Locked(1)
    setup.hooks.beforeConnect = { _ in
        if refusals({ defer { $0 -= 1 }; return $0 > 0 }) { throw SaveSyncError.timedOut }
    }
    await model.load()
    try await setup.deckBacksUp(["file1.rmmzsave": "deck"], at: 1)

    model.select(.backUp)
    for _ in 0 ..< 100 where model.busy { try await Task.sleep(for: .milliseconds(50)) }
    #expect(try await setup.serverMapping().summaries.last?.os == "linux")
}

@MainActor
@Test func aGameIsInSyncAfterItsOwnBackupOrRestore() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"])
    // The Deck's backup holds a save this device never had.
    try await setup.deckBacksUp(["file1.rmmzsave": "one", "file2.rmmzsave": "deck only"], at: 1)
    let deck = try #require(try await setup.serverMapping().summaries.last)
    try write(["file1.rmmzsave": "two"], to: setup.locations[0])
    _ = try await setup.service.checkedBackUp(setup.id)
    #expect(try await setup.service.status(for: setup.id) == .inSync)

    // Restoring the older backup on purpose leaves the game in sync too, until a save changes.
    _ = try await setup.service.restore(setup.id, backup: deck.name)
    #expect(try contents(of: setup.locations[0]) == ["file1.rmmzsave": "one", "file2.rmmzsave": "deck only"])
    #expect(try await setup.service.status(for: setup.id) == .inSync)
    try write(["file1.rmmzsave": "three"], to: setup.locations[0])
    #expect(try await setup.service.status(for: setup.id) == .localChanged)
}

@MainActor
@Test func aSaveWrittenWhileItsBackupRunsStaysChanged() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"])
    let location = setup.locations[0]
    // The game writes a save right after the backup read and copied the saves.
    setup.service.afterLocalBackup = { try? write(["file1.rmmzsave": "two"], to: location) }
    _ = try await setup.service.checkedBackUp(setup.id)
    #expect(Set(try #require(try await setup.serverMapping().effectiveFiles()).values.map(\.entry.hash)) == [sha1("one")])
    #expect(try await setup.service.status(for: setup.id) == .localChanged)
}

@MainActor
@Test func keepingUnchangedSavesOverANewerBackupBacksThemUp() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"])
    let service = setup.service, id = setup.id
    _ = try await service.checkedBackUp(id)
    try await setup.deckBacksUp(["file1.rmmzsave": "deck"], at: 1)
    let deck = try #require(try await setup.serverMapping().summaries.last)
    #expect(try await service.status(for: id) == .newerBackup(deck))

    service.keepLocalSaves(id, over: deck)
    #expect(try await service.status(for: id) == .localChanged)
    service.autoBackup = true
    await service.sessionEnded(id)
    #expect(try await setup.serverMapping().summaries.last?.os == "mac")
    #expect(try await service.status(for: id) == .inSync)
}

@MainActor
@Test func keepingSavesOverABackupWithMoreSavesBacksUpOnceThenRests() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"])
    let service = setup.service, id = setup.id
    _ = try await service.checkedBackUp(id)
    // The Deck's newer backup has this device's save unchanged, plus one this device doesn't have.
    try await setup.deckBacksUp(["file1.rmmzsave": "one", "file2.rmmzsave": "deck only"], at: 1)
    let deck = try #require(try await setup.serverMapping().summaries.last)
    service.keepLocalSaves(id, over: deck)
    #expect(try await service.status(for: id) == .localChanged)
    service.autoBackup = true
    await service.sessionEnded(id)
    #expect(try await service.status(for: id) == .inSync)
    let count = try await setup.serverMapping().summaries.count
    await service.sessionEnded(id)
    #expect(try await setup.serverMapping().summaries.count == count)
}

// MARK: - A stalled server

@MainActor
@Test(.timeLimit(.minutes(2)), arguments: CloudRemote.Kind.allCases) func aStalledServerHoldsUpNothingAfterIt(_ kind: CloudRemote.Kind) async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"])
    let silent = try SilentServer()
    let idle = Duration.seconds(4), margin = Duration.seconds(12)
    setup.service.timeouts.rclone = RcloneLimits(connect: .seconds(4), idle: idle)
    // An operation limit far past the idle deadline, so only rclone's own deadline can end the call in time.
    setup.service.timeouts.stall = .seconds(100)
    let remote: CloudRemote = switch kind {
    case .smb: .smb(SMBRemote(host: "127.0.0.1", port: silent.port))
    case .ftp: .ftp(FTPRemote(host: "127.0.0.1", port: silent.port, username: "player"))
    case .webdav: .webdav(WebDAVRemote(url: "http://127.0.0.1:\(silent.port)", username: "player"))
    }
    let stalled = SaveServer(remote: remote, path: "games/Ludusavi")
    func stall() async throws { setup.hooks.nextAccess = try await RemoteAccess.connect(stalled, password: kind == .smb ? nil : "secret") }

    // An operation on a share that never answers fails at the idle deadline, and the one queued behind it runs then.
    try await stall()
    var start = ContinuousClock.now
    let connections = setup.hooks.connections
    let first = Task { try await setup.service.status(for: setup.id) }
    for _ in 0 ..< 500 where setup.hooks.connections == connections { try await Task.sleep(for: .milliseconds(10)) }
    let queued = Task { try await setup.service.status(for: setup.id) }
    await #expect(throws: SaveSyncError.timedOut) { try await first.value }
    #expect(try await queued.value == .noBackups)
    #expect(ContinuousClock.now - start < idle + margin)

    // The check before launch gives up at its own limit and lets the game start. The backup queued behind it runs once
    // the check's call has ended.
    try await stall()
    setup.service.timeouts.launchCheck = .milliseconds(300)
    start = ContinuousClock.now
    #expect(await setup.service.launchOffer(setup.id) == nil)
    #expect(ContinuousClock.now - start < .seconds(3))
    #expect(try await setup.service.checkedBackUp(setup.id).backup != nil)
    #expect(ContinuousClock.now - start < idle + margin)

    // The operation limit cancels the call, which then ends at rclone's next step or the idle deadline.
    try await stall()
    setup.service.timeouts.stall = .seconds(1)
    start = ContinuousClock.now
    await #expect(throws: SaveSyncError.timedOut) { try await setup.service.status(for: setup.id) }
    #expect(ContinuousClock.now - start < idle + margin)
    setup.service.timeouts.stall = .seconds(100)
    #expect(try await setup.service.status(for: setup.id) == .inSync)
}

@MainActor
@Test(.timeLimit(.minutes(2))) func aSlowTransferThatKeepsMovingRunsPastTheStallLimit() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": String(repeating: "x", count: 1_500_000)])
    let root = ":local,no_clone:" + setup.server.root
    let service = SaveSyncService(library: setup.library, connector: { _ in
        RemoteAccess(root: root) { method, input in
            var object = try #require(try JSONSerialization.jsonObject(with: input) as? [String: Any])
            object["_config"] = (object["_config"] as? [String: Any] ?? [:]).merging(["BwLimitFile": "256k"]) { _, slow in slow }
            return try await Rclone.call(method, json: JSONSerialization.data(withJSONObject: object))
        }
    }, manifest: nil, configRetention: nil)
    service.timeouts.stall = .seconds(2)
    let start = ContinuousClock.now
    #expect(try await service.checkedBackUp(setup.id).backup != nil)
    #expect(ContinuousClock.now - start > .seconds(4))
}

// MARK: - SMB logins

@MainActor
@Test(.enabled(if: smbTest != nil)) func logsInToTheShareAsGuestOrWithAPassword() async throws {
    try await TestServer.with(.smb) { server in
        let guest = try await Setup(saves: ["file1.rmmzsave": "one"], server: server, appConnector: true)
        #expect(try await guest.service.checkedBackUp(guest.id).backup != nil)
        guard let smbPassword else { return }
        let player = try await Setup(saves: ["file1.rmmzsave": "two"], server: server, login: .password(smbPassword), appConnector: true)
        #expect(try player.service.storedPassword() == smbPassword)
        #expect(try await player.service.checkedBackUp(player.id).backup != nil)
        try await player.expectStoreIsWhole()

        let share = try #require(smbTest)
        try player.service.setServer(host: share.host, port: share.port, guest: false, username: "player", password: "not the password", path: server.path)
        await player.service.testConnection()
        #expect(player.service.connection == .failed(SaveSyncError.loginRefused.localizedDescription))
    }
}

@MainActor
@Test(.enabled(if: !StoreKind.loggedIn.isEmpty), arguments: StoreKind.loggedIn) func aWrongPasswordIsRefusedAsOnTheShare(_ kind: StoreKind) async throws {
    try await TestServer.with(kind) { server in
        let player = try await Setup(saves: ["file1.rmmzsave": "one"], server: server, appConnector: true)
        #expect(try player.service.storedPassword() == serverTestPassword)
        #expect(try await player.service.checkedBackUp(player.id).backup != nil)
        try player.service.setServer(server.remote(), password: "not the password", path: server.path)
        await player.service.testConnection()
        #expect(player.service.connection == .failed(SaveSyncError.loginRefused.localizedDescription))
    }
}

@MainActor
@Test(.enabled(if: !StoreKind.loggedIn.isEmpty), arguments: StoreKind.loggedIn) func aConnectionCutMidUploadRecordsNothing(_ kind: StoreKind) async throws {
    try await TestServer.with(kind) { server in
        let target: Int? = switch try server.remote() {
        case let .ftp(ftp): ftp.port
        case let .webdav(webdav): URLComponents(string: webdav.url)?.port
        case .smb: nil
        }
        let proxy = try CuttingProxy(to: try #require(target))
        let setup = try await Setup(saves: ["file1.rmmzsave": "one", "global.rmmzsave": "g"], server: server, port: proxy.port)
        _ = try await setup.service.checkedBackUp(setup.id)
        let mapping = try await server.read(setup.mappingPath)
        let folders = try await setup.serverFolders()

        try write(["file1.rmmzsave": String(repeating: "two", count: 2_000_000), "global.rmmzsave": "g2"], to: setup.locations[0])
        proxy.cut(whenClientSends: kind == .ftp ? "STOR " : "PUT ", time: 2)
        await #expect(throws: (any Error).self) { try await setup.service.checkedBackUp(setup.id) }
        #expect(!proxy.armed)
        #expect(try await server.read(setup.mappingPath) == mapping)
        #expect(try await setup.serverFolders().isSuperset(of: folders))
        try await setup.expectStoreIsWhole(strays: true)

        #expect(try await setup.service.checkedBackUp(setup.id).backup != nil)
        #expect(try await setup.serverMapping().summaries.count == 2)
        try await setup.expectStoreIsWhole(strays: true)
    }
}

@Test func aChangedLoginNamesANewRemote() async throws {
    let server = SaveServer(remote: .smb(SMBRemote(host: "nas.example", username: "player")), path: "/games/Ludusavi/")
    let first = try await RemoteAccess.connect(server, password: "one")
    #expect(first.root.hasPrefix("vndegen-") && first.root.hasSuffix(":games/Ludusavi"))
    #expect(try await RemoteAccess.connect(server, password: "one").root == first.root)
    #expect(try await RemoteAccess.connect(server, password: "two").root != first.root)
    var guest = server
    guest.remote = .smb(SMBRemote(host: "nas.example"))
    #expect(try await RemoteAccess.connect(guest, password: "ignored").root == RemoteAccess.connect(guest, password: nil).root)
}

@MainActor
@Test func aFirstBackupNeverCreatesAMissingStoreFolder() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"])
    // The path now names a folder the share does not have, as a typo in Settings would.
    let store = try #require(setup.server.folder)
    try FileManager.default.removeItem(at: store)
    await #expect(throws: SaveSyncError.noStoreFolder(setup.server.path)) { try await setup.service.checkedBackUp(setup.id) }
    #expect(!FileManager.default.fileExists(atPath: store.path))
}

@MainActor
@Test func theSavesPageFollowsTheMirroredMapping() async throws {
    let setup = try await Setup(saves: ["file1.rmmzsave": "one"])
    #expect(setup.service.locations(for: setup.id).first?.recorded == nil)
    _ = try await setup.service.checkedBackUp(setup.id)
    let recorded = try #require(setup.service.locations(for: setup.id).first?.recorded)
    #expect(setup.service.locations(for: setup.id).first?.recorded == recorded)

    let elsewhere = "/home/deck/elsewhere/NoSocksRPG/save/"
    var mapping = LudusaviMapping(name: setup.game, drives: ["drive-0": ""])
    mapping.backups = [FullBackup(name: "backup-1", when: Timestamp.epoch, os: "linux", locked: false,
                                  files: [elsewhere + "file1.rmmzsave": FileEntry(hash: sha1("x"), size: 1)], registryHash: nil, children: [])]
    try await setup.server.write(Data(mapping.yamlString().utf8), to: "\(setup.game)/mapping.yaml")
    await setup.service.refresh()
    #expect(setup.service.locations(for: setup.id).first?.recorded == elsewhere)
}

@MainActor
@Test func unreadableMappingThrowsInsteadOfReportingNoBackups() async throws {
    let setup = try await Setup()
    try await setup.server.write(Data("name: |\n  block\n".utf8), to: setup.mappingPath)

    await #expect(throws: YAMLError.self) { _ = try await setup.service.backups(for: setup.id) }
    await #expect(throws: YAMLError.self) { _ = try await setup.service.check(setup.id) }
}

@Test func storeMatchesPickTheFirstFolderByTitleThenFolderName() {
    let games = ["B Folder": "Moon Quest", "A Folder": "moon quest", "Moon Quest": "Other", "Star-Saga": "Unrelated", "Zed": "Star Saga (2019)",
                 "\u{FF26}\u{FF55}\u{FF4C}\u{FF4C}": "\u{FF26}\u{FF35}\u{FF2C}\u{FF2C}", "Empty1": "\u{2122}\u{AE}\u{A9}", "Empty0": "",
                 "NoSocksRPG": "NoSocksRPG"]
    var added = StoreMatches()
    for (folder, title) in games.sorted(by: { $0.key > $1.key }) { added.add(folder, title: title) }
    let expected: [(String, String?)] = [
        ("MOON QUEST", "A Folder"), ("Moon Quest: Deluxe Edition", "A Folder"), ("moonquest", "A Folder"), ("star saga", "Zed"),
        ("Star.Saga", "Star-Saga"), ("\u{FF26}\u{FF55}\u{FF4C}\u{FF4C}", "\u{FF26}\u{FF55}\u{FF4C}\u{FF4C}"), ("\u{2122}", "Empty0"),
        ("No Socks RPG", "NoSocksRPG"), ("Missing", nil),
    ]
    for (title, folder) in expected {
        #expect(StoreMatches(games).folder(matching: title) == folder, "\(title)")
        #expect(added.folder(matching: title) == folder, "\(title)")
    }
    #expect(StoreMatches().folder(matching: "Moon Quest") == nil)
}
