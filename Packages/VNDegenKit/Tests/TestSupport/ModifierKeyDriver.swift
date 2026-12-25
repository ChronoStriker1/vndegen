#if os(macOS)
import AppKit

public struct ModifierKeyEvent: Equatable, Sendable {
    public let code: Int
    public let pressed: Bool

    public init(_ code: Int, _ pressed: Bool) {
        self.code = code
        self.pressed = pressed
    }
}

public struct ModifierKeyReport: Equatable, Sendable {
    public let strayRelease: [ModifierKeyEvent]
    public let pressRelease: [ModifierKeyEvent]
    public let bothShifts: [ModifierKeyEvent]
    public let missedOption: [ModifierKeyEvent]
    public let command: [ModifierKeyEvent]
    public let capsLock: [ModifierKeyEvent]

    public static func expected(leftShift: Int, rightShift: Int, leftOption: Int, leftCommand: Int?) -> ModifierKeyReport {
        ModifierKeyReport(
            strayRelease: [],
            pressRelease: [.init(leftShift, true), .init(leftShift, false)],
            bothShifts: rightShift == leftShift
                ? [.init(leftShift, true), .init(leftShift, false)]
                : [.init(leftShift, true), .init(rightShift, true), .init(leftShift, false), .init(rightShift, false)],
            missedOption: [.init(leftOption, true), .init(leftShift, true), .init(leftOption, false)],
            command: leftCommand.map { [.init($0, true), .init($0, false)] } ?? [],
            capsLock: []
        )
    }
}

public struct ModifierKeyFocusReport: Equatable, Sendable {
    public let resigned: Bool
    public let afterResign: [ModifierKeyEvent]
    public let afterStaleRelease: [ModifierKeyEvent]
    public let afterOtherWindowResign: [ModifierKeyEvent]
    public let afterOwnWindowResign: [ModifierKeyEvent]

    public static func expected(rightControl: Int, leftShift: Int) -> ModifierKeyFocusReport {
        let control = [ModifierKeyEvent(rightControl, true), ModifierKeyEvent(rightControl, false)]
        return ModifierKeyFocusReport(
            resigned: true,
            afterResign: control,
            afterStaleRelease: control,
            afterOtherWindowResign: [.init(leftShift, true)],
            afterOwnWindowResign: [.init(leftShift, true), .init(leftShift, false)]
        )
    }
}

@MainActor public enum ModifierKeyDriver {
    public enum Failure: Error { case noEvent }

    private static let leftShift: UInt16 = 0x38
    private static let rightShift: UInt16 = 0x3C
    private static let leftCommand: UInt16 = 0x37
    private static let rightControl: UInt16 = 0x3E
    private static let leftOption: UInt16 = 0x3A
    private static let capsLock: UInt16 = 0x39

    public static func change(_ view: NSView, _ keyCode: UInt16, flags: UInt) throws {
        guard let event = NSEvent.keyEvent(
            with: .flagsChanged, location: .zero, modifierFlags: NSEvent.ModifierFlags(rawValue: flags),
            timestamp: 0, windowNumber: 0, context: nil, characters: "", charactersIgnoringModifiers: "",
            isARepeat: false, keyCode: keyCode
        ) else { throw Failure.noEvent }
        view.flagsChanged(with: event)
    }

    public static func runChanges(_ view: NSView, drain: () -> [ModifierKeyEvent]) throws -> ModifierKeyReport {
        try change(view, leftShift, flags: 0x100)
        let strayRelease = drain()
        try change(view, leftShift, flags: 0x20102)
        try change(view, leftShift, flags: 0x100)
        let pressRelease = drain()

        try change(view, leftShift, flags: 0x20102)
        try change(view, rightShift, flags: 0x20106)
        try change(view, leftShift, flags: 0x20104)
        try change(view, rightShift, flags: 0x100)
        let bothShifts = drain()

        try change(view, leftOption, flags: 0x80120)
        try change(view, leftShift, flags: 0x20102)
        let missedOption = drain()
        try change(view, leftShift, flags: 0x100)
        _ = drain()

        try change(view, leftCommand, flags: 0x100108)
        try change(view, leftCommand, flags: 0x100)
        let command = drain()

        try change(view, capsLock, flags: 0x10100)
        let capsLock = drain()

        return ModifierKeyReport(
            strayRelease: strayRelease, pressRelease: pressRelease, bothShifts: bothShifts,
            missedOption: missedOption, command: command, capsLock: capsLock
        )
    }

    public static func runFocusLoss(
        _ view: NSView,
        read: () -> [ModifierKeyEvent],
        clear: () -> Void
    ) throws -> ModifierKeyFocusReport {
        try change(view, rightControl, flags: 0x42100)
        let resigned = view.resignFirstResponder()
        let afterResign = read()
        try change(view, rightControl, flags: 0x100)
        let afterStaleRelease = read()

        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 320, height: 240), styleMask: [.titled], backing: .buffered, defer: true)
        window.isReleasedWhenClosed = false
        window.contentView = view
        let other = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 320, height: 240), styleMask: [.titled], backing: .buffered, defer: true)
        other.isReleasedWhenClosed = false
        clear()
        try change(view, leftShift, flags: 0x20102)
        NotificationCenter.default.post(name: NSWindow.didResignKeyNotification, object: other)
        let afterOtherWindowResign = read()
        NotificationCenter.default.post(name: NSWindow.didResignKeyNotification, object: window)
        let afterOwnWindowResign = read()
        window.contentView = nil

        return ModifierKeyFocusReport(
            resigned: resigned, afterResign: afterResign, afterStaleRelease: afterStaleRelease,
            afterOtherWindowResign: afterOtherWindowResign, afterOwnWindowResign: afterOwnWindowResign
        )
    }
}
#endif
