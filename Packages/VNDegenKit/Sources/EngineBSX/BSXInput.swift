import CoreGraphics
import FrameHost
import VNCore

nonisolated struct BSXInputRouter {
    private var base = WindowsInputRouter(navigationKeys: .pageOnly)

    mutating func translate(_ event: ControllerEvent, frame: (CGPoint) -> CGPoint) -> [WindowsInput] { base.translate(event, frame: frame) }
    mutating func pointer(_ pointer: PointerEvent, at location: CGPoint) -> [WindowsInput] { base.pointer(pointer, at: location) }
    mutating func scrollWheel(_ notches: Double) -> [WindowsInput] { base.wheel(notches) }
    mutating func hostKey(hidUsage: Int, pressed: Bool) -> [WindowsInput] { base.hostKey(hidUsage: hidUsage, pressed: pressed) }
    mutating func releaseAll() -> [WindowsInput] { base.releaseAll() }
    static func virtualKey(hidUsage u: Int) -> Int32? { WindowsInputRouter.virtualKey(hidUsage: u, navigationKeys: .pageOnly) }
}
