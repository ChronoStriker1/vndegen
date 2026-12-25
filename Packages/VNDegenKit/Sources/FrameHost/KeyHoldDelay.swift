public final class KeyHoldDelay<Key: Hashable & Sendable> {
    public let shortestPress: Duration
    private var pressedAt: [Key: ContinuousClock.Instant] = [:]
    private var heldReleases: [Key: Task<Void, Never>] = [:]

    public init(shortestPress: Duration = .milliseconds(50)) {
        self.shortestPress = shortestPress
    }

    public func deliver(_ key: Key, down: Bool, send: @escaping () -> Void) {
        if down {
            if let release = heldReleases.removeValue(forKey: key) { return release.cancel() }
            pressedAt[key] = .now
            return send()
        }
        let wait = pressedAt[key].map { $0 + shortestPress - .now } ?? .zero
        guard wait > .zero else {
            pressedAt[key] = nil
            return send()
        }
        heldReleases[key] = Task { [weak self] in
            try? await Task.sleep(for: wait)
            guard !Task.isCancelled, let self else { return }
            heldReleases[key] = nil
            pressedAt[key] = nil
            send()
        }
    }

    public func cancelAll() {
        heldReleases.values.forEach { $0.cancel() }
        heldReleases = [:]
    }
}
