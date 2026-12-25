import Foundation
import Security

/// Names the Keychain services VNDegen keeps its secrets under: the hidden games' passcode, API keys, and the save
/// share's password. A DEBUG run with `-libraryRoot` sets `testSuffix` first thing at launch, as it moves its settings to
/// a suite of their own, so a test run never reads or changes the installed app's items. Empty otherwise.
nonisolated public enum KeychainService {
    nonisolated(unsafe) public static var testSuffix = ""

    public static func named(_ base: String) -> String { base + testSuffix }
}

nonisolated public struct KeychainItem: Sendable {
    public struct StatusError: Error, Sendable {
        public let status: OSStatus
    }

    public let service: String
    public let account: String
    private let accessible: String

    public init(service: String, account: String, accessible: CFString = kSecAttrAccessibleWhenUnlockedThisDeviceOnly) {
        self.service = service
        self.account = account
        self.accessible = accessible as String
    }

    private var query: [String: Any] {
        [kSecClass as String: kSecClassGenericPassword, kSecAttrService as String: service, kSecAttrAccount as String: account]
    }

    public func read() throws(StatusError) -> Data? {
        var lookup = query
        lookup[kSecReturnData as String] = true
        lookup[kSecMatchLimit as String] = kSecMatchLimitOne
        var result: CFTypeRef?
        let status = SecItemCopyMatching(lookup as CFDictionary, &result)
        if status == errSecItemNotFound { return nil }
        guard status == errSecSuccess, let data = result as? Data else { throw StatusError(status: status) }
        return data
    }

    public func add(_ data: Data) throws(StatusError) {
        var item = query
        item[kSecValueData as String] = data
        item[kSecAttrAccessible as String] = accessible
        let status = SecItemAdd(item as CFDictionary, nil)
        guard status == errSecSuccess else { throw StatusError(status: status) }
    }

    /// Updates in place when the item exists, so a failed write never loses the old value.
    public func write(_ data: Data) -> Bool {
        let values: [String: Any] = [
            kSecValueData as String: data,
            kSecAttrAccessible as String: accessible,
        ]
        let status = SecItemUpdate(query as CFDictionary, values as CFDictionary)
        guard status == errSecItemNotFound else { return status == errSecSuccess }
        return SecItemAdd(query.merging(values) { $1 } as CFDictionary, nil) == errSecSuccess
    }

    public func delete() throws(StatusError) {
        let status = SecItemDelete(query as CFDictionary)
        guard status == errSecSuccess || status == errSecItemNotFound else { throw StatusError(status: status) }
    }
}
