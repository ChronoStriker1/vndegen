import Foundation
import Security
import TestSupport
import Testing
import VNCore
@testable import Lock

private var keychainAvailable: Bool {
    let query: [String: Any] = [
        kSecClass as String: kSecClassGenericPassword,
        kSecAttrService as String: "vndegen-tests-probe-\(UUID().uuidString)",
        kSecAttrAccount as String: "probe",
    ]
    let item = query.merging([
        kSecValueData as String: Data([1]),
        kSecAttrAccessible as String: kSecAttrAccessibleWhenUnlockedThisDeviceOnly,
    ]) { $1 }
    guard SecItemAdd(item as CFDictionary, nil) == errSecSuccess else { return false }
    SecItemDelete(query as CFDictionary)
    return true
}

@MainActor
@Test(.enabled(if: keychainAvailable))
func aControllerSetsAPasscodeFromTheHiddenGamesPage() {
    let lock = LockService(keychainService: "vndegen-tests-\(UUID().uuidString)", defaults: TestFolders.defaults("lock-settings"))
    defer { lock.setPasscode(nil) }
    let model = LockSettingsModel(lock: lock)
    #expect(model.rows.first == [.setPasscode])
    model.entry = PasscodeEntry(flow: PasscodeFlow(.create))
    // 1111 and Enter, a new passcode of any length from 4 to 8.
    for button: VirtualButton in [.confirm, .confirm, .confirm, .confirm, .down, .down, .down, .right, .right, .confirm] {
        #expect(model.handle(button))
    }
    #expect(model.entry?.flow?.step == .confirm("1111"))
    // Back to 1, and the fourth digit of the confirmation submits it.
    for button: VirtualButton in [.up, .up, .up, .left, .left, .confirm, .confirm, .confirm, .confirm] { _ = model.handle(button) }
    #expect(model.entry == nil)
    #expect(lock.hasPasscode)
    #expect(model.rows.first == [.changePasscode])
}

@MainActor
@Test func cancelDeletesADigitThenClosesThePasscodeSheetThenLeavesThePage() {
    let lock = LockService(keychainService: "vndegen-tests-\(UUID().uuidString)", defaults: TestFolders.defaults("lock-settings"))
    defer { lock.setPasscode(nil) }
    let model = LockSettingsModel(lock: lock)
    model.entry = PasscodeEntry(flow: PasscodeFlow(.create))
    #expect(model.handle(.confirm))
    #expect(model.entry?.digits == "1")
    #expect(model.handle(.cancel))
    #expect(model.entry?.digits == "")
    #expect(model.handle(.cancel))
    #expect(model.entry == nil)
    // With no sheet up, cancel is the host's, which closes the page.
    #expect(!model.handle(.cancel))
}
