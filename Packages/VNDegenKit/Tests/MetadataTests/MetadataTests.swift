import CoreGraphics
import Foundation
import Synchronization
import TestSupport
import ImageIO
import Testing
import VNCore
@testable import Metadata

private let allKeys: [Credential: String] = [
    .steamGridDBKey: StubNetwork.steamGridDBKey, .igdbClientID: "client", .igdbClientSecret: "secret",
]

@MainActor
private func makeLibrary(_ games: [String]) async throws -> LibraryStore {
    let base = TestFolders.root.appending(path: UUID().uuidString)
    let paths = LibraryPaths(gamesRoot: base.appending(path: "Games"), support: base.appending(path: "Support"))
    for name in games {
        try FileManager.default.createDirectory(at: paths.folder(for: GameID(name)), withIntermediateDirectories: true)
    }
    let library = LibraryStore(paths: paths, engines: [])
    await library.refresh()
    return library
}

@MainActor
private func storedURL(_ slot: ArtworkSlot, _ id: GameID, _ library: LibraryStore) throws -> String? {
    try library.artworkURL(slot, for: id).map { String(decoding: try Data(contentsOf: $0), as: UTF8.self) }
}

@Test func titlesMatchIgnoringCaseAndPunctuation() {
    let candidate = { MetadataCandidate(ref: ExternalRef(source: .steam, id: "1"), title: $0) }
    #expect(TitleMatch.confidentMatch(in: [candidate("Doki Doki Literature Club!")], for: "doki-doki literature club") != nil)
    #expect(TitleMatch.confidentMatch(in: [candidate("No Socks RPG Demo")], for: "No Socks RPG") == nil)
    #expect(TitleMatch.confidentMatch(in: [candidate("Socks")], for: "No Socks RPG") == nil)
}

/// VNDB's "Rinjin" is an obscure 2002 entry, and better-known entries start with that word, such as the one a folder
/// named "Rinjin" was (#62). That waits for the player. An exact title that is the best known of its kind still matches.
@Test func aShortTitleThatBetterKnownEntriesStartWithIsNotConfident() {
    let vn = { (id: String, title: String, votes: Int) in MetadataCandidate(ref: ExternalRef(source: .vndb, id: id), title: title, votes: votes) }
    let rinjin = [vn("v4103", "Rinjin Kansatsu", 99), vn("v6798", "Rinjin", 2), vn("v20484", "Rinjin ni Kowasareteiku Ore no Tsuma", 172),
                  vn("v891", "Furifuri ~Futsuu no Mainichi ni Warikondekita, Fushigi na Rinjin-tachi no Ohanashi Ohanashi~", 16)]
    #expect(TitleMatch.confidentMatch(in: rinjin, for: "Rinjin") == nil)
    #expect(TitleMatch.confidentMatch(in: rinjin, for: "Rinjin ni Kowasareteiku Ore no Tsuma")?.ref.id == "v20484")

    let tsukihime = [vn("v7", "Tsukihime", 11706), vn("v47", "Kagetsu Tooya", 3569), vn("v17909", "Tsukihime -A piece of blue glass moon-", 3082)]
    #expect(TitleMatch.confidentMatch(in: tsukihime, for: "Tsukihime")?.ref.id == "v7")
    // A word that only begins another title is no rival.
    #expect(TitleMatch.confidentMatch(in: [vn("v1", "Mizu", 5), vn("v2", "Mizuiro", 121)], for: "Mizu")?.ref.id == "v1")
}

@Test @MainActor func searchRanksEveryConfiguredSourceByTitle() async {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(allKeys), http: network.http)

    let results = await service.search("Doki Doki Literature Club")

    #expect(results.first?.ref == ExternalRef(source: .vndb, id: "v21905", url: URL(string: "https://vndb.org/v21905")))
    #expect(results.first?.year == "2017")
    let exact = results.prefix { TitleMatch.normalize($0.title) == "doki doki literature club" }
    #expect(Set(exact.map(\.ref.source)) == [.vndb, .igdb, .steam, .steamGridDB])
    #expect(exact.contains { $0.ref.source == .steam && $0.ref.id == "698780" })
    #expect(exact.first { $0.ref.source == .igdb }?.ref.id == "55935")
    #expect(results.contains { $0.ref.id == "1388880" && $0.title == "Doki Doki Literature Club Plus!" })
}

@Test @MainActor func sourcesWithoutKeysAreSkipped() async {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(), http: network.http)

    #expect(service.activeSources == [.vndb, .steam])
    let results = await service.search("Doki Doki Literature Club")

    #expect(!results.isEmpty)
    #expect(network.requests(to: "www.steamgriddb.com").isEmpty)
    #expect(network.requests(to: "api.igdb.com").isEmpty)
    #expect(network.requests(to: "id.twitch.tv").isEmpty)
}

@Test @MainActor func applyMergesEverySourceAndFillsOnlyEmptySlotsBestSourceFirst() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(allKeys), http: network.http)
    let id = GameID("Doki Doki Literature Club")
    let library = try await makeLibrary([id.rawValue])
    try library.setArtwork(Data("mine".utf8), fileExtension: "png", slot: .icon, for: id)

    let vndb = MetadataCandidate(ref: ExternalRef(source: .vndb, id: "v21905"), title: "Doki Doki Literature Club!")
    try await service.apply(vndb, to: id, in: library)

    let game = try #require(library.game(id))
    let metadata = try #require(game.metadata)
    #expect(game.title == "Doki Doki Literature Club!")
    #expect(Dictionary(uniqueKeysWithValues: metadata.refs.map { ($0.source, $0.id) })
        == [.vndb: "v21905", .steam: "698780", .steamGridDB: "21043", .igdb: "55935"])
    #expect(metadata.summary?.hasPrefix("The Literature Club is full of cute girls!") == true, "Steam's text wins over VNDB's")
    #expect(metadata.genres == ["Casual", "Free To Play", "Indie"])
    #expect(metadata.screenshots?.count == 3)
    #expect(metadata.screenshots?.first?.url.host == "shared.akamai.steamstatic.com")
    #expect(metadata.videos?.map(\.title) == ["Launch Trailer"])
    #expect(metadata.developers == ["Team Salvato"])
    #expect(metadata.publishers.contains("Team Salvato"))
    #expect(metadata.releaseDate == "2017-09-22")
    #expect(metadata.rating == 69.1)

    #expect(try storedURL(.capsule, id, library) == "https://cdn2.steamgriddb.com/grid/66cff14a77fb713dc60adc123a8861bd.png")
    #expect(try storedURL(.hero, id, library)?.hasPrefix("https://cdn2.steamgriddb.com/hero/") == true)
    #expect(try storedURL(.logo, id, library)?.hasPrefix("https://cdn2.steamgriddb.com/logo/") == true)
    #expect(try storedURL(.header, id, library)
        == "https://shared.akamai.steamstatic.com/store_item_assets/steam/apps/698780/header.jpg?t=1681943582")
    #expect(try storedURL(.icon, id, library) == "mine")
}

@Test func vndbDescriptionsBecomePlainText() async throws {
    let metadata = try await VNDBProvider(http: StubNetwork().http).details("v21905")

    #expect(metadata.summary?.hasPrefix("Hi, Monika here!") == true)
    #expect(metadata.summary?.contains("[url") == false)
    #expect(metadata.summary?.hasSuffix("[From Itch.io]") == true)
}

@Test @MainActor func aboutFallsBackToIGDBWhenSteamDoesNotKnowTheGame() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(allKeys), http: network.http)
    let id = GameID("Not on Steam")
    let library = try await makeLibrary([id.rawValue])
    let refs = [ExternalRef(source: .igdb, id: StubNetwork.igdbOnlyGameID)]
    library.update(id) { $0.metadata = GameMetadata(summary: "VNDB text", refs: refs) }

    await service.fillAbout(id, in: library)

    let metadata = try #require(library.game(id)?.metadata)
    #expect(metadata.summary?.hasPrefix("Fight groovy enemies") == true)
    #expect(metadata.screenshots?.count == 5)
    #expect(metadata.screenshots?.first?.url.absoluteString.contains("images.igdb.com/igdb/image/upload/t_1080p/") == true)
    #expect(metadata.screenshots?.first?.thumbnail.absoluteString.contains("/t_screenshot_med/") == true)
    #expect(metadata.refs == refs)
}

@Test @MainActor func fillAboutFollowsTheSteamAppIGDBNames() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(allKeys), http: network.http)
    let id = GameID("No Socks RPG")
    let library = try await makeLibrary([id.rawValue])
    library.update(id) { $0.metadata = GameMetadata(refs: [ExternalRef(source: .igdb, id: "411478")]) }

    await service.fillAbout(id, in: library)

    let metadata = try #require(library.game(id)?.metadata)
    #expect(metadata.refs.map(\.source) == [.igdb, .steam])
    #expect(metadata.refs.last?.id == "4929970")
    #expect(metadata.screenshots?.count == 3)
    #expect(metadata.screenshots?.allSatisfy { $0.url.host == "shared.akamai.steamstatic.com" } == true)
}

@Test @MainActor func fillAboutLeavesAMatchConfirmedWhileItRan() async throws {
    let id = GameID("No Socks RPG")
    let library = try await makeLibrary([id.rawValue])
    library.update(id) { $0.metadata = GameMetadata(summary: "A", refs: [ExternalRef(source: .steam, id: "4929970")]) }
    let rematch = GameMetadata(summary: "B", refs: [ExternalRef(source: .vndb, id: "v21905")])
    let network = StubNetwork(beforeAnswer: { request in
        guard request.url?.host == "store.steampowered.com" else { return }
        await MainActor.run { library.update(id) { $0.metadata = rematch } }
    })
    let service = MetadataService(credentials: MemoryCredentials(allKeys), http: network.http)

    await service.fillAbout(id, in: library)

    #expect(library.game(id)?.metadata == rematch)
}

@Test func mergingMetadataLeavesScreenshotsToTheAboutRule() {
    let saved = GameMetadata(screenshots: [])
    #expect(GameMetadata().filling(from: saved).screenshots == nil, "an unfinished lookup stays retryable")
}

@Test @MainActor func fillAboutUpdatesAGameMatchedEarlierOnce() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(allKeys), http: network.http)
    let id = GameID("No Socks RPG")
    let library = try await makeLibrary([id.rawValue])
    let refs = [ExternalRef(source: .igdb, id: "411478"), ExternalRef(source: .steam, id: "4929970")]
    library.update(id) { $0.metadata = GameMetadata(summary: "IGDB text", developers: ["Spicyfuse"], refs: refs) }

    await service.fillAbout(id, in: library)

    let metadata = try #require(library.game(id)?.metadata)
    #expect(metadata.summary?.hasPrefix("Fight groovy enemies") == true)
    #expect(metadata.genres == ["Adventure", "Casual", "RPG"])
    #expect(metadata.developers == ["Spicyfuse"])
    #expect(metadata.screenshots?.count == 3)
    #expect(metadata.screenshots?.allSatisfy { $0.url.host == "shared.akamai.steamstatic.com" } == true, "Steam's screenshots win")

    library.update(id) { $0.metadata?.summary = "kept"; $0.metadata?.screenshots = [] }
    await service.fillAbout(id, in: library)
    #expect(library.game(id)?.metadata?.summary == "kept", "a game with a screenshot list, even an empty one, is left alone")
}

@Test func steamDetailsListTheStoreTrailers() async throws {
    let metadata = try await SteamProvider(http: StubNetwork().http).details("4929970")

    #expect(metadata.videos == [Video(
        title: "No Socks RPG Trailer",
        url: URL(string: "https://video.akamai.steamstatic.com/store_trailers/4929970/784648290/a9f72ee179e79876cf9582c30d557408470a8eb4/1783305300/hls_264_master.m3u8?t=1784005639")!,
        thumbnail: URL(string: "https://shared.akamai.steamstatic.com/store_item_assets/steam/apps/257371229/d861111bf5cc0d2b78c2d6d20ad8d04036d80cb6/movie_600x337.jpg?t=1784005639")!
    )])
}

@Test func steamTrailersWithoutHLSPlayTheirMP4AndOthersAreSkipped() async throws {
    let body = #"""
    {"7": {"success": true, "data": {"name": "Old", "movies": [
     {"id": 1, "name": "Teaser &amp; Gameplay", "thumbnail": "https://cdn.example/1.jpg",
      "webm": {"480": "https://cdn.example/1-480.webm", "max": "https://cdn.example/1-max.webm"},
      "mp4": {"480": "https://cdn.example/1-480.mp4", "max": "https://cdn.example/1-max.mp4"}},
     {"id": 2, "name": "Small", "thumbnail": "https://cdn.example/2.jpg", "mp4": {"480": "https://cdn.example/2-480.mp4"}},
     {"id": 3, "name": "DASH only", "thumbnail": "https://cdn.example/3.jpg", "dash_h264": "https://cdn.example/3.mpd",
      "webm": {"max": "https://cdn.example/3.webm"}}
    ]}}}
    """#
    let http = HTTP { request in
        (Data(body.utf8), HTTPURLResponse(url: request.url!, statusCode: 200, httpVersion: nil, headerFields: nil)!)
    }

    let videos = try await SteamProvider(http: http).details("7").videos

    #expect(videos == [
        Video(title: "Teaser & Gameplay", url: URL(string: "https://cdn.example/1-max.mp4")!, thumbnail: URL(string: "https://cdn.example/1.jpg")!),
        Video(title: "Small", url: URL(string: "https://cdn.example/2-480.mp4")!, thumbnail: URL(string: "https://cdn.example/2.jpg")!),
    ])
}

@Test @MainActor func fillAboutAddsSteamTrailersToAGameWithScreenshotsAndKeepsTheRest() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(allKeys), http: network.http)
    let id = GameID("No Socks RPG")
    let library = try await makeLibrary([id.rawValue])
    let kept = GameMetadata(summary: "kept", genres: ["Mine"], refs: [ExternalRef(source: .steam, id: "4929970")], screenshots: [])
    library.update(id) { $0.metadata = kept }

    await service.fillAbout(id, in: library)

    let metadata = try #require(library.game(id)?.metadata)
    #expect(metadata.videos?.map(\.title) == ["No Socks RPG Trailer"])
    var withoutVideos = metadata
    withoutVideos.videos = nil
    #expect(withoutVideos == kept)

    library.update(id) { $0.metadata?.videos = [] }
    await service.fillAbout(id, in: library)
    #expect(library.game(id)?.metadata?.videos == [], "a known video list, even an empty one, is left alone")
}

@Test @MainActor func trailersStayUnknownWhileSteamFailsAndNeedSteam() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(allKeys), http: network.http)
    let library = try await makeLibrary(["Broken", "Not on Steam"])
    library.update(GameID("Broken")) {
        $0.metadata = GameMetadata(refs: [ExternalRef(source: .steam, id: StubNetwork.failingAppID)], screenshots: [])
    }
    library.update(GameID("Not on Steam")) {
        $0.metadata = GameMetadata(refs: [ExternalRef(source: .igdb, id: "411478")], screenshots: [])
    }

    await service.fillAbout(GameID("Broken"), in: library)
    await service.fillAbout(GameID("Not on Steam"), in: library)

    #expect(library.game(GameID("Broken"))?.metadata?.videos == nil)
    #expect(library.game(GameID("Not on Steam"))?.metadata?.videos == nil)
    #expect(network.requests(to: "api.igdb.com").isEmpty)
}

@Test @MainActor func aboutFromIGDBAloneHasNoTrailers() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(allKeys), http: network.http)
    let id = GameID("Not on Steam")
    let library = try await makeLibrary([id.rawValue])
    library.update(id) { $0.metadata = GameMetadata(refs: [ExternalRef(source: .igdb, id: StubNetwork.igdbOnlyGameID)]) }

    await service.fillAbout(id, in: library)

    #expect(library.game(id)?.metadata?.videos == [])
}

@Test @MainActor func screenshotsStayUnknownWhileSteamFails() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(allKeys), http: network.http)
    let id = GameID("Broken")
    let library = try await makeLibrary([id.rawValue])
    let refs = [ExternalRef(source: .steam, id: StubNetwork.failingAppID), ExternalRef(source: .igdb, id: "411478")]
    library.update(id) { $0.metadata = GameMetadata(refs: refs) }

    await service.fillAbout(id, in: library)

    #expect(library.game(id)?.metadata?.screenshots == nil, "IGDB's screenshots wait until Steam answers")
}

@Test @MainActor func autoMatchAppliesOnlyAConfidentMatch() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(), http: network.http)
    let library = try await makeLibrary(["No Socks RPG", "Socks"])

    await service.autoMatch(GameID("No Socks RPG"), in: library)
    await service.autoMatch(GameID("Socks"), in: library)

    let game = try #require(library.game(GameID("No Socks RPG")))
    #expect(game.metadata?.refs.map(\.id) == ["4929970"])
    #expect(game.metadata?.developers == ["Spicyfuse"])
    #expect(game.metadata?.releaseDate == "2026-07-27")
    #expect(try storedURL(.capsule, game.id, library)?.contains("4929970/8ebdd91b3872955a97fc3cf7e79b035c75f95f74/library_capsule_2x.jpg") == true)
    #expect(try storedURL(.hero, game.id, library)?.contains("/library_hero_2x.jpg") == true)
    #expect(try storedURL(.logo, game.id, library) == noSocksAssets + "b7793f518738a29978a03394e4c967e336df6766/logo_2x.png?t=1785651574")
    #expect(library.game(GameID("Socks"))?.metadata == nil)
    #expect(library.game(GameID("Socks"))?.artwork.isEmpty == true)
}

private let noSocksAssets = "https://shared.akamai.steamstatic.com/store_item_assets/steam/apps/4929970/"

private func libraryLogo(_ logo: String) -> String {
    #"{"data":{"4929970":{"common":{"library_assets_full":{"library_logo":\#(logo)}}}},"status":"success"}"#
}

private func steamLogo(info: String?, storeAnswers: Bool = true, existing: Set<String>) async throws -> [ArtworkCandidate] {
    let http = HTTP { request in
        let url = request.url!
        let (status, body): (Int, Data) = switch url.host {
        case "api.steamcmd.net": info.map { (200, Data($0.utf8)) } ?? (500, Data())
        case "api.steampowered.com": storeAnswers ? (200, StubNetwork.fixture("steam-assets-4929970")) : (500, Data())
        default: existing.contains(url.absoluteString) ? (200, Data()) : (404, Data())
        }
        return (body, HTTPURLResponse(url: url, statusCode: status, httpVersion: nil, headerFields: nil)!)
    }
    return try await SteamProvider(http: http).artwork("4929970", slot: .logo)
}

@Test func steamLogoComesFromTheAppsLibraryAssets() async throws {
    let hashed = noSocksAssets + "b7793f518738a29978a03394e4c967e336df6766/"
    let info = libraryLogo(#"{"image":{"english":"b7793f518738a29978a03394e4c967e336df6766/logo.png"},"image2x":{"english":"b7793f518738a29978a03394e4c967e336df6766/logo_2x.png"}}"#)

    let both = try await steamLogo(info: info, existing: [hashed + "logo_2x.png?t=1785651574", hashed + "logo.png?t=1785651574"])
    #expect(both.map(\.url.absoluteString) == [hashed + "logo_2x.png?t=1785651574"])
    #expect(both.first?.thumbnail?.absoluteString == hashed + "logo.png?t=1785651574")
    #expect(both.first?.slot == .logo)

    let small = try await steamLogo(info: info, existing: [hashed + "logo.png?t=1785651574"])
    #expect(small.map(\.url.absoluteString) == [hashed + "logo.png?t=1785651574"])
    #expect(small.first?.thumbnail == nil)
}

@Test func steamLogoPrefersEnglishThenOtherLanguagesByName() async throws {
    let everything = Set(["zh_2x.png", "zh.png", "en.png", "ko_2x.png", "ja_2x.png", "ja.png"].map { noSocksAssets + $0 + "?t=1785651574" })

    let english = try await steamLogo(info: libraryLogo(#"{"image":{"english":"en.png","schinese":"zh.png"},"image2x":{"schinese":"zh_2x.png"}}"#),
                                      existing: everything)
    #expect(english.map(\.url.absoluteString) == [noSocksAssets + "en.png?t=1785651574"])

    let japanese = try await steamLogo(info: libraryLogo(#"{"image":{"japanese":"ja.png"},"image2x":{"koreana":"ko_2x.png","japanese":"ja_2x.png"}}"#),
                                       existing: everything)
    #expect(japanese.map(\.url.absoluteString) == [noSocksAssets + "ja_2x.png?t=1785651574"])
    #expect(japanese.first?.thumbnail?.absoluteString == noSocksAssets + "ja.png?t=1785651574")
}

@Test func steamLogoFallsBackToTheClassicPathsWhenTheLibraryAssetsAreUnknown() async throws {
    let classic = try await steamLogo(info: nil, existing: [noSocksAssets + "logo_2x.png?t=1785651574"])
    #expect(classic.map(\.url.absoluteString) == [noSocksAssets + "logo_2x.png?t=1785651574"])
    #expect(classic.first?.thumbnail?.absoluteString == noSocksAssets + "logo.png?t=1785651574")

    let noLogo = try await steamLogo(info: libraryLogo("{}"), existing: [noSocksAssets + "logo.png?t=1785651574"])
    #expect(noLogo.map(\.url.absoluteString) == [noSocksAssets + "logo.png?t=1785651574"])

    let unhashed = try await steamLogo(info: nil, storeAnswers: false, existing: [noSocksAssets + "logo.png"])
    #expect(unhashed.map(\.url.absoluteString) == [noSocksAssets + "logo.png"])

    #expect(try await steamLogo(info: nil, storeAnswers: false, existing: []).isEmpty)
}

@Test @MainActor func fillLogoFetchesTheLogoOfAGameMatchedEarlier() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(), http: network.http)
    let id = GameID("No Socks RPG")
    let library = try await makeLibrary([id.rawValue])
    library.update(id) { $0.metadata = GameMetadata(refs: [ExternalRef(source: .steam, id: "4929970")], screenshots: []) }

    await service.fillLogo(id, in: library)

    #expect(try storedURL(.logo, id, library) == noSocksAssets + "b7793f518738a29978a03394e4c967e336df6766/logo_2x.png?t=1785651574")
    #expect(library.game(id).map { Array($0.artwork.keys) } == [.logo], "only the missing logo is fetched")
}

@Test @MainActor func fillLogoAsksOncePerSetOfRefs() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(), http: network.http)
    let library = try await makeLibrary(["Logoless", "VNDB only"])
    let id = GameID("Logoless")
    library.update(id) { $0.metadata = GameMetadata(refs: [ExternalRef(source: .steam, id: StubNetwork.logolessAppID)]) }
    library.update(GameID("VNDB only")) { $0.metadata = GameMetadata(refs: [ExternalRef(source: .vndb, id: "v21905")]) }

    await service.fillLogo(GameID("VNDB only"), in: library)
    #expect(network.requests(to: "api.steamcmd.net").isEmpty, "a game no logo source knows is not looked up")

    await service.fillLogo(id, in: library)
    await service.fillLogo(id, in: library)
    #expect(network.requests(to: "api.steamcmd.net").count == 1)
    #expect(library.game(id)?.artwork[.logo] == nil)

    library.update(id) { $0.metadata?.refs = [ExternalRef(source: .steam, id: "4929970")] }
    await service.fillLogo(id, in: library)
    #expect(network.requests(to: "api.steamcmd.net").count == 2)
    #expect(library.game(id)?.artwork[.logo] != nil)

    await service.fillLogo(id, in: library)
    #expect(network.requests(to: "api.steamcmd.net").count == 2, "a game with a logo is left alone")
}

@Test @MainActor func aCancelledLogoLookupIsTriedAgain() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(), http: network.http)
    let id = GameID("No Socks RPG")
    let library = try await makeLibrary([id.rawValue])
    library.update(id) { $0.metadata = GameMetadata(refs: [ExternalRef(source: .steam, id: "4929970")]) }

    let cancelled = Task { await service.fillLogo(id, in: library) }
    cancelled.cancel()
    await cancelled.value
    #expect(library.game(id)?.artwork[.logo] == nil)

    await service.fillLogo(id, in: library)
    #expect(library.game(id)?.artwork[.logo] != nil)
}

@Test func theResponseMemoKeepsAtMostItsCapacity() async {
    let memo = ResponseMemo()
    for index in 0..<(ResponseMemo.capacity + 50) {
        await memo.store(HTTP.Response(status: 200, data: Data(), mimeType: nil), for: "\(index)")
    }
    #expect(await memo.count == ResponseMemo.capacity)
    #expect(await memo.lookup("\(ResponseMemo.capacity + 49)") != nil)
}

@Test @MainActor func aTitleWithNoConfidentMatchIsSearchedOnceUntilItChanges() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials(), http: network.http)
    let library = try await makeLibrary(["Socks"])
    let id = GameID("Socks")

    await service.autoMatch(id, in: library)
    let searched = network.requests(to: "api.vndb.org").count
    #expect(searched > 0)
    await service.autoMatch(id, in: library)
    #expect(network.requests(to: "api.vndb.org").count == searched)

    library.update(id) { $0.title = "Socks Again" }
    await service.autoMatch(id, in: library)
    #expect(network.requests(to: "api.vndb.org").count > searched)
}

@Test @MainActor func artworkCandidatesComeFromEverySourceThatKnowsTheGame() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials([.steamGridDBKey: StubNetwork.steamGridDBKey]), http: network.http)
    var game = Game(id: GameID("ddlc"), title: "DDLC")
    game.metadata = GameMetadata(refs: [ExternalRef(source: .steam, id: "698780")])

    let capsules = await service.artworkCandidates(for: game, slot: .capsule)
    let icons = await service.artworkCandidates(for: game, slot: .icon)

    #expect(capsules.map(\.source) == [.steamGridDB, .steamGridDB, .steamGridDB, .steam])
    #expect(capsules.last?.url.absoluteString.contains("698780/library_600x900_2x.jpg") == true)
    #expect(icons.first?.url.pathExtension == "png", "an .ico icon is offered as its PNG render")
    #expect(network.requests(to: "www.steamgriddb.com").allSatisfy { !$0.url!.path.contains("search") },
            "a known Steam app ID finds the SteamGridDB game without a title search")
}

/// A PNG of colored bands chosen by `seed`, so one seed at two sizes is the same picture.
private func picture(_ seed: Int, width: Int, height: Int) -> Data {
    let context = CGContext(data: nil, width: width, height: height, bitsPerComponent: 8, bytesPerRow: 0,
                            space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    for band in 0..<8 {
        let shade = CGFloat((band * 37 + seed * 101) % 256) / 255
        context.setFillColor(red: shade, green: 1 - shade, blue: CGFloat(seed % 2), alpha: 1)
        context.fill(CGRect(x: 0, y: band * height / 8, width: width, height: height / 8 + 1))
    }
    let data = NSMutableData()
    let destination = CGImageDestinationCreateWithData(data, "public.png" as CFString, 1, nil)!
    CGImageDestinationAddImage(destination, context.makeImage()!, nil)
    CGImageDestinationFinalize(destination)
    return data as Data
}

@Test @MainActor func artworkCandidatesHideAnotherSourcesCopy() async throws {
    let steam = picture(1, width: 300, height: 450), igdbCopy = picture(1, width: 249, height: 374)
    let other = picture(2, width: 267, height: 400)
    let network = StubNetwork(images: { url in
        switch url.host {
        case "shared.akamai.steamstatic.com": steam
        case "images.igdb.com": igdbCopy
        case "cdn2.steamgriddb.com": other
        default: nil
        }
    })
    let service = MetadataService(credentials: MemoryCredentials(allKeys), http: network.http)
    var game = Game(id: GameID("No Socks RPG"))
    game.metadata = GameMetadata(refs: [ExternalRef(source: .steam, id: "4929970"), ExternalRef(source: .igdb, id: "411478"),
                                        ExternalRef(source: .steamGridDB, id: "5519261")])

    let capsules = await service.artworkCandidates(for: game, slot: .capsule)

    #expect(capsules.map(\.source) == [.steamGridDB, .steam], "IGDB's copy of Steam's capsule is hidden")
}

@Test @MainActor func fingerprintedThumbnailsAreReturnedForDisplay() async throws {
    let steam = picture(1, width: 300, height: 450), other = picture(2, width: 267, height: 400)
    let network = StubNetwork(images: { url in
        switch url.host {
        case "shared.akamai.steamstatic.com", "images.igdb.com": steam
        case "cdn2.steamgriddb.com": other
        default: nil
        }
    })
    let service = MetadataService(credentials: MemoryCredentials(allKeys), http: network.http)
    var game = Game(id: GameID("No Socks RPG"))
    game.metadata = GameMetadata(refs: [ExternalRef(source: .steam, id: "4929970"), ExternalRef(source: .igdb, id: "411478"),
                                        ExternalRef(source: .steamGridDB, id: "5519261")])

    let candidates = await service.artworkCandidates(for: game, slot: .capsule)

    #expect(candidates.map(\.thumbnailData) == [other, steam])
    for candidate in candidates {
        let data = try #require(candidate.thumbnailData)
        #expect(CGImageSourceCreateWithData(data as CFData, nil) != nil, "the grid can decode the retained bytes")
        let url = candidate.thumbnail ?? candidate.url
        #expect(network.requests(to: url.host!).filter { $0.url == url && $0.httpMethod == "GET" }.count == 1)
    }
}

@Test @MainActor func artworkCandidatesKeepOneSourcesLookalikes() async throws {
    let network = StubNetwork(images: { url in
        switch url.host {
        case "cdn2.steamgriddb.com": picture(3, width: 267, height: 400)
        case "shared.akamai.steamstatic.com": picture(3, width: 300, height: 450)
        default: nil
        }
    })
    let service = MetadataService(credentials: MemoryCredentials([.steamGridDBKey: StubNetwork.steamGridDBKey]), http: network.http)
    var game = Game(id: GameID("ddlc"), title: "DDLC")
    game.metadata = GameMetadata(refs: [ExternalRef(source: .steam, id: "698780")])

    let capsules = await service.artworkCandidates(for: game, slot: .capsule)

    #expect(capsules.map(\.source) == [.steamGridDB, .steamGridDB, .steamGridDB],
            "SteamGridDB's uploads all stay, and Steam's matching capsule is hidden")
}

@Test @MainActor func igdbFetchesOneTokenAndReusesIt() async throws {
    let network = StubNetwork()
    let service = MetadataService(credentials: MemoryCredentials([.igdbClientID: "client", .igdbClientSecret: "secret"]),
                                  http: network.http)

    let first = await service.search("Doki Doki Literature Club")
    let second = await service.search("No Socks RPG")
    try await service.checkAccess(.igdb)

    #expect(first.contains { $0.ref.source == .igdb && $0.thumbnail?.absoluteString.hasSuffix("t_cover_small/co6p5e.jpg") == true })
    #expect(second.contains { $0.ref == ExternalRef(source: .igdb, id: "411478", url: nil) })
    #expect(network.requests(to: "id.twitch.tv").count == 2, "one token for searches, a fresh one for the access check")
    #expect(network.requests(to: "api.igdb.com").allSatisfy { $0.value(forHTTPHeaderField: "Client-ID") == "client" })
}

@Test @MainActor func savingKeysEnablesSourcesAndClearingDisablesThem() async throws {
    let credentials = MemoryCredentials()
    let service = MetadataService(credentials: credentials, http: StubNetwork().http)

    try service.setCredentials([.steamGridDBKey: "  \(StubNetwork.steamGridDBKey)\n"])
    #expect(service.activeSources == [.vndb, .steam, .steamGridDB])
    #expect(credentials.values[.steamGridDBKey] == StubNetwork.steamGridDBKey)
    try await service.checkAccess(.steamGridDB)

    try service.setCredentials([.steamGridDBKey: "wrong"])
    await #expect(throws: MetadataError.http(401)) { try await service.checkAccess(.steamGridDB) }

    try service.setCredentials([.steamGridDBKey: ""])
    #expect(service.activeSources == [.vndb, .steam])
    #expect(credentials.values[.steamGridDBKey] == nil)
}

private final class Outage: Sendable {
    private let failing = Mutex<[String: Int]>([:])
    private let tries = Mutex<[String: Int]>([:])

    func stall(_ host: String, times: Int = .max) { failing.withLock { $0[host] = times } }
    func heal(_ host: String) { failing.withLock { $0[host] = nil } }
    func attempts(_ host: String) -> Int { tries.withLock { $0[host] ?? 0 } }

    func http(_ network: StubNetwork, _ health: HostHealth) -> HTTP {
        let send = network.send
        return HTTP(send: { [self] request in
            let host = request.url!.host!
            let fails = failing.withLock { failing in
                guard let left = failing[host], left > 0 else { return false }
                failing[host] = left - 1
                return true
            }
            if fails {
                tries.withLock { $0[host, default: 0] += 1 }
                throw URLError(.timedOut)
            }
            return try await send(request)
        }, health: health)
    }
}

@MainActor
private func snapshot(_ id: GameID, _ library: LibraryStore) throws -> (metadata: GameMetadata?, art: [ArtworkSlot: String]) {
    var art: [ArtworkSlot: String] = [:]
    for slot in ArtworkSlot.allCases { art[slot] = try storedURL(slot, id, library) }
    var metadata = library.game(id)?.metadata
    metadata?.refs.sort { $0.source.rawValue < $1.source.rawValue }
    return (metadata, art)
}

@Test(arguments: ["api.vndb.org", "store.steampowered.com", "api.steampowered.com", "api.steamcmd.net", "shared.akamai.steamstatic.com",
                  "www.steamgriddb.com", "cdn2.steamgriddb.com", "id.twitch.tv", "api.igdb.com"])
@MainActor func aGameMatchedDuringAnOutageIsCompletedOnceTheSourceAnswers(host: String) async throws {
    let id = GameID("Doki Doki Literature Club")
    let outage = Outage()
    let service = MetadataService(credentials: MemoryCredentials(allKeys),
                                  http: outage.http(StubNetwork(), HostHealth(retry: .milliseconds(200))))
    let library = try await makeLibrary([id.rawValue])
    outage.stall(host)

    await service.autoMatch(id, in: library)
    #expect(library.game(id)?.metadata != nil)
    #expect(library.game(id)?.interruptedArtwork != nil)
    #expect((1...4).contains(outage.attempts(host)), "requests already under way fail, and later ones skip the host")

    outage.heal(host)
    try await Task.sleep(for: .milliseconds(1700))
    await library.flush()
    let relaunched = LibraryStore(paths: library.paths, engines: [])
    await relaunched.refresh()
    await service.autoMatch(id, in: relaunched)

    let (metadata, art) = try snapshot(id, relaunched)
    #expect(relaunched.game(id)?.interruptedArtwork == nil)
    #expect(metadata.map { Dictionary(uniqueKeysWithValues: $0.refs.map { ($0.source, $0.id) }) }
        == [.vndb: "v21905", .steam: "698780", .steamGridDB: "21043", .igdb: "55935"])
    #expect(metadata?.screenshots?.isEmpty == false)
    #expect(art[.capsule] == "https://cdn2.steamgriddb.com/grid/66cff14a77fb713dc60adc123a8861bd.png")
    #expect(art[.header] == "https://shared.akamai.steamstatic.com/store_item_assets/steam/apps/698780/header.jpg?t=1681943582")
    #expect(art.count == 5)
}

@Test @MainActor func completingAnInterruptedMatchKeepsWhatThePlayerPicked() async throws {
    let id = GameID("Doki Doki Literature Club")
    let outage = Outage()
    let service = MetadataService(credentials: MemoryCredentials(allKeys),
                                  http: outage.http(StubNetwork(), HostHealth(retry: .milliseconds(20))))
    let library = try await makeLibrary([id.rawValue])
    outage.stall("www.steamgriddb.com")
    await service.autoMatch(id, in: library)
    #expect(library.game(id)?.interruptedArtwork?[.capsule] != nil)

    try library.setArtwork(Data("mine".utf8), fileExtension: "png", slot: .capsule, for: id)
    library.update(id) { $0.title = "My title" }
    outage.heal("www.steamgriddb.com")
    try await Task.sleep(for: .milliseconds(200))
    await service.autoMatch(id, in: library)

    #expect(try storedURL(.capsule, id, library) == "mine")
    #expect(try storedURL(.hero, id, library)?.contains("steamgriddb.com") == true)
    #expect(library.game(id)?.title == "My title")
    #expect(library.game(id)?.interruptedArtwork == nil)
}

@MainActor private final class Marks {
    var library: LibraryStore?
    var seen: [Bool] = []
}

@Test @MainActor func anInterruptedMatchStaysMarkedUntilItsArtIsStored() async throws {
    let id = GameID("Doki Doki Literature Club")
    let outage = Outage()
    let marks = Marks()
    let network = StubNetwork(beforeAnswer: { request in
        guard request.url?.host == "cdn2.steamgriddb.com" else { return }
        await MainActor.run { marks.seen.append(marks.library?.game(id)?.interruptedArtwork != nil) }
    })
    let service = MetadataService(credentials: MemoryCredentials(allKeys),
                                  http: outage.http(network, HostHealth(retry: .milliseconds(20))))
    let library = try await makeLibrary([id.rawValue])
    marks.library = library
    outage.stall("www.steamgriddb.com")
    await service.autoMatch(id, in: library)
    #expect(marks.seen.isEmpty)

    outage.heal("www.steamgriddb.com")
    try await Task.sleep(for: .milliseconds(200))
    await service.autoMatch(id, in: library)

    #expect(marks.seen == [true, true, true, true], "quitting before the last image is stored leaves the game to be retried")
    #expect(library.game(id)?.interruptedArtwork == nil)
}

@Test @MainActor func aMatchThePlayerConfirmsEndsTheRetry() async throws {
    let id = GameID("Doki Doki Literature Club")
    let outage = Outage()
    let service = MetadataService(credentials: MemoryCredentials(allKeys),
                                  http: outage.http(StubNetwork(), HostHealth(retry: .seconds(3600))))
    let library = try await makeLibrary([id.rawValue])
    outage.stall("www.steamgriddb.com")
    await service.autoMatch(id, in: library)
    #expect(library.game(id)?.interruptedArtwork != nil)

    outage.heal("www.steamgriddb.com")
    try await service.apply(MetadataCandidate(ref: ExternalRef(source: .steam, id: "4929970"), title: "No Socks RPG"), to: id, in: library)
    #expect(library.game(id)?.interruptedArtwork == nil)
    #expect(library.game(id)?.metadata?.refs.first == library.game(id)?.metadata?.refs.first { $0.source == .steam })
}

@Test @MainActor func aTitleSearchedWhileASourceIsDownIsSearchedAgain() async throws {
    let network = StubNetwork()
    let outage = Outage()
    let service = MetadataService(credentials: MemoryCredentials(), http: outage.http(network, HostHealth(retry: .seconds(1))))
    let library = try await makeLibrary(["Socks"])
    let id = GameID("Socks")
    outage.stall("api.vndb.org")

    await service.autoMatch(id, in: library)
    #expect(outage.attempts("api.vndb.org") == 1)
    await service.autoMatch(id, in: library)
    #expect(outage.attempts("api.vndb.org") == 1, "a host that is down is skipped")

    try await Task.sleep(for: .milliseconds(1100))
    await service.autoMatch(id, in: library)
    #expect(outage.attempts("api.vndb.org") == 2, "the title was not set aside as unmatched")

    outage.heal("api.vndb.org")
    try await Task.sleep(for: .milliseconds(2100))
    await service.autoMatch(id, in: library)
    #expect(network.requests(to: "api.vndb.org").count == 1)
    #expect(library.game(id)?.metadata == nil)
}

@Test @MainActor func searchesThePlayerStartsStillTryAHostBackgroundWorkSkips() async throws {
    let network = StubNetwork()
    let outage = Outage()
    let service = MetadataService(credentials: MemoryCredentials(), http: outage.http(network, HostHealth(retry: .seconds(3600))))
    outage.stall("api.vndb.org")

    _ = await HTTP.$background.withValue(Interruption()) { await service.search("Doki Doki Literature Club") }
    _ = await HTTP.$background.withValue(Interruption()) { await service.search("Doki Doki Literature Club") }
    #expect(outage.attempts("api.vndb.org") == 1)

    let stillDown = await service.search("Doki Doki Literature Club")
    #expect(outage.attempts("api.vndb.org") == 2)
    #expect(!stillDown.contains { $0.ref.source == .vndb })

    outage.heal("api.vndb.org")
    let answered = await service.search("Doki Doki Literature Club")
    #expect(answered.first?.ref.id == "v21905")

    _ = await HTTP.$background.withValue(Interruption()) { await service.search("No Socks RPG") }
    #expect(network.requests(to: "api.vndb.org").count == 2, "an answer to the player brings the host back for background work")
}

@Test func onlyASlowFailureMarksAHostDown() {
    let health = HostHealth(slow: .seconds(5), retry: .seconds(3600))
    let answer = { (status: Int) in Result<HTTP.Response, any Error>.success(HTTP.Response(status: status, data: Data(), mimeType: nil)) }
    for status in [200, 404, 429, 500, 503] {
        #expect(!health.record("refusing.example", answer(status), after: .milliseconds(30), probe: false))
    }
    for code in [URLError.Code.cannotConnectToHost, .networkConnectionLost, .notConnectedToInternet, .cannotFindHost] {
        #expect(!health.record("refusing.example", .failure(URLError(code)), after: .milliseconds(30), probe: false))
    }
    #expect(!health.record("refusing.example", .failure(CancellationError()), after: .seconds(30), probe: false))
    #expect(!health.record("refusing.example", .failure(URLError(.cancelled)), after: .seconds(30), probe: false))
    #expect(health.admit("refusing.example") == .open)

    #expect(health.record("gateway.example", answer(522), after: .seconds(15), probe: false))
    #expect(health.record("stalled.example", .failure(URLError(.timedOut)), after: .milliseconds(1), probe: false))
    #expect(health.record("dropping.example", .failure(URLError(.networkConnectionLost)), after: .seconds(8), probe: false))
    for host in ["gateway.example", "stalled.example", "dropping.example"] {
        #expect(health.admit(host) == .skip)
    }

    #expect(!health.record("stalled.example", answer(404), after: .milliseconds(30), probe: false))
    #expect(health.admit("stalled.example") == .open)
    #expect(health.admit("gateway.example") == .probe, "one host answering again has the others probed at once")
    #expect(health.admit("gateway.example") == .skip)
    #expect(health.admit("dropping.example") == .probe)
}

@Test func aProbeCancelledWhileItWaitsForItsTurnLetsTheNextRequestProbe() async throws {
    let health = HostHealth(retry: .milliseconds(10))
    let http = HTTP(send: { request in
        (Data(), HTTPURLResponse(url: request.url!, statusCode: 200, httpVersion: nil, headerFields: nil)!)
    }, health: health).paced(by: Pacer(interval: .seconds(3600)))
    _ = try await http.data(.get(URL(string: "https://other.example/a")!), memoize: false)
    #expect(health.record("stalled.example", .failure(URLError(.timedOut)), after: .seconds(20), probe: false))
    try await Task.sleep(for: .milliseconds(20))

    let probe = Task {
        try await HTTP.$background.withValue(Interruption()) { try await http.data(.get(URL(string: "https://stalled.example/a")!), memoize: false) }
    }
    try await Task.sleep(for: .milliseconds(100))
    probe.cancel()
    await #expect(throws: CancellationError.self) { try await probe.value }

    #expect(health.admit("stalled.example") == .probe)
}

@Test @MainActor func rematchingDropsOldMatchFieldsAndRefsButKeepsUserTypedText() async throws {
    let http = HTTP { request in
        let url = request.url!
        let body: String = switch url.path {
        case "/kana/vn": #"{"results":[{"id":"v999","title":"Right Game"}]}"#
        case "/kana/release": #"{"results":[]}"#
        default: #"{"items":[]}"#
        }
        return (Data(body.utf8), HTTPURLResponse(url: url, statusCode: 200, httpVersion: nil, headerFields: nil)!)
    }
    let service = MetadataService(credentials: MemoryCredentials(), http: http)
    let library = try await makeLibrary(["WrongFolder", "CustomFolder", "ManualFolder"])

    let wrong = GameID("WrongFolder")
    library.update(wrong) {
        $0.title = "Wrong Game"
        $0.metadata = GameMetadata(
            title: "Wrong Game", summary: "Wrong summary", developers: ["Wrong Dev"], publishers: ["Wrong Pub"],
            releaseDate: "2020-01-01", genres: ["Wrong"], rating: 50,
            refs: [ExternalRef(source: .vndb, id: "v111"), ExternalRef(source: .steam, id: "12345")]
        )
    }
    let candidate = MetadataCandidate(ref: ExternalRef(source: .vndb, id: "v999"), title: "Right Game")
    try await service.apply(candidate, to: wrong, in: library)

    let corrected = try #require(library.game(wrong))
    #expect(corrected.title == "Right Game")
    #expect(corrected.metadata?.refs.map { ($0.source, $0.id) }.map { "\($0.0.rawValue):\($0.1)" } == ["vndb:v999"])
    #expect(corrected.metadata?.summary == nil)
    #expect(corrected.metadata?.developers.isEmpty == true)
    #expect(corrected.metadata?.publishers.isEmpty == true)
    #expect(corrected.metadata?.releaseDate == nil)
    #expect(corrected.metadata?.genres.isEmpty == true)
    #expect(corrected.metadata?.rating == nil)

    let custom = GameID("CustomFolder")
    library.update(custom) {
        $0.title = "My Custom Name"
        $0.metadata = GameMetadata(
            title: "Wrong Game", summary: "Wrong summary",
            refs: [ExternalRef(source: .steam, id: "12345")]
        )
    }
    try await service.apply(candidate, to: custom, in: library)
    let keptTitle = try #require(library.game(custom))
    #expect(keptTitle.title == "My Custom Name")
    #expect(keptTitle.metadata?.refs.map(\.id) == ["v999"])
    #expect(keptTitle.metadata?.summary == nil)

    let manual = GameID("ManualFolder")
    library.update(manual) {
        $0.metadata = GameMetadata(summary: "My notes", publishers: ["Self"])
    }
    try await service.apply(candidate, to: manual, in: library)
    #expect(library.game(manual)?.metadata?.summary == "My notes")
    #expect(library.game(manual)?.metadata?.publishers == ["Self"])
}
