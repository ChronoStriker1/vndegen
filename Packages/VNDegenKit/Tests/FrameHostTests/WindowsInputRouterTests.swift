import FrameHost
import Testing

@Suite struct WindowsInputRouterTests {
    @Test func navigationKeysFollowTheEngineSetting() {
        let usages = [73, 74, 75, 76, 77, 78]
        #expect(usages.map { WindowsInputRouter.virtualKey(hidUsage: $0, navigationKeys: .full) } == [0x2d, 0x24, 0x21, 0x2e, 0x23, 0x22])
        #expect(usages.map { WindowsInputRouter.virtualKey(hidUsage: $0, navigationKeys: .pageOnly) } == [nil, nil, 0x21, nil, nil, 0x22])
        #expect(usages.map { WindowsInputRouter.virtualKey(hidUsage: $0) } == [nil, nil, nil, nil, nil, nil])
    }

    @Test func hardwareKeyPressesAndReleases() {
        var router = WindowsInputRouter(navigationKeys: .pageOnly)
        #expect(router.hostKey(hidUsage: 75, pressed: true) == [.key(0x21, down: true)])
        #expect(router.hostKey(hidUsage: 75, pressed: true).isEmpty)
        #expect(router.hostKey(hidUsage: 75, pressed: false) == [.key(0x21, down: false)])
    }

    @Test func fractionalScrollAddsUpToWholeNotches() {
        var router = WindowsInputRouter()
        #expect(router.wheel(0.4).isEmpty)
        #expect(router.wheel(0.4).isEmpty)
        #expect(router.wheel(0.4) == [.wheel(1)])
        #expect(router.wheel(0.4).isEmpty)
        #expect(router.wheel(0.4) == [.wheel(1)])
        #expect(router.wheel(-0.4).isEmpty)
        #expect(router.wheel(-0.4).isEmpty)
        #expect(router.wheel(-0.4) == [.wheel(-1)])
    }

    @Test func releaseClearsPartialScrollOnlyWhenAsked() {
        var clears = WindowsInputRouter(resetsScrollOnRelease: true)
        var keeps = WindowsInputRouter()
        #expect(clears.wheel(0.75).isEmpty)
        #expect(keeps.wheel(0.75).isEmpty)
        _ = clears.releaseAll()
        _ = keeps.releaseAll()
        #expect(clears.wheel(0.5).isEmpty)
        #expect(keeps.wheel(0.5) == [.wheel(1)])
    }
}
