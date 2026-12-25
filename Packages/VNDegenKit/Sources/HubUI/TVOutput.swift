import Foundation
import Network
import VNCore

nonisolated struct TVReceiver: Equatable, Sendable {
    static let service = "_vndegen-tv._tcp"

    let name: String
    let url: URL

    init?(name: String, address: String?, port: String?) {
        guard let address, IPv4Address(address) != nil, let port = port.flatMap(UInt16.init),
              let url = URL(string: "ws://\(address):\(port)/play") else { return nil }
        self.name = name
        self.url = url
    }
}

@MainActor
@Observable
final class TVOutput {
    private(set) var receiver: TVReceiver?
    private(set) var state = TVState.off
    #if DEBUG
    static let startsAtLaunch = UserDefaults.standard.bool(forKey: "playOnTV")
    #endif
    @ObservationIgnored private var browser: NWBrowser?
    @ObservationIgnored private weak var player: (any TVPlayable)?

    var isPlaying: Bool { state == .playing }

    func look() {
        guard browser == nil else { return }
        let browser = NWBrowser(for: .bonjourWithTXTRecord(type: TVReceiver.service, domain: nil), using: .tcp)
        browser.browseResultsChangedHandler = { [weak self] results, _ in
            let found = results.compactMap { result -> TVReceiver? in
                guard case let .service(name, _, _, _) = result.endpoint, case let .bonjour(record) = result.metadata else { return nil }
                return TVReceiver(name: name, address: record["address"], port: record["port"])
            }.min { $0.name < $1.name }
            MainActor.assumeIsolated {
                guard let self, self.state == .off || found != nil else { return }
                self.receiver = found
            }
        }
        browser.start(queue: .main)
        self.browser = browser
    }

    func play(_ session: any EngineSession) {
        guard let receiver, let player = session.tv else { return }
        self.player = player
        player.onTVState = { [weak self] in self?.state = $0 }
        player.playOnTV(receiver.url)
    }

    func stop() {
        player?.stopPlayingOnTV()
        browser?.cancel()
        browser = nil
    }
}
