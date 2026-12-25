import CryptoKit
import Foundation
import Synchronization
import VNCore

/// Downloads a package to a file, hashing as bytes arrive, and refuses anything but the pinned size and SHA-256.
enum PackageDownload {
    static func fetch(_ package: RuntimePackage, to file: URL, session: URLSession,
                      progress: @escaping @Sendable (RuntimeInstallProgress) -> Void) async throws {
        guard FileManager.default.createFile(atPath: file.path, contents: nil) else {
            throw CocoaError(.fileWriteUnknown, userInfo: [NSFilePathErrorKey: file.path])
        }
        let receiver = Receiver(output: try FileHandle(forWritingTo: file), expectedSize: package.size, progress: progress)
        defer { receiver.close() }
        let digest = try await withTaskCancellationHandler {
            var retries = 0
            var idle = 0
            while true {
                do {
                    return try await receiver.transfer(from: package.download, session: session)
                } catch let interrupted as Interrupted {
                    idle = interrupted.progressed ? 0 : idle + 1
                    retries += 1
                    guard idle < 2, retries <= 20 else { throw interrupted.cause }
                    try await Task.sleep(for: .seconds(1))
                }
            }
        } onCancel: {
            receiver.cancel()
        }
        try Task.checkCancellation()
        progress(.verifying)
        let actual = digest.map { String(format: "%02x", $0) }.joined()
        guard actual == package.sha256.lowercased() else {
            throw RuntimeInstallError.checksumMismatch(expected: package.sha256, actual: actual)
        }
    }

    private struct Interrupted: Error {
        let progressed: Bool
        let cause: any Error
    }

    private struct Restart: Error {
        let status: Int
    }

    private static let retryable: Set<URLError.Code> = [
        .networkConnectionLost, .timedOut, .notConnectedToInternet, .cannotConnectToHost, .cannotFindHost, .dnsLookupFailed,
    ]

    /// Receives one data task's callbacks and hands the result to the waiting install.
    private final class Receiver: NSObject, URLSessionDataDelegate, Sendable {
        private struct State {
            var output: FileHandle?
            var hash = SHA256()
            var received: Int64 = 0
            var reportedPercent = -1
            var validator: String?
            var progressed = false
            var restarted = false
            var cancelled = false
            var task: URLSessionDataTask?
            var failure: (any Error)?
            var continuation: CheckedContinuation<SHA256Digest, any Error>?

            mutating func restart() throws {
                try output?.truncate(atOffset: 0)
                hash = SHA256()
                received = 0
                reportedPercent = 0
                validator = nil
                restarted = true
            }
        }

        private let state: Mutex<State>
        private let expectedSize: Int64
        private let progress: @Sendable (RuntimeInstallProgress) -> Void

        init(output: FileHandle, expectedSize: Int64, progress: @escaping @Sendable (RuntimeInstallProgress) -> Void) {
            state = Mutex(State(output: output))
            self.expectedSize = expectedSize
            self.progress = progress
        }

        func transfer(from url: URL, session: URLSession) async throws -> SHA256Digest {
            let (task, restarted) = try state.withLock { state in
                state.restarted = false
                var request = URLRequest(url: url)
                if state.received > 0 {
                    if let validator = state.validator {
                        request.setValue("bytes=\(state.received)-", forHTTPHeaderField: "Range")
                        request.setValue(validator, forHTTPHeaderField: "If-Range")
                    } else {
                        try state.restart()
                    }
                }
                state.progressed = false
                state.failure = nil
                let task = session.dataTask(with: request)
                task.delegate = self
                state.task = task
                return (task, state.restarted)
            }
            if restarted { progress(.downloading(received: 0, total: expectedSize)) }
            return try await withCheckedThrowingContinuation { continuation in
                // A task cancelled before this point has already run its cancellation handler on a task not yet started.
                let started = state.withLock { state in
                    guard !state.cancelled else { return false }
                    state.continuation = continuation
                    return true
                }
                guard started else { return continuation.resume(throwing: CancellationError()) }
                task.resume()
            }
        }

        func cancel() {
            state.withLock { state in
                state.cancelled = true
                return state.task
            }?.cancel()
        }

        func close() {
            state.withLock { state in
                try? state.output?.close()
                state.output = nil
            }
        }

        func urlSession(_ session: URLSession, dataTask: URLSessionDataTask, didReceive response: URLResponse)
            async -> URLSession.ResponseDisposition {
            let http = response as? HTTPURLResponse
            let status = http?.statusCode ?? 200
            let (disposition, restarted) = state.withLock { state in
                state.restarted = false
                return (respond(to: status, http, &state), state.restarted)
            }
            if restarted { progress(.downloading(received: 0, total: expectedSize)) }
            return disposition
        }

        private func respond(to status: Int, _ http: HTTPURLResponse?, _ state: inout State) -> URLSession.ResponseDisposition {
            do {
                if status == 206 {
                    let etag = http?.value(forHTTPHeaderField: "ETag")
                    let sameFile = etag == nil || state.validator?.hasPrefix("\"") != true || etag == state.validator
                    guard sameFile, let range = Self.contentRange(http?.value(forHTTPHeaderField: "Content-Range")),
                          range == (state.received, expectedSize - 1, expectedSize) else {
                        try state.restart()
                        state.failure = Restart(status: status)
                        return .cancel
                    }
                } else if (200..<300).contains(status) {
                    if state.received > 0 { try state.restart() }
                    state.validator = Self.validator(http)
                } else if status == 416, state.received > 0 {
                    try state.restart()
                    state.failure = Restart(status: status)
                    return .cancel
                } else {
                    state.failure = RuntimeInstallError.httpStatus(status)
                    return .cancel
                }
            } catch {
                state.failure = error
                return .cancel
            }
            return .allow
        }

        func urlSession(_ session: URLSession, dataTask: URLSessionDataTask, didReceive data: Data) {
            enum Next { case wait, report(Int64), stop }
            let next: Next = state.withLock { state in
                guard state.failure == nil, let output = state.output else { return .wait }
                state.received += Int64(data.count)
                guard state.received <= expectedSize else {
                    state.failure = RuntimeInstallError.sizeMismatch(expected: expectedSize, actual: state.received)
                    return .stop
                }
                do {
                    try output.write(contentsOf: data)
                } catch {
                    state.failure = error
                    return .stop
                }
                state.hash.update(data: data)
                state.progressed = true
                let percent = Int(state.received * 100 / max(expectedSize, 1))
                guard percent > state.reportedPercent else { return .wait }
                state.reportedPercent = percent
                return .report(state.received)
            }
            switch next {
            case .wait: break
            case .report(let received): progress(.downloading(received: received, total: expectedSize))
            case .stop: dataTask.cancel()
            }
        }

        func urlSession(_ session: URLSession, task: URLSessionTask, didCompleteWithError error: (any Error)?) {
            state.withLock { state in
                guard let continuation = state.continuation else { return }
                state.continuation = nil
                state.task = nil
                if state.cancelled {
                    continuation.resume(throwing: CancellationError())
                } else if let restart = state.failure as? Restart {
                    continuation.resume(throwing: Interrupted(progressed: false, cause: RuntimeInstallError.httpStatus(restart.status)))
                } else if let failure = state.failure {
                    continuation.resume(throwing: failure)
                } else if let error {
                    // A cancelled transfer that no check here stopped was cancelled by its task.
                    let code = (error as? URLError)?.code
                    if code == .cancelled {
                        continuation.resume(throwing: CancellationError())
                    } else if let code, retryable.contains(code), state.progressed || code != .timedOut {
                        continuation.resume(throwing: Interrupted(progressed: state.progressed, cause: error))
                    } else {
                        continuation.resume(throwing: error)
                    }
                } else if state.received != expectedSize {
                    continuation.resume(throwing: RuntimeInstallError.sizeMismatch(expected: expectedSize, actual: state.received))
                } else {
                    continuation.resume(returning: state.hash.finalize())
                }
            }
        }

        private static func contentRange(_ value: String?) -> (Int64, Int64, Int64)? {
            guard let value, value.hasPrefix("bytes ") else { return nil }
            let parts = value.dropFirst(6).split(separator: "/")
            guard parts.count == 2, let total = Int64(parts[1]) else { return nil }
            let bounds = parts[0].split(separator: "-")
            guard bounds.count == 2, let first = Int64(bounds[0]), let last = Int64(bounds[1]) else { return nil }
            return (first, last, total)
        }

        private static func validator(_ response: HTTPURLResponse?) -> String? {
            if let etag = response?.value(forHTTPHeaderField: "ETag"), etag.hasPrefix("\"") { return etag }
            return response?.value(forHTTPHeaderField: "Last-Modified")
        }
    }
}
