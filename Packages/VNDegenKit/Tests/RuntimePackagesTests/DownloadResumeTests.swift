import CryptoKit
import Foundation
import Synchronization
import TestSupport
import Testing
import VNCore
@testable import RuntimePackages

@Suite struct DownloadResumeTests {
    @Test(arguments: [
        ([0], [nil, nil]),
        ([1000], [nil, "bytes=1000-"]),
        ([150_000], [nil, "bytes=150000-"]),
        ([299_999], [nil, "bytes=299999-"]),
        ([30_000, 150_000, 299_999], [nil, "bytes=30000-", "bytes=150000-", "bytes=299999-"]),
    ] as [([Int], [String?])])
    func resumesFromTheBytesAlreadyWritten(_ drops: [Int], _ ranges: [String?]) async throws {
        let server = RangeServer(drops: drops)
        let result = try await server.fetch()
        #expect(result.file == RangeServer.first)
        #expect(server.log.map(\.range) == ranges)
        #expect(server.log.dropFirst().allSatisfy { $0.range == nil || $0.ifRange == "\"one\"" })
        #expect(server.served == 300_000)
        #expect(result.backwardSteps == 0)
        #expect(result.received.last == 300_000)
    }

    @Test func losesTheFirstBytesThatURLSessionHoldsBack() async throws {
        let server = RangeServer(drops: [1])
        let result = try await server.fetch()
        #expect(result.file == RangeServer.first)
        #expect(server.log.map(\.range) == [nil, nil])
        #expect(server.served == 300_001)
    }

    @Test func restartsWhenTheServerIgnoresTheRange() async throws {
        let server = RangeServer(drops: [150_000], behaviour: .ignoresRange)
        let result = try await server.fetch()
        #expect(result.file == RangeServer.first)
        #expect(server.log.map(\.range) == [nil, "bytes=150000-"])
        #expect(server.log.map(\.status) == [200, 200])
        #expect(server.served == 450_000)
        #expect(result.backwardSteps == 1)
    }

    @Test func restartsAfterRangeNotSatisfiable() async throws {
        let server = RangeServer(drops: [150_000], behaviour: .refusesRange)
        let result = try await server.fetch()
        #expect(result.file == RangeServer.first)
        #expect(server.log.map(\.range) == [nil, "bytes=150000-", nil])
        #expect(server.log.map(\.status) == [200, 416, 200])
        #expect(result.backwardSteps == 1)
    }

    @Test func restartsOnAWrongContentRange() async throws {
        let server = RangeServer(drops: [150_000], behaviour: .wrongContentRange)
        let result = try await server.fetch()
        #expect(result.file == RangeServer.first)
        #expect(server.log.map(\.range) == [nil, "bytes=150000-", nil])
        #expect(server.log.map(\.status) == [200, 206, 200])
        #expect(result.backwardSteps == 1)
    }

    @Test func restartsWhenTheFileChangedBetweenTries() async throws {
        let server = RangeServer(drops: [150_000], changes: true)
        let result = try await server.fetch(expecting: RangeServer.second)
        #expect(result.file == RangeServer.second)
        #expect(server.log.map(\.range) == [nil, "bytes=150000-"])
        #expect(server.log.map(\.status) == [200, 200])
        #expect(result.backwardSteps == 1)
    }

    @Test func restartsWhenAPartialResponseComesFromAChangedFile() async throws {
        let server = RangeServer(drops: [150_000], changes: true, behaviour: .ignoresIfRange)
        let result = try await server.fetch(expecting: RangeServer.second)
        #expect(result.file == RangeServer.second)
        #expect(server.log.map(\.range) == [nil, "bytes=150000-", nil])
        #expect(server.log.map(\.status) == [200, 206, 200])
    }

    @Test func refusesAMixOfTwoFilesThatNoValidatorCaught() async throws {
        let server = RangeServer(drops: [150_000], changes: true, etag: false,
                                 lastModified: "Tue, 01 Sep 2026 06:43:29 GMT", behaviour: .ignoresIfRange, validatorsOnPartial: false)
        let mixed = RangeServer.first.prefix(150_000) + RangeServer.second.dropFirst(150_000)
        await #expect(throws: RuntimeInstallError.checksumMismatch(expected: RangeServer.hash(RangeServer.second), actual: RangeServer.hash(mixed))) {
            try await server.fetch(expecting: RangeServer.second)
        }
        #expect(server.log.map(\.ifRange) == [nil, "Tue, 01 Sep 2026 06:43:29 GMT"])
    }

    @Test func usesLastModifiedWhenTheETagIsWeak() async throws {
        let server = RangeServer(drops: [150_000], etag: false, weakETag: true, lastModified: "Wed, 18 Jun 2025 21:21:04 GMT")
        let result = try await server.fetch()
        #expect(result.file == RangeServer.first)
        #expect(server.log.map(\.ifRange) == [nil, "Wed, 18 Jun 2025 21:21:04 GMT"])
        #expect(server.served == 300_000)
    }

    @Test func startsOverWithoutAValidator() async throws {
        let server = RangeServer(drops: [150_000], etag: false)
        let result = try await server.fetch()
        #expect(result.file == RangeServer.first)
        #expect(server.log.map(\.range) == [nil, nil])
        #expect(server.served == 450_000)
        #expect(result.backwardSteps == 1)
    }

    @Test func doesNotRetryAnHTTPErrorOnResume() async throws {
        let server = RangeServer(drops: [150_000], behaviour: .failsResume(503))
        await #expect(throws: RuntimeInstallError.httpStatus(503)) { try await server.fetch() }
        #expect(server.log.map(\.status) == [200, 503])
    }

    @Test func doesNotRetryATooLongBody() async throws {
        let server = RangeServer(drops: [150_000])
        await #expect(throws: RuntimeInstallError.sizeMismatch(expected: 299_000, actual: 300_000)) {
            try await server.fetch(size: 299_000)
        }
        #expect(server.log.map(\.status) == [200, 206, 200])
    }

    @Test func doesNotRetryAChecksumMismatch() async throws {
        let server = RangeServer(drops: [])
        await #expect(throws: RuntimeInstallError.checksumMismatch(expected: RangeServer.hash(RangeServer.second), actual: RangeServer.hash(RangeServer.first))) {
            try await server.fetch(expecting: RangeServer.second)
        }
        #expect(server.log.count == 1)
    }

    @Test func givesUpWhenATryMakesNoProgress() async throws {
        let server = RangeServer(drops: [150_000, 150_000, 150_000, 150_000])
        let started = ContinuousClock.now
        let error = await #expect(throws: URLError.self) { try await server.fetch() }
        #expect(error?.code == .networkConnectionLost)
        #expect(server.log.map(\.range) == [nil, "bytes=150000-", "bytes=150000-"])
        #expect(ContinuousClock.now - started < .seconds(4))
    }

    @Test func givesUpWhenOffline() async throws {
        let requests = Mutex(0)
        let (session, url) = StubURLProtocol.serve(.init(body: .server { _ in
            requests.withLock { $0 += 1 }
            return .init(status: 0, failure: .notConnectedToInternet)
        }))
        let started = ContinuousClock.now
        let error = await #expect(throws: URLError.self) {
            try await RangeServer.fetch(url: url, session: session, expecting: RangeServer.first, size: 300_000)
        }
        #expect(error?.code == .notConnectedToInternet)
        let elapsed = ContinuousClock.now - started
        #expect(requests.withLock { $0 } == 2)
        #expect(elapsed > .milliseconds(900) && elapsed < .seconds(3))
    }

    @Test func doesNotRetryATimeoutWithNoBytes() async throws {
        let requests = Mutex(0)
        let (session, url) = StubURLProtocol.serve(.init(body: .server { _ in
            requests.withLock { $0 += 1 }
            return .init(status: 0, failure: .timedOut)
        }))
        let error = await #expect(throws: URLError.self) {
            try await RangeServer.fetch(url: url, session: session, expecting: RangeServer.first, size: 300_000)
        }
        #expect(error?.code == .timedOut)
        #expect(requests.withLock { $0 } == 1)
    }

    @Test func cancellingWhileWaitingToRetryStopsAtOnce() async throws {
        let server = RangeServer(drops: [150_000])
        let (dropped, signal) = AsyncStream.makeStream(of: Void.self)
        server.onDrop = { signal.yield() }
        let task = Task { try await server.fetch() }
        for await _ in dropped { break }
        try await Task.sleep(for: .milliseconds(100))
        let cancelled = ContinuousClock.now
        task.cancel()
        let result = await task.result
        #expect(throws: CancellationError.self) { try result.get() }
        #expect(ContinuousClock.now - cancelled < .milliseconds(500))
        try await Task.sleep(for: .seconds(1.5))
        #expect(server.log.count == 1)
    }
}

/// Serves two made-up 300,000-byte files through StubURLProtocol, honouring Range and If-Range unless told otherwise,
/// and drops the connection at each offset in `drops` once.
final class RangeServer: Sendable {
    enum Behaviour: Sendable, Equatable {
        case honest, ignoresRange, refusesRange, wrongContentRange, ignoresIfRange, failsResume(Int)
    }

    struct Request: Sendable {
        let range: String?
        let ifRange: String?
        let status: Int
    }

    struct Result {
        let file: Data
        let received: [Int64]
        var backwardSteps: Int { zip(received, received.dropFirst()).count { $1 < $0 } }
    }

    static let first = Data((0..<300_000).map { UInt8(truncatingIfNeeded: $0 &* 31) })
    static let second = Data((0..<300_000).map { UInt8(truncatingIfNeeded: $0 &* 17 &+ 5) })

    private struct State {
        var drops: [Int]
        var log: [Request] = []
        var served = 0
        var onDrop: (@Sendable () -> Void)?
    }

    private let state: Mutex<State>
    private let changes: Bool
    private let etag: Bool
    private let weakETag: Bool
    private let lastModified: String?
    private let behaviour: Behaviour
    private let validatorsOnPartial: Bool

    init(drops: [Int], changes: Bool = false, etag: Bool = true, weakETag: Bool = false, lastModified: String? = nil,
         behaviour: Behaviour = .honest, validatorsOnPartial: Bool = true) {
        state = Mutex(State(drops: drops))
        self.changes = changes
        self.etag = etag
        self.weakETag = weakETag
        self.lastModified = lastModified
        self.behaviour = behaviour
        self.validatorsOnPartial = validatorsOnPartial
    }

    var log: [Request] { state.withLock { $0.log } }
    var served: Int { state.withLock { $0.served } }
    var onDrop: (@Sendable () -> Void)? {
        get { state.withLock { $0.onDrop } }
        set { state.withLock { $0.onDrop = newValue } }
    }

    func fetch(expecting expected: Data = RangeServer.first, size: Int64 = 300_000) async throws -> Result {
        let (session, url) = StubURLProtocol.serve(.init(body: .server { [self] in respond(to: $0) }))
        return try await Self.fetch(url: url, session: session, expecting: expected, size: size)
    }

    static func fetch(url: URL, session: URLSession, expecting expected: Data, size: Int64) async throws -> Result {
        let file = TestFolders.root.appending(path: "download-resume-\(UUID().uuidString)")
        defer { try? FileManager.default.removeItem(at: file) }
        let package = RuntimePackage(id: "TestRuntime", name: "Test Runtime", download: url, sha256: hash(expected), size: size,
                                     installer: .innoSetup(path: nil), licensePage: URL(string: "https://example.invalid/license")!)
        let received = Mutex<[Int64]>([])
        try await PackageDownload.fetch(package, to: file, session: session) { progress in
            if case .downloading(let bytes, _) = progress { received.withLock { $0.append(bytes) } }
        }
        return Result(file: try Data(contentsOf: file), received: received.withLock { $0 })
    }

    static func hash(_ data: Data) -> String {
        SHA256.hash(data: data).map { String(format: "%02x", $0) }.joined()
    }

    private func respond(to request: URLRequest) -> StubURLProtocol.Reply {
        let range = request.value(forHTTPHeaderField: "Range")
        let ifRange = request.value(forHTTPHeaderField: "If-Range")
        return state.withLock { state in
            let changed = changes && !state.log.isEmpty
            let body = changed ? Self.second : Self.first
            let tag = etag ? (changed ? "\"two\"" : "\"one\"") : weakETag ? "W/\"weak\"" : nil
            var headers: [String: String] = [:]
            if let tag { headers["ETag"] = tag }
            if let lastModified { headers["Last-Modified"] = lastModified }
            var status = 200
            var start = 0
            if let range, behaviour != .ignoresRange {
                let from = Int(range.dropFirst("bytes=".count).dropLast())!
                let sameFile = ifRange == nil || (ifRange == tag && !changed) || (ifRange == lastModified && !changed)
                if case .failsResume(let code) = behaviour {
                    status = code
                } else if behaviour == .refusesRange || from >= body.count {
                    status = 416
                    headers["Content-Range"] = "bytes */\(body.count)"
                } else if sameFile || behaviour == .ignoresIfRange {
                    status = 206
                    start = from
                    let first = behaviour == .wrongContentRange ? from + 1 : from
                    headers["Content-Range"] = "bytes \(first)-\(body.count - 1)/\(body.count)"
                }
            }
            if status == 206, !validatorsOnPartial {
                headers["ETag"] = nil
                headers["Last-Modified"] = nil
            }
            state.log.append(Request(range: range, ifRange: ifRange, status: status))
            guard status == 200 || status == 206 else { return .init(status: status, headers: headers) }
            headers["Content-Length"] = String(body.count - start)
            var end = body.count
            var failure: URLError.Code?
            if let drop = state.drops.first, drop >= start {
                state.drops.removeFirst()
                end = drop
                failure = .networkConnectionLost
                if let onDrop = state.onDrop { DispatchQueue.global().asyncAfter(deadline: .now() + 0.05) { onDrop() } }
            }
            state.served += end - start
            return .init(status: status, headers: headers, body: body.subdata(in: start..<end), failure: failure)
        }
    }
}
