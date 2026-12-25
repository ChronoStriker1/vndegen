import CoreGraphics
import VNCore

/// Input the engines receive. Keys are Windows virtual-key codes. Points are normalized over the view.
nonisolated enum SiglusInput: Equatable, Sendable {
    case key(Int32, down: Bool, repeat: Bool = false)
    /// 0 the left button, 1 the right one.
    case button(Int32, down: Bool)
    case pointer(CGPoint)
    /// Wheel notches, positive away from the player.
    case wheel(Int32)
}

/// What each of VNDegen's buttons does in these games, as their PC versions bind the keyboard and mouse: Return reads on
/// and presses the focused choice, the arrows move between choices, Escape and the right click open the game's menu or
/// back out of one, Control held skips, and the wheel turned away opens the message history and turned toward the
/// player reads on.
nonisolated enum SiglusControl: Equatable, Sendable {
    case key(Int32)
    case rightClick
    case wheel(Int32)

    init?(_ button: VirtualButton) {
        switch button {
        case .up: self = .key(VirtualKey.up)
        case .down: self = .key(VirtualKey.down)
        case .left: self = .key(VirtualKey.left)
        case .right: self = .key(VirtualKey.right)
        case .confirm: self = .key(VirtualKey.return)
        case .cancel: self = .key(VirtualKey.escape)
        case .menu: self = .rightClick
        case .dash: self = .key(VirtualKey.control)
        case .pageUp: self = .wheel(1)
        case .pageDown: self = .wheel(-1)
        case .hub: return nil
        }
    }
}

/// Turns VNDegen's controller events and the keyboard the session view reads itself into engine input. Several buttons
/// can hold the same key, such as Confirm and a button remapped to Return, so it goes down with the first press and up
/// with the last release.
nonisolated struct SiglusInputRouter {
    /// Scroll distance in points that makes one wheel notch.
    static let pointsPerNotch = 40.0

    /// Presses held, by key: virtual keys, and -1 and -2 for the left and right mouse buttons.
    private var held: [Int32: Int] = [:]
    private var hostKeysDown: Set<Int32> = []
    private var scrolled = 0.0

    mutating func translate(_ event: ControllerEvent) -> [SiglusInput] {
        switch event {
        case let .button(button, pressed):
            return SiglusControl(button).map { press($0, pressed) } ?? []
        case let .gamepad(input, pressed):
            return input.virtualButton.flatMap(SiglusControl.init).map { press($0, pressed) } ?? []
        case let .key(key, pressed):
            return key.virtualKey.map { hold($0, pressed) } ?? []
        case let .click(button, pressed):
            return hold(button == .primary ? Self.left : Self.right, pressed)
        case let .pointer(pointer):
            let button = pointer.button == .primary ? Self.left : Self.right
            switch pointer.phase {
            case .began: return [.pointer(pointer.location)] + hold(button, true)
            case .moved: return [.pointer(pointer.location)]
            case .ended, .cancelled: return [.pointer(pointer.location)] + hold(button, false)
            }
        case let .scroll(dy):
            return scroll(dy)
        }
    }

    /// A key the session view read from the keyboard. A repeat goes straight through and leaves the press count alone.
    mutating func hostKey(_ key: Int32, pressed: Bool, isRepeat: Bool) -> [SiglusInput] {
        let repeating = isRepeat || (pressed && !hostKeysDown.insert(key).inserted)
        if !pressed {
            guard hostKeysDown.remove(key) != nil else { return [] }
        }
        if repeating { return pressed ? [.key(key, down: true, repeat: true)] : [] }
        return hold(key, pressed)
    }

    /// Scrolling by `dy` points, positive when the content should scroll down: the wheel turned toward the player.
    mutating func scroll(_ dy: Double) -> [SiglusInput] {
        scrolled += dy
        let notches = Int(scrolled / Self.pointsPerNotch)
        guard notches != 0 else { return [] }
        scrolled -= Double(notches) * Self.pointsPerNotch
        return [.wheel(Int32(-notches))]
    }

    /// Lets go of everything still held, for when the game stops getting input.
    mutating func releaseAll() -> [SiglusInput] {
        let releases = held.keys.sorted().map { Self.input($0, down: false) }
        held = [:]
        hostKeysDown = []
        scrolled = 0
        return releases
    }

    private static let left: Int32 = -1
    private static let right: Int32 = -2

    private mutating func press(_ control: SiglusControl, _ pressed: Bool) -> [SiglusInput] {
        switch control {
        case let .key(key): hold(key, pressed)
        case .rightClick: hold(Self.right, pressed)
        case let .wheel(notches): pressed ? [.wheel(notches)] : []
        }
    }

    private mutating func hold(_ key: Int32, _ pressed: Bool) -> [SiglusInput] {
        let count = held[key, default: 0]
        guard pressed || count > 0 else { return [] }
        held[key] = pressed ? count + 1 : (count == 1 ? nil : count - 1)
        return (pressed ? count == 0 : count == 1) ? [Self.input(key, down: pressed)] : []
    }

    private static func input(_ key: Int32, down: Bool) -> SiglusInput {
        switch key {
        case left: .button(0, down: down)
        case right: .button(1, down: down)
        default: .key(key, down: down)
        }
    }
}
