import CoreGraphics
import FrameHost
import VNCore

nonisolated struct IkuraInputRouter {
    private var base = WindowsInputRouter(resetsScrollOnRelease: true)

    mutating func translate(_ event: ControllerEvent, frame: (CGPoint) -> CGPoint) -> [WindowsInput] { base.translate(event, frame: frame) }
    mutating func pointer(_ pointer: PointerEvent, at location: CGPoint) -> [WindowsInput] { base.pointer(pointer, at: location) }
    mutating func hostKey(hidUsage: Int, pressed: Bool) -> [WindowsInput] { base.hostKey(hidUsage: hidUsage, pressed: pressed) }
    mutating func scroll(notches: Double) -> [WindowsInput] { base.wheel(notches) }
    mutating func releaseAll() -> [WindowsInput] { base.releaseAll() }
}
