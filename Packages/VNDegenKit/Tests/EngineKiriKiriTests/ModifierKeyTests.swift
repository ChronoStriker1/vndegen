#if os(macOS)
import AppKit
import Testing
@testable import EngineKiriKiri

private let leftShift: UInt16 = 0x38, rightShift: UInt16 = 0x3C, leftCommand: UInt16 = 0x37, rightControl: UInt16 = 0x3E
private let leftOption: UInt16 = 0x3A, capsLock: UInt16 = 0x39

@MainActor private func change(_ view: NSView, _ keyCode: UInt16, flags: UInt) throws {
    let event = try #require(NSEvent.keyEvent(with: .flagsChanged, location: .zero, modifierFlags: NSEvent.ModifierFlags(rawValue: flags),
                                              timestamp: 0, windowNumber: 0, context: nil, characters: "", charactersIgnoringModifiers: "",
                                              isARepeat: false, keyCode: keyCode))
    view.flagsChanged(with: event)
}

private struct Key: Equatable {
    let code: Int32
    let pressed: Bool
}

@MainActor @Test func theHostViewReportsModifiersAsTheFlagsSayAndNeverInverts() throws {
    let view = KiriKiriHostView()
    var keys: [Key] = []
    view.onKey = { code, pressed, _ in keys.append(Key(code: code, pressed: pressed)) }

    try change(view, leftShift, flags: 0x100)
    #expect(keys == [])
    try change(view, leftShift, flags: 0x20102)
    try change(view, leftShift, flags: 0x100)
    #expect(keys == [Key(code: 225, pressed: true), Key(code: 225, pressed: false)])

    keys = []
    try change(view, leftShift, flags: 0x20102)
    try change(view, rightShift, flags: 0x20106)
    try change(view, leftShift, flags: 0x20104)
    try change(view, rightShift, flags: 0x100)
    #expect(keys == [Key(code: 225, pressed: true), Key(code: 229, pressed: true), Key(code: 225, pressed: false),
                     Key(code: 229, pressed: false)])

    keys = []
    try change(view, leftOption, flags: 0x80120)
    try change(view, leftShift, flags: 0x20102)
    #expect(keys == [Key(code: 226, pressed: true), Key(code: 225, pressed: true), Key(code: 226, pressed: false)])
    try change(view, leftShift, flags: 0x100)

    keys = []
    try change(view, leftCommand, flags: 0x100108)
    try change(view, leftCommand, flags: 0x100)
    #expect(keys == [Key(code: 227, pressed: true), Key(code: 227, pressed: false)])

    keys = []
    try change(view, capsLock, flags: 0x10100)
    #expect(keys == [])
}

@MainActor @Test func theHostViewReleasesHeldModifiersWhenItLosesTheKeyboard() throws {
    let view = KiriKiriHostView()
    var keys: [Key] = []
    view.onKey = { code, pressed, _ in keys.append(Key(code: code, pressed: pressed)) }

    try change(view, rightControl, flags: 0x42100)
    #expect(view.resignFirstResponder())
    #expect(keys == [Key(code: 228, pressed: true), Key(code: 228, pressed: false)])
    try change(view, rightControl, flags: 0x100)
    #expect(keys.count == 2)

    let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 320, height: 240), styleMask: [.titled], backing: .buffered, defer: true)
    window.isReleasedWhenClosed = false
    window.contentView = view
    let other = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 320, height: 240), styleMask: [.titled], backing: .buffered, defer: true)
    other.isReleasedWhenClosed = false
    keys = []
    try change(view, leftShift, flags: 0x20102)
    NotificationCenter.default.post(name: NSWindow.didResignKeyNotification, object: other)
    #expect(keys == [Key(code: 225, pressed: true)])
    NotificationCenter.default.post(name: NSWindow.didResignKeyNotification, object: window)
    #expect(keys == [Key(code: 225, pressed: true), Key(code: 225, pressed: false)])
    window.contentView = nil
}
#endif
