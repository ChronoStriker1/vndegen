#if os(macOS)
import TestSupport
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

@MainActor @Test func theFrameViewReportsModifiersAsTheFlagsSayAndNeverInverts() throws {
    let view = FrameView()
    var keys: [ModifierKeyEvent] = []
    view.onKey = { usage, pressed, _ in keys.append(ModifierKeyEvent(usage, pressed)) }
    let report = try ModifierKeyDriver.runChanges(view) { defer { keys = [] }; return keys }
    #expect(report == .expected(leftShift: 225, rightShift: 229, leftOption: 226, leftCommand: 227))
}

@MainActor @Test func theFrameViewReleasesHeldModifiersWhenItLosesTheKeyboard() throws {
    let view = FrameView()
    var keys: [ModifierKeyEvent] = []
    view.onKey = { usage, pressed, _ in keys.append(ModifierKeyEvent(usage, pressed)) }
    let report = try ModifierKeyDriver.runFocusLoss(view, read: { keys }, clear: { keys = [] })
    #expect(report == .expected(rightControl: 228, leftShift: 225))
}
#endif
