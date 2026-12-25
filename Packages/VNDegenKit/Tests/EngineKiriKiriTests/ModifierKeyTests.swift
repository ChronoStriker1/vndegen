#if os(macOS)
import TestSupport
import Testing
@testable import EngineKiriKiri

@MainActor @Test func theHostViewReportsModifiersAsTheFlagsSayAndNeverInverts() throws {
    let view = KiriKiriHostView()
    var keys: [ModifierKeyEvent] = []
    view.onKey = { code, pressed, _ in keys.append(ModifierKeyEvent(Int(code), pressed)) }
    let report = try ModifierKeyDriver.runChanges(view) { defer { keys = [] }; return keys }
    #expect(report == .expected(leftShift: 225, rightShift: 229, leftOption: 226, leftCommand: 227))
}

@MainActor @Test func theHostViewReleasesHeldModifiersWhenItLosesTheKeyboard() throws {
    let view = KiriKiriHostView()
    var keys: [ModifierKeyEvent] = []
    view.onKey = { code, pressed, _ in keys.append(ModifierKeyEvent(Int(code), pressed)) }
    let report = try ModifierKeyDriver.runFocusLoss(view, read: { keys }, clear: { keys = [] })
    #expect(report == .expected(rightControl: 228, leftShift: 225))
}
#endif
