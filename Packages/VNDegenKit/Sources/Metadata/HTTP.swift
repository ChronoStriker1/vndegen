import Foundation
import Synchronization

/// Network access shared by every source.
/// API responses are memoized in memory for half an hour so browsing candidates does not refetch them.
/// Image downloads skip the memo and go through the session's disk URLCache instead.
struct HTTP: Sendable {
    typealias Send = @Sendable (URLRequest) async throws -> (Data, URLResponse)

    struct Response: Sendable {
        var status: Int
        var data: Data
        var mimeType: String?
        var isSuccess: Bool { (200..<300).contains(status) }
    }

    @TaskLocal static var background = false

    private let send: Send
    private let memo = ResponseMemo()
    private let health: HostHealth
    private var pacer: Pacer?

    init(send: @escaping Send, health: HostHealth = HostHealth()) {
        self.send = send
        self.health = health
    }

    static func live() -> HTTP {
        let config = URLSessionConfiguration.default
        let caches = FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0]
        config.urlCache = URLCache(memoryCapacity: 32 << 20, diskCapacity: 256 << 20,
                                   directory: caches.appendingPathComponent("VNDegenMetadata", isDirectory: true))
        config.timeoutIntervalForRequest = 20
        let session = URLSession(configuration: config)
        return HTTP { try await session.data(for: $0) }
    }

    /// A client that waits for `pacer` before each request that misses the memo.
    func paced(by pacer: Pacer) -> HTTP {
        var paced = HTTP(send: send, health: health)
        paced.pacer = pacer
        return paced
    }

    func response(_ request: URLRequest, memoize: Bool = true) async throws -> Response {
        let key = memoize ? ResponseMemo.key(request) : nil
        if let key, let hit = await memo.lookup(key) { return hit }
        let response = try await fetch(request)
        if let key, response.isSuccess || response.status == 404 { await memo.store(response, for: key) }
        return response
    }

    private func fetch(_ request: URLRequest) async throws -> Response {
        let host = request.url?.host ?? ""
        let background = Self.background
        let start = ContinuousClock.now
        while true {
            let probe = background ? try await health.admit(host) : false
            var sent = ContinuousClock.now
            let outcome: Result<Response, any Error>
            do {
                try await pacer?.wait()
                sent = .now
                let (data, raw) = try await send(request)
                guard let http = raw as? HTTPURLResponse else { throw MetadataError.unexpectedResponse }
                outcome = .success(Response(status: http.statusCode, data: data, mimeType: http.mimeType))
            } catch {
                outcome = .failure(error)
            }
            let down = health.record(host, outcome, after: sent.duration(to: .now), probe: probe)
            guard down, background, start.duration(to: .now) < health.patience else { return try outcome.get() }
        }
    }

    func data(_ request: URLRequest, memoize: Bool = true) async throws -> Data {
        let response = try await response(request, memoize: memoize)
        guard response.isSuccess else { throw MetadataError.http(response.status) }
        return response.data
    }

    func decode<T: Decodable>(_ type: T.Type, _ request: URLRequest, memoize: Bool = true) async throws -> T {
        try await JSONDecoder().decode(T.self, from: data(request, memoize: memoize))
    }

    /// HEAD check, for CDNs that only have some images for some games.
    func exists(_ url: URL) async -> Bool {
        var request = URLRequest(url: url)
        request.httpMethod = "HEAD"
        return (try? await response(request).isSuccess) ?? false
    }

    /// Downloads an image and returns its bytes and a file extension for storing it.
    func image(_ url: URL) async throws -> (data: Data, fileExtension: String) {
        let response = try await response(URLRequest(url: url), memoize: false)
        guard response.isSuccess else { throw MetadataError.http(response.status) }
        guard let mime = response.mimeType, mime.hasPrefix("image/") else { throw MetadataError.unexpectedResponse }
        let ext = switch mime {
        case "image/jpeg": "jpg"
        case "image/png": "png"
        case "image/webp": "webp"
        default: url.pathExtension.isEmpty ? String(mime.dropFirst("image/".count)) : url.pathExtension
        }
        return (response.data, ext)
    }
}

extension URLRequest {
    static func post(_ url: URL, body: Data, contentType: String, headers: [String: String] = [:]) -> URLRequest {
        var request = URLRequest(url: url)
        request.httpMethod = "POST"
        request.httpBody = body
        request.setValue(contentType, forHTTPHeaderField: "Content-Type")
        for (name, value) in headers { request.setValue(value, forHTTPHeaderField: name) }
        return request
    }

    static func get(_ url: URL, headers: [String: String] = [:]) -> URLRequest {
        var request = URLRequest(url: url)
        for (name, value) in headers { request.setValue(value, forHTTPHeaderField: name) }
        return request
    }
}

actor ResponseMemo {
    private static let lifetime: TimeInterval = 30 * 60
    static let capacity = 256
    private var entries: [String: (response: HTTP.Response, expires: Date)] = [:]

    static func key(_ request: URLRequest) -> String {
        let body = request.httpBody.map { String(decoding: $0, as: UTF8.self) } ?? ""
        let auth = request.value(forHTTPHeaderField: "Authorization") ?? ""
        return "\(request.httpMethod ?? "GET") \(request.url?.absoluteString ?? "") \(auth) \(body)"
    }

    func lookup(_ key: String) -> HTTP.Response? {
        guard let entry = entries[key], entry.expires > .now else { return nil }
        return entry.response
    }

    var count: Int { entries.count }

    func store(_ response: HTTP.Response, for key: String) {
        let now = Date.now
        if entries[key] == nil, entries.count >= Self.capacity {
            entries = entries.filter { $0.value.expires > now }
            if entries.count >= Self.capacity, let soonest = entries.min(by: { $0.value.expires < $1.value.expires })?.key {
                entries[soonest] = nil
            }
        }
        entries[key] = (response, now.addingTimeInterval(Self.lifetime))
    }
}

final class HostHealth: Sendable {
    private struct Down {
        var since: ContinuousClock.Instant
        var retryAt: ContinuousClock.Instant
        var failures = 1
        var probing = false
    }

    private enum Access { case open, probe, wait, skip }
    private enum Outcome { case answered, cancelled, failedFast, failedSlowly }

    let slow: Duration
    let retry: Duration
    let patience: Duration
    private let hosts = Mutex<[String: Down]>([:])

    init(slow: Duration = .seconds(5), retry: Duration = .seconds(10), patience: Duration = .seconds(300)) {
        self.slow = slow
        self.retry = retry
        self.patience = patience
    }

    func admit(_ host: String) async throws -> Bool {
        while true {
            switch access(host) {
            case .open: return false
            case .probe: return true
            case .skip: throw MetadataError.unreachable
            case .wait: try await Task.sleep(for: min(retry, .seconds(1)))
            }
        }
    }

    private func access(_ host: String) -> Access {
        let now = ContinuousClock.now
        return hosts.withLock { hosts in
            guard var down = hosts[host] else { return .open }
            if !down.probing, down.retryAt <= now {
                down.probing = true
                hosts[host] = down
                return .probe
            }
            return down.since.duration(to: now) >= patience ? .skip : .wait
        }
    }

    func record(_ host: String, _ outcome: Result<HTTP.Response, any Error>, after elapsed: Duration, probe: Bool) -> Bool {
        let result: Outcome = switch outcome {
        case let .success(response): response.status >= 500 && elapsed >= slow ? .failedSlowly : .answered
        case let .failure(error) where error is CancellationError || (error as? URLError)?.code == .cancelled: .cancelled
        case let .failure(error): (error as? URLError)?.code == .timedOut || elapsed >= slow ? .failedSlowly : .failedFast
        }
        let now = ContinuousClock.now
        return hosts.withLock { hosts in
            switch (result, hosts[host]) {
            case (.answered, nil), (.failedFast, nil):
                return false
            case (.answered, _?):
                hosts[host] = nil
                hosts = hosts.mapValues { down in
                    var due = down
                    due.retryAt = min(down.retryAt, now)
                    return due
                }
                return false
            case (.cancelled, _):
                if probe { hosts[host]?.probing = false }
                return false
            case (.failedSlowly, nil):
                hosts[host] = Down(since: now, retryAt: now + retry)
                return true
            case (.failedSlowly, var down?), (.failedFast, var down?):
                if probe {
                    down.failures += 1
                    down.retryAt = now + min(retry * (1 << min(down.failures - 1, 3)), retry * 6)
                    down.probing = false
                    hosts[host] = down
                }
                return true
            }
        }
    }
}

/// Spaces requests to one API at least `interval` apart.
actor Pacer {
    private let interval: Duration
    private var next = ContinuousClock.now

    init(interval: Duration) { self.interval = interval }

    func wait() async throws {
        let slot = max(next, ContinuousClock.now)
        next = slot + interval
        try await Task.sleep(until: slot, clock: .continuous)
    }
}
