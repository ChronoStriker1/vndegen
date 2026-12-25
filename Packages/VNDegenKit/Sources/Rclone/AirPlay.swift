import VNGo
import Foundation
import OSLog
import Synchronization

private let airPlayLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "airplay")

public final class AirPlaySender: Sendable {
    public enum Reply: Equatable, Sendable {
        case ready(URL, pairing: Data?)
        case code
        case password
        case ended(String?)
        case failed(String)

        init(json: Data) {
            guard let reply = try? JSONSerialization.jsonObject(with: json) as? [String: Any] else {
                self = .failed("")
                return
            }
            let message = reply["error"] as? String
            if let detail = reply["detail"] as? String { airPlayLog.error("\(detail, privacy: .public)") }
            switch reply["state"] as? String {
            case "ready":
                guard let url = (reply["url"] as? String).flatMap(URL.init(string:)) else { fallthrough }
                self = .ready(url, pairing: reply["pairing"].flatMap { try? JSONSerialization.data(withJSONObject: $0) })
            case "failed": self = .failed(message ?? "")
            case "code": self = .code
            case "password": self = .password
            default: self = .ended(message)
            }
        }
    }

    private static let nextID = Mutex(Int64(0))
    private let id = AirPlaySender.nextID.withLock { $0 += 1; return $0 }

    public init() {}

    public func connect(to name: String, host: String, port: Int, txt: [String: String], pairing: Data?, lead: Int) async -> Reply {
        var request: [String: Any] = ["action": "connect", "name": name, "host": host, "port": port, "txt": txt, "lead": lead]
        request["saved"] = pairing.flatMap { try? JSONSerialization.jsonObject(with: $0) }
        return await step(request)
    }

    public func enter(_ code: String) async -> Reply { await step(["action": "code", "code": code]) }

    public func waitUntilEnded() async -> Reply { await step(["action": "wait"]) }

    public func stop() { VNDAirPlayStop(id) }

    private func step(_ request: [String: Any]) async -> Reply {
        guard let data = try? JSONSerialization.data(withJSONObject: request) else { return .failed("") }
        let input = String(decoding: data, as: UTF8.self)
        return await withCheckedContinuation { continuation in
            Thread.detachNewThread { [id] in
                let output = VNDAirPlay(id, input)!
                defer { VNDRcloneFree(output) }
                continuation.resume(returning: Reply(json: Data(bytes: output, count: strlen(output))))
            }
        }
    }
}
