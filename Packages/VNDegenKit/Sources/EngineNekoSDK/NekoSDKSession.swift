import CNekoSDK
import FrameHost
import Foundation
import OSLog
import QuartzCore
import VNCore
#if canImport(UIKit)
import UIKit
#else
import AppKit
#endif

nonisolated let nekoSDKLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "nekosdk")

/// A NekoSDK game running on VNDegen's runtime in this process. The runtime steps once per display refresh on the main
/// thread and draws into a CPU frame that `FrameView` shows; its sound plays through `PCMAudioOutput`. The game ending
/// itself ends the session through `onExit`.
final class NekoSDKSession: EngineSession {
    var failedToStart: Bool { driver.failedToStart }
    var startFailureReason: String? { driver.startFailureReason }
    let view: PlatformView
    private let driver: FrameDriver
    private var frameView: FrameView { driver.view }
    private var engine: OpaquePointer? { driver.engine }
    private let launch: GameLaunch
    private let root: URL
    private var scrolledNotches = 0.0
    private var scrolledPoints = 0.0
    private var hostKeysDown: Set<Int> = []

    init(_ launch: GameLaunch, root: URL) {
        self.launch = launch
        self.root = root
        let id = launch.game.id.rawValue
        driver = FrameDriver(pacingTag: "NEKOFRAMES", setPaused: { vnneko_set_paused($0, $1) }, close: { engine in
            if let problem = vnneko_problem(engine) {
                nekoSDKLog.error("\(id, privacy: .public) stopped: \(String(cString: problem), privacy: .public)")
            }
            vnneko_stop(engine)
        }, onExit: launch.onExit)
        view = driver.view
        frameView.onReady = { [weak self] in self?.start() }
        frameView.onPointer = { [weak self] event in self?.pointer(event, at: event.location) }
        frameView.onScroll = { [weak self] notches in
            guard let self, let engine else { return }
            // A trackpad reports fractions of a notch, which add up over a slow scroll.
            scrolledNotches += notches
            let whole = Int(scrolledNotches)
            guard whole != 0 else { return }
            scrolledNotches -= Double(whole)
            vnneko_mouse_wheel(engine, Int32(whole))
        }
        frameView.onKey = { [weak self] usage, pressed, _ in
            guard let self, Self.acceptHostKey(usage, pressed: pressed, held: &self.hostKeysDown) else { return }
            self.hostKey(usage, pressed)
        }
        // Config's "stop the game when inactive" pauses it while VNDegen isn't the active app.
        #if canImport(UIKit)
        let resign = UIApplication.willResignActiveNotification, become = UIApplication.didBecomeActiveNotification
        #else
        let resign = NSApplication.didResignActiveNotification, become = NSApplication.didBecomeActiveNotification
        #endif
        activityObservers = [
            NotificationCenter.default.addObserver(forName: resign, object: nil, queue: .main) { [weak self] _ in
                MainActor.assumeIsolated { self?.setInactive(true) }
            },
            NotificationCenter.default.addObserver(forName: become, object: nil, queue: .main) { [weak self] _ in
                MainActor.assumeIsolated { self?.setInactive(false) }
            },
        ]
        driver.holdsRuntime = { [weak self] engine in self?.inactive == true && vnneko_pauses_when_inactive(engine) }
        driver.willFinish = { [weak self] in self?.stopObservingActivity() }
    }

    private var activityObservers: [NSObjectProtocol] = []
    private var inactive = false

    /// Pauses the runtime while the app is inactive, when Config asks for it. The hub's own pause, `paused`, wins.
    private func setInactive(_ inactive: Bool) {
        self.inactive = inactive
        if inactive {
            for usage in hostKeysDown { hostKey(usage, false) }
            hostKeysDown = []
        }
        driver.holdChanged()
    }

    private func stopObservingActivity() {
        activityObservers.forEach(NotificationCenter.default.removeObserver)
        activityObservers = []
    }

    private func start() {
        guard driver.canStart else { return }
        let logURL = launch.dataDirectory.appendingPathComponent("logs/nekosdk.txt")
        try? FileManager.default.createDirectory(at: logURL.deletingLastPathComponent(), withIntermediateDirectories: true)
        try? Data().write(to: logURL)
        // The movie decoder is vnffmovie in the KiriKiri framework the app embeds. Without it the game runs with its
        // movies left out.
        let movies = vnneko_find_movies()
        if movies == nil {
            let missing = vnneko_start_error().map { String(cString: $0) } ?? "unknown"
            nekoSDKLog.notice("movies left out: the KiriKiri framework's decoder isn't loaded (\(missing, privacy: .public))")
        }
        // The Windows font pack is already set up app-wide (FontPack), so the runtime is given no folder of its own.
        let started: OpaquePointer? = root.path.withCString { rootPath in
            logURL.path.withCString { logPath in
                launch.dataDirectory.path.withCString { dataPath in
                    var settings = VNNekoLaunch(gameRoot: rootPath, dataDir: dataPath, logPath: logPath, fontDir: nil, movies: movies)
                    return vnneko_start(&settings)
                }
            }
        }
        guard let started else {
            let reason = vnneko_start_error().map { String(cString: $0) }
            nekoSDKLog.error("\(self.launch.game.id.rawValue, privacy: .public) did not start: \(reason ?? "unknown", privacy: .public)")
            driver.failToStart(reason)
            return
        }
        nekoSDKLog.info("started \(self.launch.game.id.rawValue, privacy: .public)")
        driver.run(started, audio: { vnneko_audio_render($0, $1, $2) }) { [weak self] engine, ms, link in
            self?.step(engine, ms, link)
        }
        if driver.paused { setPaused(true) }
    }

    private func step(_ engine: OpaquePointer, _ ms: Int, _ link: CADisplayLink) {
        #if DEBUG
        let began = CACurrentMediaTime()
        #endif
        syncWindow(engine)
        if !vnneko_step(engine, Int32(min(max(ms, 0), 100))) {
            driver.finish(byGame: true)
            return
        }
        askForCommentIfWanted(engine)
        showTitleRequestIfWanted(engine)
        var w: Int32 = 0, h: Int32 = 0
        var changed = false
        if let pixels = vnneko_frame(engine, &w, &h, &changed), changed {
            frameView.present(pixels, width: Int(w), height: Int(h))
        }
        #if DEBUG
        driver.pacing?.note(link, presented: changed, began: began, progress: "text=\(vnneko_debug_text_count(engine))")
        #endif
    }

    private var askingForComment = false
    private var showingTitleRequest = false

    /// Version info, the manual or a web page, asked for by the title.
    private func showTitleRequestIfWanted(_ engine: OpaquePointer) {
        guard !showingTitleRequest else { return }
        var kind = [CChar](repeating: 0, count: 16), payload = [CChar](repeating: 0, count: 2048)
        guard vnneko_take_host_request(engine, &kind, kind.count, &payload, payload.count) else { return }
        showingTitleRequest = true
        let text = { (chars: [CChar]) in chars.withUnsafeBufferPointer { String(cString: $0.baseAddress!) } }
        let shown = (text(kind), text(payload))
        // On the next turn of the main queue, outside the frame's step.
        DispatchQueue.main.async { [weak self] in
            guard let self else { return }
            TitleRequests.show(kind: shown.0, payload: shown.1, over: view) { [weak self] in
            guard let self else { return }
            showingTitleRequest = false
            frameView.takeFocus()
            }
        }
    }

    /// A click on a save card's comment: a text field, whose text goes into that save.
    private func askForCommentIfWanted(_ engine: OpaquePointer) {
        guard !askingForComment else { return }
        var current = [CChar](repeating: 0, count: 256)
        let slot = vnneko_take_comment_request(engine, &current, current.count)
        guard slot > 0 else { return }
        askingForComment = true
        let comment = current.withUnsafeBufferPointer { String(cString: $0.baseAddress!) }
        askForText(title: "Save Comment", message: "Up to 36 letters or 18 Japanese characters, as the PC game takes.",
                   current: comment, over: view) { [weak self] text in
            guard let self else { return }
            askingForComment = false
            if let text, let engine = self.engine { vnneko_set_comment(engine, slot, text) }
            frameView.takeFocus()
        }
    }

    private func pointer(_ event: PointerEvent, at location: CGPoint) {
        guard let engine else { return }
        vnneko_mouse_move(engine, Float(location.x), Float(location.y))
        let button: Int32 = event.button == .primary ? 0 : 1
        switch event.phase {
        case .began: vnneko_mouse_button(engine, button, true)
        case .ended, .cancelled: vnneko_mouse_button(engine, button, false)
        case .moved: break
        }
    }

    // MARK: EngineSession

    func send(_ event: ControllerEvent) {
        guard let engine else { return }
        switch event {
        case let .button(button, pressed):
            control(button, pressed)
        case let .gamepad(input, pressed):
            if let button = input.virtualButton { control(button, pressed) }
        case let .click(button, pressed):
            vnneko_mouse_button(engine, button == .primary ? 0 : 1, pressed)
        case let .pointer(pointer):
            self.pointer(pointer, at: frameView.framePoint(fromViewNormalized: pointer.location))
        case let .scroll(dy):
            scrolledPoints += dy
            let notches = Int(scrolledPoints / 40)
            guard notches != 0 else { return }
            scrolledPoints -= Double(notches) * 40
            // Content scrolling down is the wheel turned toward the player.
            vnneko_mouse_wheel(engine, Int32(-notches))
        case let .key(key, pressed):
            if let usage = Self.hidUsage(forKeyCode: key.keyCode) { hostKey(usage, pressed) }
        }
    }

    /// Confirm clicks where the pointer is, Cancel is the right button, Dash skips while held, the direction pad moves
    /// between a menu's controls, and page up and down turn the wheel, which opens and scrolls the backlog.
    private func control(_ button: VirtualButton, _ pressed: Bool) {
        guard let engine else { return }
        switch button {
        case .confirm: vnneko_mouse_button(engine, 0, pressed)
        case .cancel, .menu: vnneko_mouse_button(engine, 1, pressed)
        case .dash: vnneko_set_skip(engine, pressed)
        case .up: if pressed { _ = vnneko_move_focus(engine, 0, -1) }
        case .down: if pressed { _ = vnneko_move_focus(engine, 0, 1) }
        case .left: if pressed { _ = vnneko_move_focus(engine, -1, 0) }
        case .right: if pressed { _ = vnneko_move_focus(engine, 1, 0) }
        case .pageUp: if pressed { vnneko_mouse_wheel(engine, 1) }
        case .pageDown: if pressed { vnneko_mouse_wheel(engine, -1) }
        case .hub: break
        }
    }

    /// A hardware keyboard: Return and Space click, Escape is the right button, Ctrl skips while held, and the arrows move.
    /// Config's screen mode follows the Mac window and asks it to change. An iPhone or iPad has no full screen to offer,
    /// so the buttons show disabled there.
    private func syncWindow(_ engine: OpaquePointer) {
        // The space the game gets, from which a game with a 4:3 layout picks its shape.
        let size = frameView.bounds.size
        vnneko_set_view_size(engine, Float(size.width), Float(size.height))
        #if os(macOS)
        guard let window = view.window else {
            vnneko_set_window_state(engine, false, false)
            return
        }
        let full = window.styleMask.contains(.fullScreen)
        vnneko_set_window_state(engine, window.collectionBehavior.contains(.fullScreenPrimary) || window.styleMask.contains(.resizable), full)
        let request = vnneko_take_window_request(engine)
        if request >= 0, (request == 1) != full { window.toggleFullScreen(nil) }
        #else
        vnneko_set_window_state(engine, false, false)
        #endif
    }

    nonisolated static func hidUsage(forKeyCode keyCode: Int) -> Int? {
        switch keyCode {
        case 13: 40
        case 17: 224
        case 27: 41
        case 32: 44
        case 33: 75
        case 34: 78
        case 37: 80
        case 38: 82
        case 39: 79
        case 40: 81
        default: nil
        }
    }

    nonisolated static func acceptHostKey(_ usage: Int, pressed: Bool, held: inout Set<Int>) -> Bool {
        pressed ? held.insert(usage).inserted : held.remove(usage) != nil
    }

    private func hostKey(_ usage: Int, _ pressed: Bool) {
        // Config's confirm key is Space or Enter, and the other one does what the right button does, as on the PC.
        let enterConfirms = engine.map { vnneko_confirm_key($0) == 1 } ?? false
        switch usage {
        case 40, 88: control(enterConfirms ? .confirm : .cancel, pressed)
        case 44: control(enterConfirms ? .cancel : .confirm, pressed)
        case 41: control(.cancel, pressed)
        case 224, 228: control(.dash, pressed)
        case 79: control(.right, pressed)
        case 80: control(.left, pressed)
        case 81: control(.down, pressed)
        case 82: control(.up, pressed)
        case 75: control(.pageUp, pressed)
        case 78: control(.pageDown, pressed)
        default: break
        }
    }

    func setPaused(_ paused: Bool) {
        driver.setPaused(paused)
    }

    func terminate() {
        driver.terminate()
    }

    func waitUntilStopped() async {
        await driver.waitUntilStopped()
    }
}
