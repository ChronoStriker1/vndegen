import CWolfRPG
import FontPack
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

nonisolated let wolfRPGLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "wolfrpg")

/// A Wolf RPG Editor game running on VNDegen's runtime in this process. The runtime steps once per display refresh on
/// the main thread and draws into a CPU frame that `FrameView` shows; its sound plays through `PCMAudioOutput`. The
/// game ending itself ends the session through `onExit`.
final class WolfRPGSession: FrameSession {
    private var router = WolfRPGInputRouter()
    private var wantedText = false
    private var scrolledNotches = 0.0
    private lazy var wolfCheats = WolfRPGCheats { [weak self] in self?.engine }
    override var cheats: (any CheatSession)? { wolfCheats }

    init(_ launch: GameLaunch, root: URL) {
        super.init(
            launch,
            root: root,
            log: wolfRPGLog,
            logName: "wolfrpg",
            pacingTag: "WOLFFRAMES",
            setPaused: { vnwolf_set_paused($0, $1) },
            problem: { vnwolf_problem($0) },
            close: { vnwolf_stop($0) }
        )
        frameView.onPointer = { [weak self] event in
            guard let self else { return }
            if event.phase == .began { reopenKeyboardIfTyping() }
            deliver(router.pointer(event, at: event.location), touch: Platform.current == .iOS)
        }
        frameView.onScroll = { [weak self] notches in
            guard let self else { return }
            // A trackpad reports fractions of a notch, which add up over a slow scroll.
            scrolledNotches += notches
            let whole = Int(scrolledNotches)
            guard whole != 0 else { return }
            scrolledNotches -= Double(whole)
            deliver([.wheel(whole)])
        }
        frameView.onKey = { [weak self] usage, pressed, characters in
            guard let self else { return }
            deliver(router.hostKey(hidUsage: usage, pressed: pressed))
            if pressed, let characters, !characters.isEmpty, characters.unicodeScalars.allSatisfy({ $0.value >= 0x20 && $0.value < 0xF700 }), let engine {
                vnwolf_text(engine, characters)
            }
        }
    }

    override func start() {
        startRuntime(
            open: { logURL in
                // MIDI music plays with the player's SoundFont from Settings, or the one the app bundles (docs/midi.md).
                let soundFont = MIDISoundFont.url?.path ?? ""
                let fallback = MIDISoundFont.fallbackURL?.path ?? ""
                return Self.openWithError({
                    root.path.withCString { rootPath in
                        logURL.path.withCString { logPath in
                            soundFont.withCString { fontPath in
                                fallback.withCString { fallbackPath in
                                    var settings = VNWolfLaunch(gameRoot: rootPath, logPath: logPath,
                                                                soundFontPath: soundFont.isEmpty ? nil : fontPath,
                                                                fallbackSoundFontPath: fallback.isEmpty ? nil : fallbackPath)
                                    return vnwolf_start(&settings)
                                }
                            }
                        }
                    }
                }, error: { vnwolf_start_error() })
            },
            audio: { vnwolf_audio_render($0, $1, $2) },
            step: { [weak self] engine, ms, link in self?.step(engine, ms, link) },
            afterRun: { _ in wolfCheats.apply(launch.game.cheats ?? CheatSettings()) }
        )
    }

    private func step(_ engine: OpaquePointer, _ ms: Int, _ link: CADisplayLink) {
        if !vnwolf_step(engine, Int32(min(max(ms, 0), 100))) {
            driver.finish(byGame: true)
            return
        }
        // The game asks for typed text: the hub opens its keyboard for as long as the game waits.
        let wantsText = vnwolf_wants_text(engine)
        if wantsText != wantedText {
            wantedText = wantsText
            NotificationCenter.default.post(name: .gameWantsKeyboard, object: self, userInfo: ["wants": wantsText])
        }
        var w: Int32 = 0, h: Int32 = 0
        var changed = false
        if let pixels = vnwolf_frame(engine, &w, &h, &changed), changed {
            frameView.present(pixels, width: Int(w), height: Int(h))
        }
        #if DEBUG
        driver.pacing?.note(link, presented: changed)
        #endif
    }

    /// A player who hid the keyboard while the game waits for text gets it back by touching the game.
    private func reopenKeyboardIfTyping() {
        guard let engine, vnwolf_wants_text(engine) else { return }
        NotificationCenter.default.post(name: .gameWantsKeyboard, object: self, userInfo: ["wants": true])
    }

    private func deliver(_ inputs: [WolfRPGInput], touch: Bool = false) {
        guard let engine else { return }
        for input in inputs {
            switch input {
            case let .key(code, down): vnwolf_key(engine, code, down)
            case let .mouseButton(0, down) where touch: vnwolf_touch_button(engine, down)
            case let .mouseButton(button, down): vnwolf_mouse_button(engine, button, down)
            case let .mouseMove(point): vnwolf_mouse_move(engine, Float(point.x), Float(point.y))
            case let .wheel(notches): vnwolf_mouse_wheel(engine, Int32(notches))
            }
        }
    }

    // MARK: EngineSession

    override func send(_ event: ControllerEvent) {
        // A controller's Confirm and Cancel finish the game's text entry, since neither types anything.
        if let engine, vnwolf_wants_text(engine) {
            let button: VirtualButton? = switch event {
            case let .button(button, true): button
            case let .gamepad(input, true): input.virtualButton
            default: nil
            }
            if button == .confirm { deliver(router.tap(Int32(VNWOLF_KEY_RETURN))) }
            if button == .cancel { deliver(router.tap(Int32(VNWOLF_KEY_ESCAPE))) }
        }
        switch event {
        case .click(_, pressed: true): reopenKeyboardIfTyping()
        case let .pointer(pointer) where pointer.phase == .began: reopenKeyboardIfTyping()
        default: break
        }
        let frame = frameView
        deliver(router.translate(event) { frame.framePoint(fromViewNormalized: $0) })
    }

    override func type(_ typed: TypedText) {
        guard let engine else { return }
        switch typed {
        case let .text(text): vnwolf_text(engine, text)
        case .newline: deliver(router.tap(Int32(VNWOLF_KEY_RETURN)))
        case .deleteBackward: deliver(router.tap(Int32(VNWOLF_KEY_BACKSPACE)))
        }
    }

    override func setPaused(_ paused: Bool) {
        driver.setPaused(paused) { _ in
            if paused { deliver(router.releaseAll()) }
        }
    }
}
