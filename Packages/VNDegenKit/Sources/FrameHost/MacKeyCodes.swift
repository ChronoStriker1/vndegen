nonisolated public enum MacKeyCodes {
    public static func hidUsage(_ keyCode: UInt16) -> Int? { hidUsages[keyCode] }

    static let hidUsages: [UInt16: Int] = [
        0x00: 4, 0x0B: 5, 0x08: 6, 0x02: 7, 0x0E: 8, 0x03: 9, 0x05: 10, 0x04: 11, 0x22: 12, 0x26: 13, 0x28: 14,
        0x25: 15, 0x2E: 16, 0x2D: 17, 0x1F: 18, 0x23: 19, 0x0C: 20, 0x0F: 21, 0x01: 22, 0x11: 23, 0x20: 24, 0x09: 25,
        0x0D: 26, 0x07: 27, 0x10: 28, 0x06: 29, // A to Z
        0x12: 30, 0x13: 31, 0x14: 32, 0x15: 33, 0x17: 34, 0x16: 35, 0x1A: 36, 0x1C: 37, 0x19: 38, 0x1D: 39, // 1 to 0
        0x24: 40, 0x35: 41, 0x33: 42, 0x30: 43, 0x31: 44, // Return, Escape, Delete, Tab, Space
        // - = [ ] \ ; ' ` , . / and the ISO key beside the left Shift
        0x1B: 45, 0x18: 46, 0x21: 47, 0x1E: 48, 0x2A: 49, 0x29: 51, 0x27: 52, 0x32: 53, 0x2B: 54, 0x2F: 55, 0x2C: 56,
        0x0A: 100,
        0x39: 57, // Caps Lock
        0x7A: 58, 0x78: 59, 0x63: 60, 0x76: 61, 0x60: 62, 0x61: 63, 0x62: 64, 0x64: 65, 0x65: 66, 0x6D: 67, 0x67: 68,
        0x6F: 69, // F1 to F12
        0x72: 73, 0x73: 74, 0x74: 75, 0x75: 76, 0x77: 77, 0x79: 78, // Help as Insert, Home, Page Up, forward delete, End, Page Down
        0x7C: 79, 0x7B: 80, 0x7D: 81, 0x7E: 82, // arrows
        0x47: 83, 0x4B: 84, 0x43: 85, 0x4E: 86, 0x45: 87, 0x4C: 88, 0x53: 89, 0x54: 90, 0x55: 91, 0x56: 92, 0x57: 93,
        0x58: 94, 0x59: 95, 0x5B: 96, 0x5C: 97, 0x52: 98, 0x41: 99, 0x51: 103, // keypad
        0x3B: 224, 0x38: 225, 0x3A: 226, 0x37: 227, 0x3E: 228, 0x3C: 229, 0x3D: 230, 0x36: 231, // modifiers, left then right
    ]
}

#if os(macOS)
import IOKit.hidsystem

nonisolated extension MacKeyCodes {
    public static func heldModifiers(_ held: Set<UInt16>, after keyCode: UInt16, flags: UInt) -> Set<UInt16> {
        var next = held.filter { modifierIsDown($0, flags: flags) ?? true }
        guard modifiers[keyCode] != nil else { return next }
        if modifierIsDown(keyCode, flags: flags) ?? !held.contains(keyCode) {
            next.insert(keyCode)
        } else {
            next.remove(keyCode)
        }
        return next
    }

    static func modifierIsDown(_ keyCode: UInt16, flags: UInt) -> Bool? {
        guard let modifier = modifiers[keyCode], flags & modifier.either != 0 else { return false }
        guard flags & modifier.sides != 0 else { return nil }
        return flags & modifier.side != 0
    }

    nonisolated private struct Modifier {
        let side: UInt
        let sides: UInt
        let either: UInt

        init(_ side: Int32, _ other: Int32, _ either: Int32) {
            self.side = UInt(side)
            sides = UInt(side | other)
            self.either = UInt(either)
        }
    }

    private static let modifiers: [UInt16: Modifier] = [
        0x3B: Modifier(NX_DEVICELCTLKEYMASK, NX_DEVICERCTLKEYMASK, NX_CONTROLMASK),
        0x3E: Modifier(NX_DEVICERCTLKEYMASK, NX_DEVICELCTLKEYMASK, NX_CONTROLMASK),
        0x38: Modifier(NX_DEVICELSHIFTKEYMASK, NX_DEVICERSHIFTKEYMASK, NX_SHIFTMASK),
        0x3C: Modifier(NX_DEVICERSHIFTKEYMASK, NX_DEVICELSHIFTKEYMASK, NX_SHIFTMASK),
        0x3A: Modifier(NX_DEVICELALTKEYMASK, NX_DEVICERALTKEYMASK, NX_ALTERNATEMASK),
        0x3D: Modifier(NX_DEVICERALTKEYMASK, NX_DEVICELALTKEYMASK, NX_ALTERNATEMASK),
        0x37: Modifier(NX_DEVICELCMDKEYMASK, NX_DEVICERCMDKEYMASK, NX_COMMANDMASK),
        0x36: Modifier(NX_DEVICERCMDKEYMASK, NX_DEVICELCMDKEYMASK, NX_COMMANDMASK),
    ]
}
#endif
