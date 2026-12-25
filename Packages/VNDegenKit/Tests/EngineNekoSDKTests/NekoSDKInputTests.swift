import Testing
import VNCore
@testable import EngineNekoSDK

@Suite struct NekoSDKInputTests {
    @Test func boundKeyCodesMapToSupportedHIDUsages() {
        #expect(NekoSDKSession.hidUsage(forKeyCode: 13) == 40)
        #expect(NekoSDKSession.hidUsage(forKeyCode: 17) == 224)
        #expect(NekoSDKSession.hidUsage(forKeyCode: 27) == 41)
        #expect(NekoSDKSession.hidUsage(forKeyCode: 32) == 44)
        #expect(NekoSDKSession.hidUsage(forKeyCode: 33) == 75)
        #expect(NekoSDKSession.hidUsage(forKeyCode: 34) == 78)
        #expect(NekoSDKSession.hidUsage(forKeyCode: 37) == 80)
        #expect(NekoSDKSession.hidUsage(forKeyCode: 38) == 82)
        #expect(NekoSDKSession.hidUsage(forKeyCode: 39) == 79)
        #expect(NekoSDKSession.hidUsage(forKeyCode: 40) == 81)
        #expect(NekoSDKSession.hidUsage(forKeyCode: 65) == nil)
    }

    @Test func repeatedHostKeyDownEventsAreDroppedUntilKeyUp() {
        var held: Set<Int> = []
        #expect(NekoSDKSession.acceptHostKey(41, pressed: true, held: &held))
        #expect(!NekoSDKSession.acceptHostKey(41, pressed: true, held: &held))
        #expect(!NekoSDKSession.acceptHostKey(41, pressed: true, held: &held))
        #expect(NekoSDKSession.acceptHostKey(41, pressed: false, held: &held))
        #expect(!NekoSDKSession.acceptHostKey(41, pressed: false, held: &held))
        #expect(NekoSDKSession.acceptHostKey(41, pressed: true, held: &held))
    }
}
