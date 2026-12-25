import Foundation
import FrameHost
import VNCore
#if canImport(UIKit)
import UIKit
#else
import AppKit
#endif

/// Holds the view SDL draws the game in.
final class KiriKiriHostView: InputHostView {
    /// An SDL scancode going down or up, and whether it is a key repeat.
    var onKey: ((Int32, Bool, Bool) -> Void)?
    /// The characters a key going down typed, which reach the game after the key.
    var onText: ((String) -> Void)?

    init() {
        super.init(pointsPerNotch: KiriKiriInputRouter.pointsPerNotch)
        #if !canImport(UIKit)
        layer?.backgroundColor = NSColor.black.cgColor
        #endif
    }

    #if canImport(UIKit)
    func embed(_ engineView: UIView) {
        engineView.frame = bounds
        engineView.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        addSubview(engineView)
        // SDL made its own, now hidden, window key when it showed it.
        window?.makeKey()
    }

    override func handleKeyPress(_ key: UIKey, pressed: Bool) -> Bool {
        let scancode = Int32(key.keyCode.rawValue)
        onKey?(scancode, pressed, false)
        if pressed, scancode != SDLScancode.graveAccent, !key.modifierFlags.contains(.command) { onText?(key.characters) }
        return true
    }
    #else
    override func keyDown(with event: NSEvent) {
        guard let scancode = Self.scancode(event.keyCode) else { return }
        onKey?(scancode, true, event.isARepeat)
        if scancode != SDLScancode.graveAccent, !event.modifierFlags.contains(.command), let characters = event.characters { onText?(characters) }
    }

    override func keyUp(with event: NSEvent) {
        guard let scancode = Self.scancode(event.keyCode) else { return }
        onKey?(scancode, false, false)
    }

    override func modifierChanged(_ keyCode: UInt16, pressed: Bool) {
        if let key = Self.scancode(keyCode) { onKey?(key, pressed, false) }
    }

    /// SDL scancodes, which are USB HID usages, for macOS virtual key codes (`kVK_*` in Carbon's Events.h).
    nonisolated static func scancode(_ keyCode: UInt16) -> Int32? {
        MacKeyCodes.hidUsage(keyCode).map(Int32.init)
    }
    #endif

    /// Starts the game after the current layout pass, since starting creates SDL's window and draws a frame. The start
    /// runs from the run loop rather than in a main-actor task: a dialog the game shows while it starts runs the app's
    /// events in a loop of its own, and while a main-actor task is on the stack the main queue runs no other, so the
    /// app's quit, which ends the game and so closes that dialog, would wait for the dialog forever.
    static func startAfterLayout(_ start: @escaping @MainActor () -> Void) {
        RunLoop.main.perform(inModes: [.common]) { MainActor.assumeIsolated(start) }
    }
}
