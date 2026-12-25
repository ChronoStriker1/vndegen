#if os(macOS)
import TestSupport
import Testing
@testable import EngineGodot

@MainActor @Test func theHostViewReportsModifiersAsTheFlagsSayAndNeverInverts() throws {
    let view = GodotHostView()
    var keys: [ModifierKeyEvent] = []
    view.onKey = { code, pressed, _ in keys.append(ModifierKeyEvent(code, pressed)) }
    let report = try ModifierKeyDriver.runChanges(view) { defer { keys = [] }; return keys }
    #expect(report == .expected(leftShift: 225, rightShift: 229, leftOption: 226, leftCommand: 227))
}

@MainActor @Test func theHostViewReleasesHeldModifiersWhenItLosesTheKeyboard() throws {
    let view = GodotHostView()
    var keys: [ModifierKeyEvent] = []
    view.onKey = { code, pressed, _ in keys.append(ModifierKeyEvent(code, pressed)) }
    let report = try ModifierKeyDriver.runFocusLoss(view, read: { keys }, clear: { keys = [] })
    #expect(report == .expected(rightControl: 228, leftShift: 225))
}
#endif
