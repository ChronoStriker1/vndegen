import CSystem3
import CoreGraphics
import FontPack
import FrameHost
import Foundation
import OSLog
import SwiftUI
import VNCore
#if canImport(UIKit)
import UIKit
#else
import AppKit
#endif

nonisolated let system3Log = Logger(subsystem: "com.chronostriker1.vndegen", category: "system3")

/// A System 3 game running on VNDegen's runtime (CSystem3) in this process. The runtime steps once per display refresh
/// on the main thread and draws into a CPU frame that `FrameView` shows; its sound plays through `PCMAudioOutput`.
final class System3Session: WindowsFrameSession {
    private var numberBox: System3NumberBox?
    private var numberView: PlatformView?
    #if canImport(UIKit)
    private var numberController: UIHostingController<System3NumberBoxView>?
    #endif
    private var pointerLocation: CGPoint?
    private lazy var system3Cheats = System3Cheats { [weak self] in self?.engine }
    override var cheats: (any CheatSession)? { system3Cheats }
    private static let textSkipItem = "textSkip"

    init(_ launch: GameLaunch, root: URL) {
        super.init(
            launch,
            root: root,
            log: system3Log,
            logName: "system3",
            pacingTag: "S3FRAMES",
            frameSize: CGSize(width: 640, height: 480),
            roundsScroll: true,
            runtime: WindowsFrameRuntime(
                setPaused: { vns3_set_paused($0, $1) },
                problem: { vns3_problem($0) },
                close: { vns3_close($0) },
                audio: { vns3_audio($0, $1, $2) },
                frame: { vns3_frame($0, $1) },
                frameSerial: { vns3_frame_serial($0) },
                pixels: { vns3_pixels($0, $1, $2) },
                key: { vns3_key($0, $1, $2) },
                mouseButton: { vns3_mouse_button($0, $1, $2) },
                mouseMove: { vns3_mouse_move($0, $1, $2) },
                wheel: { vns3_wheel($0, $1) }
            )
        )
        driver.willFinish = { [weak self] in self?.closeNumberBox() }
        frameView.filter = .nearest
    }

    override func start() {
        startWindowsRuntime(open: { logURL, rate in
            // MIDI music plays with the player's SoundFont from Settings, or the one the app bundles (docs/midi.md).
            let soundFont = MIDISoundFont.url?.path ?? ""
            let fallback = MIDISoundFont.fallbackURL?.path ?? ""
            return Self.openWithProblem { problem, count in
                root.path.withCString { rootPath in
                    logURL.path.withCString { logPath in
                        soundFont.withCString { fontPath in
                            fallback.withCString { fallbackPath in
                                var config = VNS3Config()
                                config.gameDir = rootPath
                                config.saveDir = rootPath
                                config.logPath = logPath
                                config.audioRate = Int32(rate)
                                config.soundFontPath = soundFont.isEmpty ? nil : fontPath
                                config.fallbackSoundFontPath = fallback.isEmpty ? nil : fallbackPath
                                return vns3_open(&config, problem, count)
                            }
                        }
                    }
                }
            }
        }, afterRun: { _ in
            system3Cheats.apply(launch.game.cheats ?? CheatSettings())
        })
    }

    override func afterFrame(_ engine: OpaquePointer) {
        if numberBox == nil { showNumberBoxIfAsked() }
    }

    override func deliver(_ inputs: [WindowsInput]) {
        guard engine != nil else { return }
        if let numberBox {
            // The box takes the input while it's up. A right click is the game's cancel, and the box's too.
            for input in inputs {
                switch input {
                case let .key(code, down: true): numberBox.press(virtualKey: code)
                case .mouseButton(WindowsInputRouter.mouseRight, down: true): numberBox.press(.cancel)
                default: break
                }
            }
            return
        }
        super.deliver(inputs)
    }

    // MARK: Number box

    private func showNumberBoxIfAsked() {
        guard let engine else { return }
        var value: Int32 = 0, minimum: Int32 = 0, maximum: Int32 = 0
        guard vns3_number_request(engine, &value, &minimum, &maximum) else { return }
        // The box takes the input, so the game sees every key and mouse button it holds come up, as when the menu opens.
        deliver(router.releaseToNumberBox())
        let entry = System3NumberEntry(value: Int(value), minimum: Int(minimum), maximum: Int(maximum))
        let title = String(cString: vns3_number_title(engine))
        let box = System3NumberBox(title: title.isEmpty ? "Enter a number" : title, entry: entry) { [weak self] answer in
            self?.answerNumberBox(answer)
        }
        numberBox = box
        let content = System3NumberBoxView(box: box)
        #if canImport(UIKit)
        let controller = UIHostingController(rootView: content)
        controller.view.backgroundColor = .clear
        numberController = controller
        let shown: PlatformView = controller.view
        shown.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        #else
        let shown: PlatformView = NSHostingView(rootView: content)
        shown.autoresizingMask = [.width, .height]
        #endif
        shown.frame = frameView.bounds
        frameView.addSubview(shown)
        numberView = shown
        frameView.takeFocus()
    }

    private func closeNumberBox() {
        numberBox = nil
        numberView?.removeFromSuperview()
        numberView = nil
        #if canImport(UIKit)
        numberController = nil
        #endif
    }

    private func answerNumberBox(_ answer: Int?) {
        closeNumberBox()
        guard let engine else { return }
        vns3_number_answer(engine, Int32(answer ?? 0), answer != nil)
        frameView.takeFocus()
    }

    /// Input for the box that doesn't go through the router. A touch mouse's tap, or a button bound to a click, presses
    /// the control under the pointer when it lifts, and a secondary one cancels, as a right click does.
    private func handledByNumberBox(_ event: ControllerEvent, _ box: System3NumberBox) -> Bool {
        switch event {
        case let .pointer(pointer):
            pointerLocation = pointer.location
            guard pointer.phase == .ended else { return true }
            if pointer.button == .secondary { box.press(.cancel) }
            else if let control = box.control(at: pointer.location) { box.press(control) }
            return true
        case let .click(button, pressed):
            guard button == .primary else { return false }
            if !pressed, let location = pointerLocation, let control = box.control(at: location) { box.press(control) }
            return true
        case let .key(key, pressed):
            if pressed { box.press(boundKey: key.keyCode) }
            return true
        default:
            return false
        }
    }

    // MARK: EngineSession

    override func send(_ event: ControllerEvent) {
        if case let .pointer(pointer) = event { pointerLocation = pointer.location }
        if let numberBox, handledByNumberBox(event, numberBox) { return }
        super.send(event)
    }

    override func type(_ typed: TypedText) {
        if let numberBox {
            numberBox.type(typed)
            return
        }
        super.type(typed)
    }

    /// The PC engines keep this in the window's menu bar: 文字送り on System 3.9, Skip until choice in the English
    /// System 3.0 exes. It turns itself off at the next choice or left click, so the menu asks the runtime each time.
    override func gameMenu() async -> [GameMenuItem] {
        guard let engine, !driver.stopped else { return [] }
        return [GameMenuItem(id: Self.textSkipItem, title: "Skip until choice", isChecked: vns3_text_skip(engine))]
    }

    override func chooseGameMenuItem(_ id: GameMenuItem.ID) {
        guard let engine, !driver.stopped, id == Self.textSkipItem else { return }
        vns3_set_text_skip(engine, !vns3_text_skip(engine))
    }
}

typealias System3InputRouter = WindowsInputRouter
