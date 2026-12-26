import ControllerUI
import Foundation
import Network
import Rclone
import Security
import VNCore

nonisolated struct AirPlayDevice: Identifiable, Equatable, Sendable {
    let id: String
    let name: String
    let endpoint: NWEndpoint
    let txt: [String: String]

    init?(name: String, endpoint: NWEndpoint, txt: [String: String]) {
        let low = txt["features"]?.split(separator: ",").first?.drop { $0 == " " } ?? ""
        guard low.hasPrefix("0x"), let features = UInt64(low.dropFirst(2), radix: 16), features & 1 << 7 != 0 else { return nil }
        id = txt["deviceid"] ?? name
        self.name = name
        self.endpoint = endpoint
        self.txt = txt
    }

    func address() async -> (host: String, port: Int)? {
        if let found = await address(.v4) { return found }
        return await address(.any)
    }

    private func address(_ version: NWProtocolIP.Options.Version) async -> (host: String, port: Int)? {
        let parameters = NWParameters.tcp
        (parameters.defaultProtocolStack.internetProtocol as? NWProtocolIP.Options)?.version = version
        let connection = NWConnection(to: endpoint, using: parameters)
        let (states, updates) = AsyncStream.makeStream(of: NWConnection.State.self)
        connection.stateUpdateHandler = { updates.yield($0) }
        connection.start(queue: .global())
        defer { connection.cancel() }
        let timeout = Task {
            try await Task.sleep(for: .seconds(4))
            updates.finish()
        }
        defer { timeout.cancel() }
        for await state in states {
            switch state {
            case .ready:
                guard case let .hostPort(host, port) = connection.currentPath?.remoteEndpoint else { return nil }
                var text = "\(host)"
                if case .ipv4 = host { text = String(text.prefix { $0 != "%" }) }
                return (text, Int(port.rawValue))
            case .failed, .cancelled: return nil
            default: continue
            }
        }
        return nil
    }
}

@MainActor
@Observable
final class AirPlayOutput {
    enum State: Equatable { case off, connecting, code, password, playing }

    private(set) var devices: [AirPlayDevice] = []
    private(set) var device: AirPlayDevice?
    private(set) var state = State.off
    private(set) var failure: String?
    static let steadyRow = "steady"
    var isSteady = UserDefaults.standard.bool(forKey: "airPlaySteady") {
        didSet { UserDefaults.standard.set(isSteady, forKey: "airPlaySteady") }
    }
    @ObservationIgnored private var browser: NWBrowser?
    @ObservationIgnored private var sender: AirPlaySender?
    @ObservationIgnored private weak var player: (any TVPlayable)?

    var isPlaying: Bool { state == .playing }

    func look() {
        failure = nil
        guard browser == nil else { return }
        let browser = NWBrowser(for: .bonjourWithTXTRecord(type: "_airplay._tcp", domain: nil), using: .tcp)
        browser.browseResultsChangedHandler = { [weak self] results, _ in
            var found: [String: AirPlayDevice] = [:]
            for result in results {
                guard case let .service(name, _, _, _) = result.endpoint, case let .bonjour(record) = result.metadata,
                      name != Self.ownName,
                      let device = AirPlayDevice(name: name, endpoint: result.endpoint, txt: record.dictionary) else { continue }
                found[device.id] = device
            }
            let devices = found.values.sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
            MainActor.assumeIsolated { self?.devices = devices }
        }
        browser.start(queue: .main)
        self.browser = browser
    }

    func play(_ session: any EngineSession, on device: AirPlayDevice) {
        guard let player = session.tv else { return }
        stop()
        let sender = AirPlaySender()
        self.sender = sender
        self.player = player
        self.device = device
        failure = nil
        state = .connecting
        Task {
            guard let (host, port) = await device.address() else {
                return finish(sender, "\(device.name) didn't answer.")
            }
            let pairing = AirPlayPairing.read(device.id)
            await follow(sender, sender.connect(to: device.name, host: host, port: port, txt: device.txt, pairing: pairing, lead: lead))
        }
    }

    func enter(_ code: String) {
        guard let sender, state == .code || state == .password else { return }
        state = .connecting
        Task { await follow(sender, sender.enter(code)) }
    }

    func stop() {
        guard let sender else { return }
        finish(sender, nil)
    }

    func close() {
        stop()
        browser?.cancel()
        browser = nil
    }

    private func follow(_ sender: AirPlaySender, _ reply: AirPlaySender.Reply) async {
        guard sender === self.sender, let device, let player else { return sender.stop() }
        switch reply {
        case .code: state = .code
        case .password: state = .password
        case let .ready(url, pairing):
            if let pairing { AirPlayPairing.save(pairing, for: device.id) }
            player.onTVState = { [weak self] in self?.report($0, from: sender) }
            player.playOnTV(url)
            await follow(sender, sender.waitUntilEnded())
        case let .ended(message): finish(sender, message.map { "\(device.name) ended AirPlay. \($0)" } ?? "\(device.name) ended AirPlay.")
        case let .failed(message): finish(sender, "Couldn't play on \(device.name). \(message)")
        }
    }

    private func report(_ report: TVState, from sender: AirPlaySender) {
        guard sender === self.sender else { return }
        switch report {
        case .playing: state = .playing
        case .off: finish(sender, "The game's picture stopped.")
        case .connecting: break
        }
    }

    private func finish(_ sender: AirPlaySender, _ message: String?) {
        sender.stop()
        guard sender === self.sender else { return }
        self.sender = nil
        player?.onTVState = nil
        player?.stopPlayingOnTV()
        player = nil
        device = nil
        failure = message
        state = .off
    }

    nonisolated private static var ownName: String? {
        #if os(macOS)
        Host.current().localizedName
        #else
        nil
        #endif
    }

    private var lead: Int {
        #if DEBUG
        let lead = UserDefaults.standard.integer(forKey: "airPlayLead")
        if lead > 0 { return lead }
        #endif
        return isSteady ? 120 : 50
    }
}

private enum AirPlayPairing {
    private static func query(_ device: String) -> [CFString: Any] {
        [kSecClass: kSecClassGenericPassword, kSecAttrService: KeychainService.named("com.chronostriker1.vndegen.airplay"), kSecAttrAccount: device]
    }

    static func read(_ device: String) -> Data? {
        var result: CFTypeRef?
        let lookup = query(device).merging([kSecReturnData: true, kSecMatchLimit: kSecMatchLimitOne]) { $1 }
        guard SecItemCopyMatching(lookup as CFDictionary, &result) == errSecSuccess else { return nil }
        return result as? Data
    }

    static func save(_ pairing: Data, for device: String) {
        SecItemDelete(query(device) as CFDictionary)
        let item = query(device).merging([kSecValueData: pairing, kSecAttrAccessible: kSecAttrAccessibleWhenUnlockedThisDeviceOnly]) { $1 }
        SecItemAdd(item as CFDictionary, nil)
    }
}
