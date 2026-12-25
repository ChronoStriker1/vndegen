import Foundation
import Observation
import OSLog
import VNCore

/// A search hit the user can confirm as "this is the game".
public struct MetadataCandidate: Identifiable, Hashable, Sendable {
    public var ref: ExternalRef
    public var title: String
    public var year: String?
    public var thumbnail: URL?
    /// How many people rated the entry on its source, where the source says, as VNDB does.
    public var votes: Int?
    public var id: String { "\(ref.source.rawValue):\(ref.id)" }

    public init(ref: ExternalRef, title: String, year: String? = nil, thumbnail: URL? = nil, votes: Int? = nil) {
        self.ref = ref
        self.title = title
        self.year = year
        self.thumbnail = thumbnail
        self.votes = votes
    }
}

/// An image the user can pick for an artwork slot.
public struct ArtworkCandidate: Identifiable, Hashable, Sendable {
    public var slot: ArtworkSlot
    public var source: MetadataSource
    public var url: URL
    public var thumbnail: URL?
    /// Bytes already fetched for fingerprinting, retained by the picker until it closes.
    public internal(set) var thumbnailData: Data?
    public var id: URL { url }

    public init(slot: ArtworkSlot, source: MetadataSource, url: URL, thumbnail: URL? = nil) {
        self.slot = slot
        self.source = source
        self.url = url
        self.thumbnail = thumbnail
    }
}


private let log = Logger(subsystem: "com.chronostriker1.vndegen", category: "metadata")

/// Entry point the UI uses for metadata and artwork from VNDB, IGDB, Steam, and SteamGridDB.
@MainActor
@Observable
public final class MetadataService {
    /// Which sources to ask for each slot, best first.
    static let artworkPriority: [ArtworkSlot: [MetadataSource]] = [
        .capsule: [.steamGridDB, .steam, .igdb, .vndb],
        .hero: [.steamGridDB, .steam, .igdb, .vndb],
        .logo: [.steamGridDB, .steam],
        .header: [.steam, .steamGridDB],
        .icon: [.steamGridDB],
    ]
    /// Which sources fill the About section (summary, genres, and screenshots), best first. Each field comes from the
    /// first of these that has it, whichever source the user confirmed.
    static let aboutPriority: [MetadataSource] = [.steam, .igdb]

    @ObservationIgnored private let http: HTTP
    @ObservationIgnored private let credentials: any CredentialStore
    @ObservationIgnored private let keyless: [any MetadataProvider]
    private var providers: [any MetadataProvider] = []
    @ObservationIgnored private var unmatched: [GameID: String] = [:]
    @ObservationIgnored private var logoLookups: [GameID: [ExternalRef]] = [:]

    public convenience init() {
        self.init(credentials: KeychainCredentials(), http: .live())
    }

    init(credentials: any CredentialStore, http: HTTP) {
        self.http = http
        self.credentials = credentials
        keyless = [VNDBProvider(http: http), SteamProvider(http: http)]
        reloadProviders()
    }

    /// Sources that will be queried. VNDB and Steam always are. SteamGridDB and IGDB need keys.
    public var activeSources: [MetadataSource] { providers.map(\.source) }

    /// Searches every configured source.
    public func search(_ title: String) async -> [MetadataCandidate] {
        await searchAll(title).hits
    }

    private func searchAll(_ title: String) async -> (hits: [MetadataCandidate], complete: Bool) {
        let providers = providers
        let (found, complete) = await withTaskGroup(of: ([MetadataCandidate], Bool).self) { group in
            for provider in providers {
                group.addTask {
                    do {
                        return (try await provider.search(title), true)
                    } catch {
                        log.error("\(provider.source.displayName, privacy: .public) search failed: \(error.localizedDescription, privacy: .public)")
                        return ([], !Self.isOutage(error))
                    }
                }
            }
            var all: [MetadataCandidate] = []
            var complete = true
            for await (hits, answered) in group {
                all += hits
                complete = complete && answered
            }
            return (all, complete)
        }
        return (TitleMatch.rank(found, for: title), complete)
    }

    /// Fetches full metadata for the confirmed match, stores it on the game, and fills empty artwork slots.
    public func apply(_ candidate: MetadataCandidate, to id: GameID, in library: LibraryStore) async throws {
        try await apply(candidate, to: id, in: library, retrying: nil)
    }

    private func apply(_ candidate: MetadataCandidate, to id: GameID, in library: LibraryStore, retrying earlier: Game?) async throws {
        guard let primary = provider(for: candidate.ref.source) else { throw MetadataError.sourceUnavailable(candidate.ref.source) }
        let first = try await primary.details(candidate.ref.id)
        let refs = await resolveRefs(title: first.title ?? candidate.title, known: first.refs)

        // The confirmed source wins every field it has, except the About fields. The others fill gaps in search priority order.
        let others = refs.filter { $0.source != candidate.ref.source }
        var details = await details(others)
        var merged = first
        merged.refs = refs
        for source in TitleMatch.searchPriority { merged = merged.filling(from: details[source]) }
        details[candidate.ref.source] = first
        let asked = Set(others.compactMap { provider(for: $0.source)?.source } + [candidate.ref.source])
        merged = Self.preferringAbout(merged, details: details, asked: asked)

        if let earlier, library.game(id)?.metadata?.refs != earlier.metadata?.refs { return }
        let replaceable = earlier?.interruptedArtwork ?? [:]
        library.update(id) { game in
            let before = game.metadata
            let sameMatch = before.map {
                $0.refs.isEmpty || $0.refs.contains { $0.source == candidate.ref.source && $0.id == candidate.ref.id }
            } ?? false
            if earlier == nil,
               game.title == game.id.rawValue || game.title == game.folderName
                   || (before?.title != nil && game.title == before?.title) {
                if let title = merged.title {
                    game.title = title
                } else if before?.title != nil, game.title == before?.title {
                    game.title = game.folderName ?? game.id.rawValue
                }
            }
            game.metadata = sameMatch ? merged.filling(from: before) : merged
            if earlier != nil {
                game.metadata?.screenshots = merged.screenshots ?? before?.screenshots
                game.metadata?.videos = merged.videos ?? before?.videos
            }
            game.interruptedArtwork = earlier != nil || HTTP.background?.hasHappened == true ? replaceable : nil
        }
        let applied = library.game(id)?.metadata?.refs
        let filled = await fillArtwork(id, refs: merged.refs, replacing: replaceable, in: library)
        let interrupted = HTTP.background?.hasHappened == true
        guard interrupted || earlier != nil, library.game(id)?.metadata?.refs == applied else { return }
        library.update(id) { $0.interruptedArtwork = interrupted ? replaceable.merging(filled) { $1 } : nil }
    }

    /// Finds a match by title and applies it, for games that have no metadata yet.
    /// Only a confident match is applied. Anything less waits for the user to pick.
    public func autoMatch(_ id: GameID, in library: LibraryStore) async {
        await HTTP.$background.withValue(Interruption()) { await matchUnattended(id, in: library) }
    }

    private func matchUnattended(_ id: GameID, in library: LibraryStore) async {
        guard let game = library.game(id) else { return }
        if game.interruptedArtwork != nil, let ref = game.metadata?.refs.first {
            do {
                try await apply(MetadataCandidate(ref: ref, title: game.title), to: id, in: library, retrying: game)
            } catch {
                log.error("retry of \(id.rawValue, privacy: .public) failed: \(error.localizedDescription, privacy: .public)")
            }
            return
        }
        guard game.metadata == nil, unmatched[id] != game.title else { return }
        let (found, complete) = await searchAll(game.title)
        guard let match = TitleMatch.confidentMatch(in: found, for: game.title) else {
            if !found.isEmpty, complete { unmatched[id] = game.title }
            return
        }
        do {
            try await apply(match, to: id, in: library)
        } catch {
            log.error("auto-match of \(id.rawValue, privacy: .public) failed: \(error.localizedDescription, privacy: .public)")
        }
    }

    /// Brings the About section of a game matched before it took Steam's text and screenshots first up to date.
    public func fillAbout(_ id: GameID, in library: LibraryStore) async {
        guard let metadata = library.game(id)?.metadata else { return }
        guard metadata.screenshots == nil else { return await fillVideos(id, metadata: metadata, in: library) }
        let refs = aboutRefs(metadata.refs)
        var details = await details(refs)
        // An IGDB entry can name the game's Steam app, which outranks it.
        var known = Set(refs.map(\.source))
        let found = aboutRefs(details.values.flatMap(\.refs)).filter { known.insert($0.source).inserted }
        details.merge(await self.details(found)) { first, _ in first }
        library.update(id) { game in
            // A match the user confirmed while this ran wins.
            guard var current = game.metadata, current.refs == metadata.refs, current.screenshots == nil else { return }
            current.refs += found
            game.metadata = Self.preferringAbout(current, details: details, asked: known)
        }
    }

    private func fillVideos(_ id: GameID, metadata: GameMetadata, in library: LibraryStore) async {
        guard metadata.videos == nil, let steam = metadata.refs.first(where: { $0.source == .steam }) else { return }
        guard let answer = await details([steam])[.steam] else { return }
        library.update(id) { game in
            guard game.metadata?.refs == metadata.refs, game.metadata?.videos == nil else { return }
            game.metadata?.videos = answer.videos ?? []
        }
    }

    public func fillLogo(_ id: GameID, in library: LibraryStore) async {
        guard let game = library.game(id), game.artwork[.logo] == nil, let refs = game.metadata?.refs, logoLookups[id] != refs,
              refs.contains(where: { Self.artworkPriority[.logo]?.contains($0.source) == true }) else { return }
        logoLookups[id] = refs
        _ = await fill(.logo, id, refs: refs, in: library)
        if Task.isCancelled, logoLookups[id] == refs { logoLookups[id] = nil }
    }

    /// Every image for `slot` from sources that know the game, best source first, each picture once.
    public func artworkCandidates(for game: Game, slot: ArtworkSlot) async -> [ArtworkCandidate] {
        let refs = await resolveRefs(title: game.metadata?.title ?? game.title, known: game.metadata?.refs ?? [])
        return await distinct(candidates(slot, refs: refs))
    }

    /// Downloads the candidate and stores it in the slot.
    public func setArtwork(_ candidate: ArtworkCandidate, for id: GameID, in library: LibraryStore) async throws {
        let image = try await http.image(candidate.url)
        try library.setArtwork(image.data, fileExtension: image.fileExtension, slot: candidate.slot, for: id)
    }

    // MARK: Keys

    func credential(_ credential: Credential) -> String {
        credentials.read(credential) ?? ""
    }

    /// Stores trimmed values. An empty value deletes the key.
    func setCredentials(_ values: [Credential: String]) throws {
        defer { reloadProviders() }
        for (credential, value) in values {
            let trimmed = value.trimmingCharacters(in: .whitespacesAndNewlines)
            try credentials.write(credential, trimmed.isEmpty ? nil : trimmed)
        }
    }

    func checkAccess(_ source: MetadataSource) async throws {
        guard let provider = provider(for: source) else { throw MetadataError.sourceUnavailable(source) }
        try await provider.checkAccess()
    }

    // MARK: Internals

    private func reloadProviders() {
        var list = keyless
        if let key = credentials.read(.steamGridDBKey) {
            list.append(SteamGridDBProvider(http: http, key: key))
        }
        if let clientID = credentials.read(.igdbClientID), let secret = credentials.read(.igdbClientSecret) {
            list.append(IGDBProvider(http: http, clientID: clientID, clientSecret: secret))
        }
        providers = list
    }

    private func provider(for source: MetadataSource) -> (any MetadataProvider)? {
        providers.first { $0.source == source }
    }

    /// The refs whose sources can fill the About section and are set up.
    private func aboutRefs(_ refs: [ExternalRef]) -> [ExternalRef] {
        refs.filter { Self.aboutPriority.contains($0.source) && provider(for: $0.source) != nil }
    }

    /// Details from each ref's source, keyed by source. Sources that are not set up or fail are left out.
    private func details(_ refs: [ExternalRef]) async -> [MetadataSource: GameMetadata] {
        await withTaskGroup(of: (MetadataSource, GameMetadata?).self) { group in
            for ref in refs {
                guard let provider = provider(for: ref.source) else { continue }
                group.addTask { (ref.source, await Self.attempt(ref.source, "details") { try await provider.details(ref.id) }) }
            }
            var bySource: [MetadataSource: GameMetadata] = [:]
            for await (source, metadata) in group { bySource[source] = metadata }
            return bySource
        }
    }

    /// Takes each About field from the first source in `aboutPriority` that has it. `details` holds the answers from
    /// the sources in `asked`. When a source was asked and did not answer before one with screenshots, the screenshots
    /// stay unknown so `fillAbout` tries again later.
    private static func preferringAbout(_ metadata: GameMetadata, details: [MetadataSource: GameMetadata],
                                        asked: Set<MetadataSource>) -> GameMetadata {
        let ordered = aboutPriority.filter(asked.contains)
        var result = metadata
        if let summary = ordered.lazy.compactMap({ details[$0]?.summary }).first(where: { !$0.isEmpty }) { result.summary = summary }
        if let genres = ordered.lazy.compactMap({ details[$0]?.genres }).first(where: { !$0.isEmpty }) { result.genres = genres }
        result.videos = asked.contains(.steam) ? details[.steam]?.videos : []
        result.screenshots = []
        for source in ordered {
            guard let answer = details[source] else {
                result.screenshots = nil
                break
            }
            if let screenshots = answer.screenshots, !screenshots.isEmpty {
                result.screenshots = screenshots
                break
            }
        }
        return result
    }

    /// `known` plus a ref for every other active source: translated from a known ref where the source supports it,
    /// otherwise its confident title match.
    private func resolveRefs(title: String, known: [ExternalRef]) async -> [ExternalRef] {
        let missing = providers.filter { provider in !known.contains { $0.source == provider.source } }
        let found = await withTaskGroup(of: ExternalRef?.self) { group in
            for provider in missing {
                group.addTask {
                    for ref in known {
                        if let translated = await Self.attempt(provider.source, "lookup", { try await provider.lookup(ref) }) ?? nil {
                            return translated
                        }
                    }
                    let hits = await Self.attempt(provider.source, "search") { try await provider.search(title) } ?? []
                    return TitleMatch.confidentMatch(in: hits, for: title)?.ref
                }
            }
            var refs: [ExternalRef] = []
            for await case let ref? in group { refs.append(ref) }
            return refs
        }
        return known + found
    }

    /// Every candidate for `slot` from sources that know the game, best source first.
    private func candidates(_ slot: ArtworkSlot, refs: [ExternalRef]) async -> [ArtworkCandidate] {
        let jobs: [(Int, any MetadataProvider, String)] = (Self.artworkPriority[slot] ?? []).enumerated().compactMap { rank, source in
            provider(for: source).flatMap { provider in refs.first { $0.source == source }.map { (rank, provider, $0.id) } }
        }
        let results = await withTaskGroup(of: (Int, [ArtworkCandidate]).self) { group in
            for (rank, provider, id) in jobs {
                group.addTask { (rank, await Self.attempt(provider.source, "artwork") { try await provider.artwork(id, slot: slot) } ?? []) }
            }
            var ranked: [(Int, [ArtworkCandidate])] = []
            for await result in group { ranked.append(result) }
            return ranked
        }
        return results.sorted { $0.0 < $1.0 }.flatMap(\.1)
    }

    /// Drops each candidate that shows the same picture as an earlier one from another source, as when IGDB hosts
    /// Steam's capsule. One source's near-identical images are separate uploads, so they all stay. A candidate whose
    /// thumbnail cannot be fetched or decoded stays too.
    private func distinct(_ candidates: [ArtworkCandidate]) async -> [ArtworkCandidate] {
        guard Set(candidates.map(\.source)).count > 1 else { return candidates }
        let http = http
        let thumbnails = await withTaskGroup(of: (Int, Data?, ImageFingerprint?).self) { group in
            for (index, candidate) in candidates.enumerated() {
                group.addTask {
                    let data = try? await http.image(candidate.thumbnail ?? candidate.url).data
                    return (index, data, data.flatMap { ImageFingerprint($0) })
                }
            }
            var byIndex = [(data: Data?, fingerprint: ImageFingerprint?)](repeating: (nil, nil), count: candidates.count)
            for await (index, data, fingerprint) in group { byIndex[index] = (data, fingerprint) }
            return byIndex
        }
        var kept: [(source: MetadataSource, fingerprint: ImageFingerprint)] = []
        return zip(candidates, thumbnails).compactMap { candidate, thumbnail in
            var candidate = candidate
            candidate.thumbnailData = thumbnail.data
            guard let fingerprint = thumbnail.fingerprint else { return candidate }
            guard !kept.contains(where: { $0.source != candidate.source && $0.fingerprint.matches(fingerprint) }) else { return nil }
            kept.append((candidate.source, fingerprint))
            return candidate
        }
    }

    private func fillArtwork(_ id: GameID, refs: [ExternalRef], replacing: [ArtworkSlot: String],
                             in library: LibraryStore) async -> [ArtworkSlot: String] {
        var filled: [ArtworkSlot: String] = [:]
        for slot in ArtworkSlot.allCases {
            guard let current = library.game(id)?.artwork else { break }
            guard current[slot] == nil || current[slot] == replacing[slot] else { continue }
            filled[slot] = await fill(slot, id, refs: refs, replacing: replacing[slot], in: library)
        }
        return filled
    }

    private func fill(_ slot: ArtworkSlot, _ id: GameID, refs: [ExternalRef], replacing: String? = nil,
                      in library: LibraryStore) async -> String? {
        for candidate in await candidates(slot, refs: refs) {
            do {
                let image = try await http.image(candidate.url)
                // The user may have picked art for this slot while the download ran.
                let current = library.game(id)?.artwork[slot]
                guard current == nil || current == replacing else { return nil }
                try library.setArtwork(image.data, fileExtension: image.fileExtension, slot: slot, for: id)
                return library.game(id)?.artwork[slot]
            } catch {
                log.error("\(candidate.url.absoluteString, privacy: .public) failed: \(error.localizedDescription, privacy: .public)")
            }
        }
        return nil
    }

    nonisolated private static func isOutage(_ error: any Error) -> Bool {
        if let error = error as? URLError { return error.code != .cancelled }
        guard let error = error as? MetadataError else { return false }
        if case let .http(status) = error { return status >= 500 }
        return error == .unreachable
    }

    /// Runs one source request. A failing source is logged and skipped so the others still answer.
    nonisolated private static func attempt<T: Sendable>(_ source: MetadataSource, _ what: String,
                                                         _ body: @Sendable () async throws -> T) async -> T? {
        do {
            return try await body()
        } catch {
            log.error("\(source.displayName, privacy: .public) \(what, privacy: .public) failed: \(error.localizedDescription, privacy: .public)")
            return nil
        }
    }
}
