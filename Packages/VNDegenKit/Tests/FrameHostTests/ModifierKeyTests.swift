#if os(macOS)
import AppKit
import Testing
@testable import FrameHost

private let leftShift: UInt16 = 0x38, rightShift: UInt16 = 0x3C, leftCommand: UInt16 = 0x37, rightControl: UInt16 = 0x3E
private let leftOption: UInt16 = 0x3A, capsLock: UInt16 = 0x39

@Test func modifierStateComesFromTheEventsFlags() {
    #expect(MacKeyCodes.heldModifiers([], after: leftShift, flags: 0x20102) == [leftShift])
    #expect(MacKeyCodes.heldModifiers([leftShift], after: rightShift, flags: 0x20106) == [leftShift, rightShift])
    #expect(MacKeyCodes.heldModifiers([leftShift, rightShift], after: leftShift, flags: 0x20104) == [rightShift])
    #expect(MacKeyCodes.heldModifiers([rightShift], after: rightShift, flags: 0x100) == [])
    #expect(MacKeyCodes.heldModifiers([], after: rightControl, flags: 0x42100) == [rightControl])
    #expect(MacKeyCodes.heldModifiers([], after: leftOption, flags: 0x80120) == [leftOption])
    #expect(MacKeyCodes.heldModifiers([], after: leftCommand, flags: 0x100108) == [leftCommand])
}

@Test func aModifierReleasedWithoutItsPressStaysUp() {
    #expect(MacKeyCodes.heldModifiers([], after: leftShift, flags: 0x100) == [])
    #expect(MacKeyCodes.heldModifiers([], after: leftCommand, flags: 0x20102) == [])
}

@Test func aModifierWhoseReleaseWasMissedComesUpWithTheNextChange() {
    #expect(MacKeyCodes.heldModifiers([leftCommand], after: leftShift, flags: 0x20102) == [leftShift])
    #expect(MacKeyCodes.heldModifiers([leftCommand, leftShift], after: capsLock, flags: 0x10100) == [])
}

@Test func flagsWithoutASideFallBackToTheModifierItself() {
    #expect(MacKeyCodes.heldModifiers([], after: leftShift, flags: 0x20000) == [leftShift])
    #expect(MacKeyCodes.heldModifiers([leftShift], after: rightShift, flags: 0x20000) == [leftShift, rightShift])
    #expect(MacKeyCodes.heldModifiers([leftShift, rightShift], after: leftShift, flags: 0x20000) == [rightShift])
    #expect(MacKeyCodes.heldModifiers([leftShift, rightShift], after: leftShift, flags: 0) == [])
}

@Test func capsLockIsNotAHeldModifier() {
    #expect(MacKeyCodes.heldModifiers([], after: capsLock, flags: 0x10100) == [])
}

@MainActor private func change(_ view: FrameView, _ keyCode: UInt16, flags: UInt) throws {
    let event = try #require(NSEvent.keyEvent(with: .flagsChanged, location: .zero, modifierFlags: NSEvent.ModifierFlags(rawValue: flags),
                                              timestamp: 0, windowNumber: 0, context: nil, characters: "", charactersIgnoringModifiers: "",
                                              isARepeat: false, keyCode: keyCode))
    view.flagsChanged(with: event)
}

private struct Key: Equatable {
    let usage: Int
    let pressed: Bool
}

@MainActor @Test func theFrameViewReportsModifiersAsTheFlagsSayAndNeverInverts() throws {
    let view = FrameView()
    var keys: [Key] = []
    view.onKey = { usage, pressed, _ in keys.append(Key(usage: usage, pressed: pressed)) }

    try change(view, leftShift, flags: 0x100)
    #expect(keys == [])
    try change(view, leftShift, flags: 0x20102)
    try change(view, leftShift, flags: 0x100)
    #expect(keys == [Key(usage: 225, pressed: true), Key(usage: 225, pressed: false)])

    keys = []
    try change(view, leftShift, flags: 0x20102)
    try change(view, rightShift, flags: 0x20106)
    try change(view, leftShift, flags: 0x20104)
    try change(view, rightShift, flags: 0x100)
    #expect(keys == [Key(usage: 225, pressed: true), Key(usage: 229, pressed: true), Key(usage: 225, pressed: false),
                     Key(usage: 229, pressed: false)])

    keys = []
    try change(view, leftCommand, flags: 0x100108)
    try change(view, leftShift, flags: 0x20102)
    #expect(keys == [Key(usage: 227, pressed: true), Key(usage: 227, pressed: false), Key(usage: 225, pressed: true)])
    try change(view, leftShift, flags: 0x100)

    keys = []
    try change(view, capsLock, flags: 0x10100)
    #expect(keys == [])
}

@MainActor @Test func theFrameViewReleasesHeldModifiersWhenItLosesTheKeyboard() throws {
    let view = FrameView()
    var keys: [Key] = []
    view.onKey = { usage, pressed, _ in keys.append(Key(usage: usage, pressed: pressed)) }

    try change(view, leftCommand, flags: 0x100108)
    #expect(view.resignFirstResponder())
    #expect(keys == [Key(usage: 227, pressed: true), Key(usage: 227, pressed: false)])
    try change(view, leftCommand, flags: 0x100)
    #expect(keys.count == 2)

    let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 320, height: 240), styleMask: [.titled], backing: .buffered, defer: true)
    window.isReleasedWhenClosed = false
    window.contentView = view
    keys = []
    try change(view, rightControl, flags: 0x42100)
    NotificationCenter.default.post(name: NSWindow.didResignKeyNotification, object: window)
    #expect(keys == [Key(usage: 228, pressed: true), Key(usage: 228, pressed: false)])
    window.contentView = nil
}
#endif
