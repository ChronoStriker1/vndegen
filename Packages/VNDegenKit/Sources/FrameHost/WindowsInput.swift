import CoreGraphics
import VNCore

/// Input for Windows-style native runtimes: Windows virtual-key codes and mouse buttons. Points are normalized over
/// the frame.
nonisolated public enum WindowsInput: Equatable, Sendable {
    case key(Int32, down: Bool)
    case mouseButton(Int32, down: Bool)
    case mouseMove(CGPoint)
    case wheel(Int)
}

nonisolated public enum WindowsNavigationKeys: Sendable {
    case none
    case pageOnly
    case full
}

/// Turns VNDegen's controller events and the session view's own keyboard into runtime input. Several buttons can hold
/// the same key, so a key goes down with the first press and up with the last release.
nonisolated public struct WindowsInputRouter {
    public static let pointsPerNotch = 40.0
    public static let mouseLeft: Int32 = 1
    public static let mouseRight: Int32 = 2
    private var held: [Hold: Int] = [:]
    private var hostKeysDown: Set<Int> = []
    private var scrolled = 0.0
    private var scrollCarry = 0.0
    private let navigationKeys: WindowsNavigationKeys
    private let resetsScrollOnRelease: Bool

    enum Hold: Hashable {
        case key(Int32)
        case mouse(Int32)
    }

    public init(navigationKeys: WindowsNavigationKeys = .none, resetsScrollOnRelease: Bool = false) {
        self.navigationKeys = navigationKeys
        self.resetsScrollOnRelease = resetsScrollOnRelease
    }

    /// `frame` maps a point normalized over the session view into the frame.
    public mutating func translate(_ event: ControllerEvent, frame: (CGPoint) -> CGPoint) -> [WindowsInput] {
        switch event {
        case let .button(button, pressed):
            return control(button, pressed)
        case let .gamepad(input, pressed):
            guard let button = input.virtualButton else { return [] }
            return control(button, pressed)
        case let .key(key, pressed):
            guard (1...255).contains(key.keyCode) else { return [] }
            return press(.key(Int32(key.keyCode)), pressed)
        case let .click(button, pressed):
            return press(.mouse(button == .primary ? Self.mouseLeft : Self.mouseRight), pressed)
        case let .pointer(pointer):
            return self.pointer(pointer, at: frame(pointer.location))
        case let .scroll(dy):
            scrolled += dy
            let notches = Int(scrolled / Self.pointsPerNotch)
            guard notches != 0 else { return [] }
            scrolled -= Double(notches) * Self.pointsPerNotch
            return [.wheel(-notches)]
        }
    }

    /// A pointer event whose location is already in the frame, from the session view itself.
    public mutating func pointer(_ pointer: PointerEvent, at location: CGPoint) -> [WindowsInput] {
        let button = pointer.button == .primary ? Self.mouseLeft : Self.mouseRight
        switch pointer.phase {
        case .began: return [.mouseMove(location)] + press(.mouse(button), true)
        case .moved: return [.mouseMove(location)]
        case .ended, .cancelled: return [.mouseMove(location)] + press(.mouse(button), false)
        }
    }

    private mutating func control(_ button: VirtualButton, _ pressed: Bool) -> [WindowsInput] {
        switch button {
        case .confirm: press(.key(0x0d), pressed)
        case .cancel, .menu: press(.mouse(Self.mouseRight), pressed)
        case .up: press(.key(0x26), pressed)
        case .down: press(.key(0x28), pressed)
        case .left: press(.key(0x25), pressed)
        case .right: press(.key(0x27), pressed)
        case .pageUp: pressed ? [.wheel(1)] : []
        case .pageDown: pressed ? [.wheel(-1)] : []
        case .dash: press(.key(0x11), pressed)
        case .hub: []
        }
    }

    public mutating func wheel(_ notches: Double) -> [WindowsInput] {
        scrollCarry += notches
        let whole = Int(scrollCarry.rounded(.towardZero))
        guard whole != 0 else { return [] }
        scrollCarry -= Double(whole)
        return [.wheel(whole)]
    }

    /// A key the session view read from a hardware keyboard, by USB HID usage. A held key repeats its down event, so
    /// a down for a key already down is ignored.
    public mutating func hostKey(hidUsage: Int, pressed: Bool) -> [WindowsInput] {
        guard let code = Self.virtualKey(hidUsage: hidUsage, navigationKeys: navigationKeys) else { return [] }
        if pressed {
            guard hostKeysDown.insert(hidUsage).inserted else { return [] }
        } else {
            guard hostKeysDown.remove(hidUsage) != nil else { return [] }
        }
        return press(.key(code), pressed)
    }

    public mutating func releaseAll() -> [WindowsInput] {
        hostKeysDown = []
        if resetsScrollOnRelease {
            scrolled = 0
            scrollCarry = 0
        }
        return releaseToNumberBox()
    }

    /// Lets go of everything the game sees held, as `releaseAll` does, but remembers which hardware keys are down, so a
    /// key still held when the number box opens repeats as nothing rather than as a new press.
    public mutating func releaseToNumberBox() -> [WindowsInput] {
        let out = held.keys.map { hold -> WindowsInput in
            switch hold {
            case let .key(k): .key(k, down: false)
            case let .mouse(b): .mouseButton(b, down: false)
            }
        }
        held = [:]
        return out
    }

    private mutating func press(_ hold: Hold, _ pressed: Bool) -> [WindowsInput] {
        let count = held[hold, default: 0]
        if pressed {
            held[hold] = count + 1
            guard count == 0 else { return [] }
        } else {
            guard count > 0 else { return [] }
            held[hold] = count == 1 ? nil : count - 1
            guard count == 1 else { return [] }
        }
        switch hold {
        case let .key(k): return [.key(k, down: pressed)]
        case let .mouse(b): return [.mouseButton(b, down: pressed)]
        }
    }

    /// Windows virtual-key codes from USB HID usages.
    public static func virtualKey(hidUsage u: Int, navigationKeys: WindowsNavigationKeys = .none) -> Int32? {
        switch u {
        case 4...29: Int32(65 + u - 4)  // A to Z
        case 30...38: Int32(49 + u - 30)  // 1 to 9
        case 39: 48  // 0
        case 40, 88: 0x0d  // Return, keypad Enter
        case 41: 0x1b  // Escape
        case 42: 0x08  // Backspace
        case 43: 0x09  // Tab
        case 44: 0x20  // Space
        case 58...69: Int32(0x70 + u - 58)  // F1 to F12
        case 73 where navigationKeys == .full: 0x2d
        case 74 where navigationKeys == .full: 0x24
        case 75 where navigationKeys != .none: 0x21
        case 76 where navigationKeys == .full: 0x2e
        case 77 where navigationKeys == .full: 0x23
        case 78 where navigationKeys != .none: 0x22
        case 79: 0x27  // Right
        case 80: 0x25  // Left
        case 81: 0x28  // Down
        case 82: 0x26  // Up
        case 89...97: Int32(0x61 + u - 89)  // keypad 1 to 9
        case 98: 0x60  // keypad 0
        case 224, 228: 0x11  // Control
        case 225, 229: 0x10  // Shift
        default: nil
        }
    }
}
