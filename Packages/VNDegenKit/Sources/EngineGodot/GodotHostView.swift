import FrameHost
import QuartzCore
import VNCore
#if canImport(UIKit)
import UIKit
#else
import AppKit
#endif

/// The view the game draws in, backed by the CAMetalLayer the engine renders to.
final class GodotHostView: MetalHostView {
    /// Called when the view's size or scale changes after the view is ready.
    var onResize: ((CGSize, CGFloat) -> Void)?
    /// A key going down or up, as its USB HID usage, with the text it types.
    var onKey: ((Int, Bool, String?) -> Void)?
    private var reportedSize = CGSize.zero
    #if canImport(UIKit)
    /// The touch that works as the mouse. Others are ignored until it lifts.
    private weak var pointerTouch: UITouch?
    #endif

    init() {
        super.init(pointsPerNotch: GodotInputRouter.pointsPerNotch)
        metalLayer.pixelFormat = .bgra8Unorm
        metalLayer.framebufferOnly = true
    }

    var scale: CGFloat {
        #if canImport(UIKit)
        window?.screen.scale ?? traitCollection.displayScale
        #else
        window?.backingScaleFactor ?? 2
        #endif
    }

    override func didMoveToWindowHost() {
        metalLayer.contentsScale = scale
    }

    override func willLayoutReady() {
        if onReady == nil, bounds.size != reportedSize, bounds.width >= 1, bounds.height >= 1 {
            reportedSize = bounds.size
            onResize?(bounds.size, scale)
        }
    }

    override func dispatchReady(_ ready: @escaping @MainActor () -> Void) {
        reportedSize = bounds.size
        Task { ready() }
    }

    #if canImport(UIKit)
    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard pointerTouch == nil, let touch = touches.first else { return }
        pointerTouch = touch
        pointer(.began, touch)
    }

    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
        if let touch = pointerTouch, touches.contains(touch) { pointer(.moved, touch) }
    }

    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard let touch = pointerTouch, touches.contains(touch) else { return }
        pointerTouch = nil
        pointer(.ended, touch)
    }

    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard let touch = pointerTouch, touches.contains(touch) else { return }
        pointerTouch = nil
        pointer(.cancelled, touch)
    }

    private func pointer(_ phase: PointerEvent.Phase, _ touch: UITouch) {
        guard bounds.width > 0, bounds.height > 0 else { return }
        let point = touch.location(in: self)
        onEvent?(.pointer(PointerEvent(phase: phase, location: CGPoint(x: point.x / bounds.width, y: point.y / bounds.height))))
    }

    override func handleKeyPress(_ key: UIKey, pressed: Bool) -> Bool {
        guard key.keyCode.rawValue != 53 else { return false }
        let types = key.modifierFlags.isDisjoint(with: [.command, .control])
        onKey?(key.keyCode.rawValue, pressed, types ? key.characters : nil)
        return true
    }
    #else
    override func viewDidChangeBackingProperties() {
        super.viewDidChangeBackingProperties()
        metalLayer.contentsScale = scale
        if onReady == nil { onResize?(bounds.size, scale) }
    }

    /// Key repeats are left out, since each press must have one release.
    override func keyDown(with event: NSEvent) {
        guard !event.isARepeat, let usage = Self.usage(event.keyCode) else { return }
        let types = event.modifierFlags.isDisjoint(with: [.command, .control])
        onKey?(usage, true, types ? event.characters : nil)
    }

    override func keyUp(with event: NSEvent) {
        guard let usage = Self.usage(event.keyCode) else { return }
        onKey?(usage, false, nil)
    }

    override func modifierChanged(_ keyCode: UInt16, pressed: Bool) {
        if let key = Self.usage(keyCode) { onKey?(key, pressed, nil) }
    }

    /// The USB HID usage for a macOS virtual key code (`kVK_*` in Carbon's Events.h). The backtick, which opens the
    /// VNDegen menu, is not the game's.
    nonisolated static func usage(_ keyCode: UInt16) -> Int? {
        keyCode == 0x32 ? nil : MacKeyCodes.hidUsage(keyCode)
    }
    #endif
}
