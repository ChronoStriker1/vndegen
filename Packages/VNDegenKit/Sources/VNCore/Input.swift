import CoreGraphics

/// Engine-neutral controls. The hub's screens navigate with these, and engines without gamepad support map each one to
/// their own keys (RPG Maker: confirm is Enter, cancel is Escape, and so on).
public enum VirtualButton: String, CaseIterable, Codable, Sendable {
    case up, down, left, right
    case confirm, cancel, menu, dash
    case pageUp, pageDown
    /// Opens the VNDegen in-game overlay (resume, quit to hub). Never forwarded to engines.
    case hub
}

public struct PointerEvent: Sendable, Equatable {
    public enum Phase: Sendable { case began, moved, ended, cancelled }
    public enum Button: String, Codable, Sendable { case primary, secondary }

    public var phase: Phase
    /// Position in the session view, normalized so (0, 0) is top left and (1, 1) is bottom right.
    public var location: CGPoint
    public var button: Button

    public init(phase: Phase, location: CGPoint, button: Button = .primary) {
        self.phase = phase
        self.location = location
        self.button = button
    }
}

public enum ControllerEvent: Sendable, Equatable {
    case button(VirtualButton, pressed: Bool)
    case pointer(PointerEvent)
    case scroll(dy: Double)
    /// A keyboard key the player bound to a button, delivered to the engine as that key.
    case key(KeyboardKey, pressed: Bool)
    /// A mouse button the player bound to a button. It clicks wherever the pointer last was.
    case click(PointerEvent.Button, pressed: Bool)
    /// An Xbox controller button, which games that read a gamepad see as one. Engines without gamepad support turn it
    /// into their own keys, through `ControlInput.virtualButton`.
    case gamepad(ControlInput, pressed: Bool)
}

public enum VirtualKey {
    public static let leftButton: Int32 = 1
    public static let rightButton: Int32 = 2
    public static let backspace: Int32 = 8
    public static let tab: Int32 = 9
    public static let `return`: Int32 = 13
    public static let shift: Int32 = 16
    public static let control: Int32 = 17
    public static let alt: Int32 = 18
    public static let escape: Int32 = 27
    public static let space: Int32 = 32
    public static let pageUp: Int32 = 33
    public static let pageDown: Int32 = 34
    public static let end: Int32 = 35
    public static let home: Int32 = 36
    public static let left: Int32 = 37
    public static let up: Int32 = 38
    public static let right: Int32 = 39
    public static let down: Int32 = 40
    public static let insert: Int32 = 45
    public static let delete: Int32 = 46

    public static func mouse(_ button: PointerEvent.Button) -> Int32 { button == .primary ? leftButton : rightButton }

    public static func forUsage(_ usage: Int) -> Int32? {
        switch usage {
        case 4...29: Int32(65 + usage - 4)
        case 30...38: Int32(49 + usage - 30)
        case 39: 48
        case 40, 88: `return`
        case 41: escape
        case 42: backspace
        case 43: tab
        case 44: space
        case 58...69: Int32(112 + usage - 58)
        case 73: insert
        case 74: home
        case 75: pageUp
        case 76: delete
        case 77: end
        case 78: pageDown
        case 79: right
        case 80: left
        case 81: down
        case 82: up
        case 89...97: Int32(97 + usage - 89)
        case 98: 96
        case 84: 111
        case 85: 106
        case 86: 109
        case 87: 107
        case 99: 110
        case 224, 228: control
        case 225, 229: shift
        case 226, 230: alt
        default: nil
        }
    }
}

extension KeyboardKey {
    public var virtualKey: Int32? { (1...255).contains(keyCode) ? Int32(keyCode) : nil }

    public var hidUsage: Int? { Self.hidUsage(code: code) }

    public static func hidUsage(code: String) -> Int? {
        if code.hasPrefix("Key"), code.count == 4, let letter = code.last?.asciiValue, (65...90).contains(letter) {
            return 4 + Int(letter - 65)
        }
        if code.hasPrefix("Digit"), code.count == 6, let digit = code.last?.wholeNumberValue {
            return digit == 0 ? 39 : 29 + digit
        }
        if code.hasPrefix("Numpad"), code.count == 7, let digit = code.last?.wholeNumberValue {
            return digit == 0 ? 98 : 88 + digit
        }
        if code.hasPrefix("F"), let number = Int(code.dropFirst()), (1...12).contains(number) { return 57 + number }
        return namedHIDUsages[code]
    }

    private static let namedHIDUsages: [String: Int] = [
        "Enter": 40, "Escape": 41, "Backspace": 42, "Tab": 43, "Space": 44, "Minus": 45, "Equal": 46,
        "BracketLeft": 47, "BracketRight": 48, "Backslash": 49, "Semicolon": 51, "Quote": 52, "Backquote": 53,
        "Comma": 54, "Period": 55, "Slash": 56, "CapsLock": 57, "Insert": 73, "Home": 74, "PageUp": 75, "Delete": 76,
        "End": 77, "PageDown": 78, "ArrowRight": 79, "ArrowLeft": 80, "ArrowDown": 81, "ArrowUp": 82,
        "NumpadEnter": 88, "ControlLeft": 224, "ShiftLeft": 225, "AltLeft": 226, "MetaLeft": 227,
        "ControlRight": 228, "ShiftRight": 229, "AltRight": 230, "MetaRight": 231,
    ]
}
