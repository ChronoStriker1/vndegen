import CoreGraphics
import VNCore

/// Input the engine receives. Keys and mouse buttons are Windows virtual-key codes, as Artemis games bind them. Points
/// are normalized over the view the game draws in.
nonisolated enum ArtemisInput: Equatable, Sendable {
    case key(Int32, down: Bool)
    case mouseButton(Int32, down: Bool, at: CGPoint)
    case mouseMove(to: CGPoint)
    /// A mouse button pressed wherever the pointer was last.
    case click(Int32, down: Bool)
}

nonisolated extension VirtualKey {
    /// The engine's codes for the wheel turned away from and toward the player, which games bind as keys.
    static let wheelUp: Int32 = 136
    static let wheelDown: Int32 = 137
}

nonisolated extension VirtualButton {
    /// The keys Artemis games bind. Return reads on and presses the focused button, and the arrows move that focus.
    /// Escape backs out of menus, and the right click opens the game's menu. Holding Control skips. The wheel turned
    /// away opens the message history, and turned toward the player reads on.
    var artemisKey: Int32? {
        switch self {
        case .up: VirtualKey.up
        case .down: VirtualKey.down
        case .left: VirtualKey.left
        case .right: VirtualKey.right
        case .confirm: VirtualKey.return
        case .cancel: VirtualKey.escape
        case .menu: VirtualKey.rightButton
        case .dash: VirtualKey.control
        case .pageUp: VirtualKey.wheelUp
        case .pageDown: VirtualKey.wheelDown
        case .hub: nil
        }
    }
}

/// Turns VNDegen's controller events and the keyboard and mouse the session view reads itself into engine input.
/// Several buttons can hold the same key, such as Confirm and a button remapped to Return, so it goes down with the
/// first press and up with the last release.
nonisolated struct ArtemisInputRouter {
    /// Scroll distance in points that makes one wheel notch.
    static let pointsPerNotch = 40.0

    private var held: [Int32: Int] = [:]
    private var scrolled = 0.0

    mutating func translate(_ event: ControllerEvent) -> [ArtemisInput] {
        switch event {
        case let .button(button, pressed):
            return button.artemisKey.map { hold($0, pressed) } ?? []
        case let .gamepad(input, pressed):
            return input.virtualButton?.artemisKey.map { hold($0, pressed) } ?? []
        case let .key(key, pressed):
            return key.virtualKey.map { hold($0, pressed) } ?? []
        case let .click(button, pressed):
            return hold(VirtualKey.mouse(button), pressed)
        case let .pointer(pointer):
            let button = VirtualKey.mouse(pointer.button)
            switch pointer.phase {
            case .began: return [.mouseMove(to: pointer.location), .mouseButton(button, down: true, at: pointer.location)]
            case .moved: return [.mouseMove(to: pointer.location)]
            case .ended, .cancelled: return [.mouseButton(button, down: false, at: pointer.location)]
            }
        case let .scroll(dy):
            return scroll(dy)
        }
    }

    /// A key the session view read from the keyboard. A repeat goes straight through and leaves the press count alone.
    mutating func hostKey(_ key: Int32, pressed: Bool, isRepeat: Bool) -> [ArtemisInput] {
        if isRepeat { return pressed ? [.key(key, down: true)] : [] }
        return hold(key, pressed)
    }

    /// Scrolling by `dy` points, positive when the content should scroll down: the wheel turned toward the player.
    /// Each notch presses and releases the engine's wheel key.
    mutating func scroll(_ dy: Double) -> [ArtemisInput] {
        scrolled += dy
        let notches = Int(scrolled / Self.pointsPerNotch)
        guard notches != 0 else { return [] }
        scrolled -= Double(notches) * Self.pointsPerNotch
        let key = notches > 0 ? VirtualKey.wheelDown : VirtualKey.wheelUp
        return Array(repeating: [ArtemisInput.key(key, down: true), .key(key, down: false)], count: abs(notches)).flatMap { $0 }
    }

    /// Lets go of everything still held, for when the game stops getting input.
    mutating func releaseAll() -> [ArtemisInput] {
        let releases = held.keys.map { Self.input($0, down: false) }
        held = [:]
        scrolled = 0
        return releases
    }

    private mutating func hold(_ key: Int32, _ pressed: Bool) -> [ArtemisInput] {
        let count = held[key, default: 0]
        guard pressed || count > 0 else { return [] }
        held[key] = pressed ? count + 1 : (count == 1 ? nil : count - 1)
        return (pressed ? count == 0 : count == 1) ? [Self.input(key, down: pressed)] : []
    }

    private static func input(_ key: Int32, down: Bool) -> ArtemisInput {
        key == VirtualKey.leftButton || key == VirtualKey.rightButton ? .click(key, down: down) : .key(key, down: down)
    }
}
