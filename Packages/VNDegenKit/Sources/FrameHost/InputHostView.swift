import Foundation
import QuartzCore
import VNCore
#if canImport(UIKit)
import UIKit
#else
import AppKit
#endif

open class InputHostView: FrameHostBaseView, GamePictureSource {
    public var pictureSize: CGSize? {
        didSet { if pictureSize != oldValue { NotificationCenter.default.post(name: .gamePictureSizeChanged, object: self) } }
    }
    public var onReady: (@MainActor () -> Void)?
    public var onEvent: ((ControllerEvent) -> Void)?
    private let pointsPerNotch: Double
    #if !canImport(UIKit)
    private var heldModifiers: Set<UInt16> = []
    #endif

    public init(pointsPerNotch: Double = 40.0) {
        self.pointsPerNotch = pointsPerNotch
        super.init(frame: .zero)
        #if canImport(UIKit)
        backgroundColor = .black
        #else
        wantsLayer = true
        NotificationCenter.default.addObserver(self, selector: #selector(windowResignedKey), name: NSWindow.didResignKeyNotification, object: nil)
        #endif
    }

    @available(*, unavailable)
    public required init?(coder: NSCoder) { fatalError("not used") }

    public func readyIfOnScreen() {
        guard window != nil, bounds.width >= 1, bounds.height >= 1, let onReady else { return }
        self.onReady = nil
        dispatchReady(onReady)
    }

    open func dispatchReady(_ ready: @escaping @MainActor () -> Void) {
        RunLoop.main.perform(inModes: [.common]) { MainActor.assumeIsolated(ready) }
    }

    open func didMoveToWindowHost() {}
    open func willLayoutReady() {}
    open func didLayoutReady() {}

    #if canImport(UIKit)
    override open func didMoveToWindow() {
        super.didMoveToWindow()
        didMoveToWindowHost()
        readyIfOnScreen()
        takeFocus()
    }

    override open func layoutSubviews() {
        super.layoutSubviews()
        willLayoutReady()
        readyIfOnScreen()
        didLayoutReady()
    }

    public func takeFocus() {
        if window != nil { becomeFirstResponder() }
    }

    override open var canBecomeFirstResponder: Bool { true }

    open func handleKeyPress(_ key: UIKey, pressed: Bool) -> Bool { false }

    override open func pressesBegan(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        let rest = forward(presses, pressed: true)
        if !rest.isEmpty { super.pressesBegan(rest, with: event) }
    }

    override open func pressesEnded(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        let rest = forward(presses, pressed: false)
        if !rest.isEmpty { super.pressesEnded(rest, with: event) }
    }

    override open func pressesCancelled(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        let rest = forward(presses, pressed: false)
        if !rest.isEmpty { super.pressesCancelled(rest, with: event) }
    }

    private func forward(_ presses: Set<UIPress>, pressed: Bool) -> Set<UIPress> {
        presses.filter { press in
            guard let key = press.key else { return true }
            return !handleKeyPress(key, pressed: pressed)
        }
    }
    #else
    override open var isFlipped: Bool { true }
    override open var acceptsFirstResponder: Bool { true }
    override open func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }

    override open func viewDidMoveToWindow() {
        super.viewDidMoveToWindow()
        didMoveToWindowHost()
        readyIfOnScreen()
        takeFocus()
    }

    override open func setFrameSize(_ newSize: NSSize) {
        super.setFrameSize(newSize)
        willLayoutReady()
        readyIfOnScreen()
        didLayoutReady()
    }

    public func takeFocus() {
        window?.makeFirstResponder(self)
    }

    override open func updateTrackingAreas() {
        super.updateTrackingAreas()
        trackingAreas.forEach(removeTrackingArea)
        addTrackingArea(NSTrackingArea(rect: .zero, options: [.mouseMoved, .activeInKeyWindow, .inVisibleRect], owner: self))
    }

    override open func mouseDown(with event: NSEvent) { pointer(.began, event, .primary) }
    override open func mouseDragged(with event: NSEvent) { pointer(.moved, event, .primary) }
    override open func mouseUp(with event: NSEvent) { pointer(.ended, event, .primary) }
    override open func mouseMoved(with event: NSEvent) { pointer(.moved, event, .primary) }
    override open func rightMouseDown(with event: NSEvent) { pointer(.began, event, .secondary) }
    override open func rightMouseDragged(with event: NSEvent) { pointer(.moved, event, .secondary) }
    override open func rightMouseUp(with event: NSEvent) { pointer(.ended, event, .secondary) }

    override open func scrollWheel(with event: NSEvent) {
        let points = event.hasPreciseScrollingDeltas ? 1 : pointsPerNotch
        onEvent?(.scroll(dy: -event.scrollingDeltaY * points))
    }

    override open func flagsChanged(with event: NSEvent) {
        holdModifiers(MacKeyCodes.heldModifiers(heldModifiers, after: event.keyCode, flags: event.modifierFlags.rawValue))
    }

    open func modifiersChanged(from previous: Set<UInt16>, to current: Set<UInt16>) {
        for keyCode in previous.symmetricDifference(current).sorted() {
            modifierChanged(keyCode, pressed: current.contains(keyCode))
        }
    }

    open func modifierChanged(_ keyCode: UInt16, pressed: Bool) {}

    private func holdModifiers(_ held: Set<UInt16>) {
        let previous = heldModifiers
        heldModifiers = held
        modifiersChanged(from: previous, to: held)
    }

    override open func resignFirstResponder() -> Bool {
        let resigned = super.resignFirstResponder()
        if resigned { holdModifiers([]) }
        return resigned
    }

    @objc private func windowResignedKey(_ note: Notification) {
        if let window, note.object as? NSWindow === window { holdModifiers([]) }
    }

    private func pointer(_ phase: PointerEvent.Phase, _ event: NSEvent, _ button: PointerEvent.Button) {
        guard bounds.width > 0, bounds.height > 0 else { return }
        let point = convert(event.locationInWindow, from: nil)
        let location = CGPoint(x: point.x / bounds.width, y: point.y / bounds.height)
        onEvent?(.pointer(PointerEvent(phase: phase, location: location, button: button)))
    }
    #endif
}

open class MetalHostView: InputHostView {
    #if canImport(UIKit)
    override open class var layerClass: AnyClass { CAMetalLayer.self }
    public var metalLayer: CAMetalLayer { layer as! CAMetalLayer }
    #else
    public let metalLayer = CAMetalLayer()
    override open func makeBackingLayer() -> CALayer { metalLayer }
    #endif

    public override init(pointsPerNotch: Double = 40.0) {
        super.init(pointsPerNotch: pointsPerNotch)
        #if canImport(UIKit)
        isMultipleTouchEnabled = false
        #else
        metalLayer.backgroundColor = NSColor.black.cgColor
        #endif
    }

    #if canImport(UIKit)
    override open func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) { pointer(.began, touches) }
    override open func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) { pointer(.moved, touches) }
    override open func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { pointer(.ended, touches) }
    override open func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { pointer(.cancelled, touches) }

    private func pointer(_ phase: PointerEvent.Phase, _ touches: Set<UITouch>) {
        guard let touch = touches.first, bounds.width > 0, bounds.height > 0 else { return }
        let point = touch.location(in: self)
        let location = CGPoint(x: point.x / bounds.width, y: point.y / bounds.height)
        onEvent?(.pointer(PointerEvent(phase: phase, location: location, button: .primary)))
    }
    #endif
}

open class VirtualKeyMetalHostView: MetalHostView {
    public var onKey: ((Int32, Bool, Bool) -> Void)?

    #if canImport(UIKit)
    override open func handleKeyPress(_ key: UIKey, pressed: Bool) -> Bool {
        if let virtualKey = VirtualKey.forUsage(key.keyCode.rawValue) { onKey?(virtualKey, pressed, false) }
        return true
    }
    #else
    override open func keyDown(with event: NSEvent) {
        guard let key = Self.virtualKey(event.keyCode) else { return }
        onKey?(key, true, event.isARepeat)
    }

    override open func keyUp(with event: NSEvent) {
        guard let key = Self.virtualKey(event.keyCode) else { return }
        onKey?(key, false, false)
    }

    override open func modifiersChanged(from previous: Set<UInt16>, to current: Set<UInt16>) {
        let before = Set(previous.compactMap { Self.virtualKey($0) })
        let after = Set(current.compactMap { Self.virtualKey($0) })
        for key in before.symmetricDifference(after).sorted() { onKey?(key, after.contains(key), false) }
    }

    public static func virtualKey(_ keyCode: UInt16) -> Int32? {
        MacKeyCodes.hidUsage(keyCode).flatMap(VirtualKey.forUsage)
    }
    #endif
}
