import Testing
@testable import EngineYuRIS

@Suite struct YuRISInputTests {
    @Test func navigationAndEditHIDUsagesMapToVirtualKeys() {
        #expect(YuRISInputRouter.virtualKey(hidUsage: 73) == 0x2d)
        #expect(YuRISInputRouter.virtualKey(hidUsage: 74) == 0x24)
        #expect(YuRISInputRouter.virtualKey(hidUsage: 75) == 0x21)
        #expect(YuRISInputRouter.virtualKey(hidUsage: 76) == 0x2e)
        #expect(YuRISInputRouter.virtualKey(hidUsage: 77) == 0x23)
        #expect(YuRISInputRouter.virtualKey(hidUsage: 78) == 0x22)

        var router = YuRISInputRouter()
        #expect(router.hostKey(hidUsage: 75, pressed: true) == [.key(0x21, down: true)])
        #expect(router.hostKey(hidUsage: 75, pressed: false) == [.key(0x21, down: false)])
    }

    @Test func fractionalTrackpadScrollAccumulatesToWholeNotches() {
        var router = YuRISInputRouter()
        var total = 0
        for _ in 0..<10 {
            for event in router.hostScroll(0.4) {
                if case let .wheel(n) = event { total += n }
            }
        }
        #expect(total == 4)

        var downTotal = 0
        for _ in 0..<10 {
            for event in router.hostScroll(-0.4) {
                if case let .wheel(n) = event { downTotal += n }
            }
        }
        #expect(downTotal == -4)
        #expect(router.hostScroll(1.0) == [.wheel(1)])
    }
}
