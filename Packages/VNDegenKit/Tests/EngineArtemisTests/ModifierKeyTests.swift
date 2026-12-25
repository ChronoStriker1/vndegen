#if os(macOS)
import TestSupport
import Testing
@testable import EngineArtemis

@MainActor @Test func theHostViewReportsModifiersAsTheFlagsSayAndNeverInverts() throws {
    let view = ArtemisHostView()
    var keys: [ModifierKeyEvent] = []
    view.onKey = { code, pressed, _ in keys.append(ModifierKeyEvent(Int(code), pressed)) }
    let report = try ModifierKeyDriver.runChanges(view) { defer { keys = [] }; return keys }
    #expect(report == .expected(leftShift: 16, rightShift: 16, leftOption: 18, leftCommand: nil))
}

@MainActor @Test func theHostViewReleasesHeldModifiersWhenItLosesTheKeyboard() throws {
    let view = ArtemisHostView()
    var keys: [ModifierKeyEvent] = []
    view.onKey = { code, pressed, _ in keys.append(ModifierKeyEvent(Int(code), pressed)) }
    let report = try ModifierKeyDriver.runFocusLoss(view, read: { keys }, clear: { keys = [] })
    #expect(report == .expected(rightControl: 17, leftShift: 16))
}
#endif
