import ControllerUI
import Foundation
import Security

/// The user's API keys. Sources without keys are skipped.
enum Credential: String, CaseIterable {
    case steamGridDBKey
    case igdbClientID
    case igdbClientSecret
}

protocol CredentialStore {
    func read(_ credential: Credential) -> String?
    /// Stores the value, or deletes it when `value` is nil.
    func write(_ credential: Credential, _ value: String?) throws
}

struct KeychainError: LocalizedError {
    var status: OSStatus
    var errorDescription: String? {
        "The Keychain refused the change: \(SecCopyErrorMessageString(status, nil) as String? ?? "status \(status)")."
    }
}

/// Generic passwords under one service name, readable after first unlock so background refreshes can use them.
struct KeychainCredentials: CredentialStore {
    private let service = KeychainService.named("com.chronostriker1.vndegen.metadata")

    private func item(_ credential: Credential) -> KeychainItem {
        KeychainItem(service: service, account: credential.rawValue, accessible: kSecAttrAccessibleAfterFirstUnlock)
    }

    func read(_ credential: Credential) -> String? {
        guard let data = (try? item(credential).read()) ?? nil else { return nil }
        return String(data: data, encoding: .utf8)
    }

    func write(_ credential: Credential, _ value: String?) throws {
        let entry = item(credential)
        do {
            try entry.delete()
            if let value { try entry.add(Data(value.utf8)) }
        } catch {
            throw KeychainError(status: error.status)
        }
    }
}
