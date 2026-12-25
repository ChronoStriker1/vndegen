import CoreGraphics
import Foundation
import OSLog
import QuartzCore
import VNCore

public enum FrameStartResult {
    case started(OpaquePointer)
    case failed(String?)
}

open class FrameSession: EngineSession {
    public var failedToStart: Bool { driver.failedToStart }
    public var startFailureReason: String? { driver.startFailureReason }
    public let view: PlatformView
    public let driver: FrameDriver
    public var frameView: FrameView { driver.view }
    public var engine: OpaquePointer? { driver.engine }
    public let launch: GameLaunch
    public let root: URL
    public let log: Logger
    private let logName: String

    public init(
        _ launch: GameLaunch,
        root: URL,
        log: Logger,
        logName: String,
        pacingTag: String,
        setPaused: @escaping (OpaquePointer, Bool) -> Void,
        problem: ((OpaquePointer) -> UnsafePointer<CChar>?)? = nil,
        close: @escaping (OpaquePointer) -> Void
    ) {
        self.launch = launch
        self.root = root
        self.log = log
        self.logName = logName
        let id = launch.game.id.rawValue
        driver = FrameDriver(pacingTag: pacingTag, setPaused: setPaused, close: { engine in
            if let problem = problem?(engine) {
                log.error("\(id, privacy: .public) stopped: \(String(cString: problem), privacy: .public)")
            }
            close(engine)
        }, onExit: launch.onExit)
        view = driver.view
        frameView.onReady = { [weak self] in self?.start() }
    }

    open func start() {}

    public func startRuntime(
        sampleRate: Double = 44100,
        truncateLog: Bool = true,
        open: (_ logURL: URL) -> FrameStartResult,
        beforeRun: (OpaquePointer) -> Void = { _ in },
        audio: @escaping FrameDriver.AudioRender,
        step: @escaping (OpaquePointer, Int, CADisplayLink) -> Void,
        afterRun: (OpaquePointer) -> Void = { _ in },
        afterPauseSync: () -> Void = {}
    ) {
        guard driver.canStart else { return }
        let logURL = launch.dataDirectory.appendingPathComponent("logs/\(logName).txt")
        try? FileManager.default.createDirectory(at: logURL.deletingLastPathComponent(), withIntermediateDirectories: true)
        if truncateLog { try? Data().write(to: logURL) }
        let id = launch.game.id.rawValue
        let started: OpaquePointer
        switch open(logURL) {
        case let .started(pointer):
            started = pointer
        case let .failed(reason):
            log.error("\(id, privacy: .public) did not start: \(reason ?? "unknown", privacy: .public)")
            driver.failToStart(reason)
            return
        }
        beforeRun(started)
        log.info("started \(id, privacy: .public)")
        driver.run(started, sampleRate: sampleRate, audio: audio, step: step)
        afterRun(started)
        if driver.paused { setPaused(true) }
        afterPauseSync()
    }

    public static func openWithProblem(_ body: (UnsafeMutablePointer<CChar>, Int) -> OpaquePointer?) -> FrameStartResult {
        var problem = [CChar](repeating: 0, count: 512)
        if let started = problem.withUnsafeMutableBufferPointer({ body($0.baseAddress!, $0.count) }) {
            return .started(started)
        }
        return .failed(String(decoding: problem.prefix { $0 != 0 }.map { UInt8(bitPattern: $0) }, as: UTF8.self))
    }

    public static func openWithError(_ start: () -> OpaquePointer?, error: () -> UnsafePointer<CChar>?) -> FrameStartResult {
        if let started = start() { return .started(started) }
        return .failed(error().map { String(cString: $0) })
    }

    open var cheats: (any CheatSession)? { nil }

    open func send(_ event: ControllerEvent) {}

    open func setPaused(_ paused: Bool) {
        driver.setPaused(paused)
    }

    open func terminate() {
        driver.terminate()
    }

    public func waitUntilStopped() async {
        await driver.waitUntilStopped()
    }

    open func type(_ typed: TypedText) {
        for key in KeyboardKey.keys(typing: typed) {
            send(.key(key, pressed: true))
            send(.key(key, pressed: false))
        }
    }

    open func gameMenu() async -> [GameMenuItem] { [] }

    open func chooseGameMenuItem(_ id: GameMenuItem.ID) {}
}

public struct WindowsFrameRuntime {
    public var setPaused: (OpaquePointer, Bool) -> Void
    public var problem: ((OpaquePointer) -> UnsafePointer<CChar>?)?
    public var close: (OpaquePointer) -> Void
    public var audio: FrameDriver.AudioRender
    public var frame: (OpaquePointer, UInt32) -> Bool
    public var frameSerial: (OpaquePointer) -> UInt32
    public var pixels: (OpaquePointer, UnsafeMutablePointer<Int32>, UnsafeMutablePointer<Int32>) -> UnsafePointer<UInt32>?
    public var key: (OpaquePointer, Int32, Bool) -> Void
    public var mouseButton: (OpaquePointer, Int32, Bool) -> Void
    public var mouseMove: (OpaquePointer, Int32, Int32) -> Void
    public var wheel: (OpaquePointer, Int32) -> Void

    public init(
        setPaused: @escaping (OpaquePointer, Bool) -> Void,
        problem: ((OpaquePointer) -> UnsafePointer<CChar>?)? = nil,
        close: @escaping (OpaquePointer) -> Void,
        audio: @escaping FrameDriver.AudioRender,
        frame: @escaping (OpaquePointer, UInt32) -> Bool,
        frameSerial: @escaping (OpaquePointer) -> UInt32,
        pixels: @escaping (OpaquePointer, UnsafeMutablePointer<Int32>, UnsafeMutablePointer<Int32>) -> UnsafePointer<UInt32>?,
        key: @escaping (OpaquePointer, Int32, Bool) -> Void,
        mouseButton: @escaping (OpaquePointer, Int32, Bool) -> Void,
        mouseMove: @escaping (OpaquePointer, Int32, Int32) -> Void,
        wheel: @escaping (OpaquePointer, Int32) -> Void
    ) {
        self.setPaused = setPaused
        self.problem = problem
        self.close = close
        self.audio = audio
        self.frame = frame
        self.frameSerial = frameSerial
        self.pixels = pixels
        self.key = key
        self.mouseButton = mouseButton
        self.mouseMove = mouseMove
        self.wheel = wheel
    }
}

open class WindowsFrameSession: FrameSession {
    public var router: WindowsInputRouter
    public var frameSize: CGSize
    private var shownSerial: UInt32 = .max
    private let runtime: WindowsFrameRuntime
    private let dropsInputWhilePaused: Bool
    private let roundsScroll: Bool

    public init(
        _ launch: GameLaunch,
        root: URL,
        log: Logger,
        logName: String,
        pacingTag: String,
        frameSize: CGSize,
        router: WindowsInputRouter = WindowsInputRouter(),
        dropsInputWhilePaused: Bool = false,
        roundsScroll: Bool = false,
        runtime: WindowsFrameRuntime
    ) {
        self.router = router
        self.frameSize = frameSize
        self.runtime = runtime
        self.dropsInputWhilePaused = dropsInputWhilePaused
        self.roundsScroll = roundsScroll
        super.init(
            launch,
            root: root,
            log: log,
            logName: logName,
            pacingTag: pacingTag,
            setPaused: runtime.setPaused,
            problem: runtime.problem,
            close: runtime.close
        )
        frameView.onPointer = { [weak self] event in
            guard let self, !dropsInputWhilePaused || !driver.paused else { return }
            handlePointer(event)
        }
        frameView.onScroll = { [weak self] notches in
            guard let self, !dropsInputWhilePaused || !driver.paused else { return }
            handleScroll(notches)
        }
        frameView.onKey = { [weak self] usage, pressed, characters in
            guard let self, !dropsInputWhilePaused || !driver.paused else { return }
            handleKey(usage, pressed: pressed, characters: characters)
        }
    }

    public func startWindowsRuntime(
        sampleRate: Double = 44100,
        open: (_ logURL: URL, _ sampleRate: Double) -> FrameStartResult,
        beforeRun: (OpaquePointer) -> Void = { _ in },
        afterRun: (OpaquePointer) -> Void = { _ in }
    ) {
        startRuntime(
            sampleRate: sampleRate,
            open: { open($0, sampleRate) },
            beforeRun: beforeRun,
            audio: runtime.audio,
            step: { [weak self] engine, ms, link in self?.step(engine, ms, link) },
            afterRun: afterRun
        )
    }

    open func afterFrame(_ engine: OpaquePointer) {}

    private func step(_ engine: OpaquePointer, _ ms: Int, _ link: CADisplayLink) {
        if !runtime.frame(engine, UInt32(min(max(ms, 0), 100))) {
            driver.finish(byGame: true)
            return
        }
        afterFrame(engine)
        let serial = runtime.frameSerial(engine)
        #if DEBUG
        driver.pacing?.note(link, presented: serial != shownSerial)
        #endif
        guard serial != shownSerial else { return }
        shownSerial = serial
        var w: Int32 = 0, h: Int32 = 0
        if let pixels = runtime.pixels(engine, &w, &h), w > 0, h > 0 {
            frameSize = CGSize(width: Int(w), height: Int(h))
            frameView.present(pixels, width: Int(w), height: Int(h))
        }
    }

    open func handlePointer(_ event: PointerEvent) {
        deliver(router.pointer(event, at: event.location))
    }

    open func handleScroll(_ notches: Double) {
        if roundsScroll {
            let whole = Int(notches.rounded())
            if whole != 0 { deliver([.wheel(whole)]) }
        } else {
            deliver(router.wheel(notches))
        }
    }

    open func handleKey(_ usage: Int, pressed: Bool, characters: String?) {
        deliver(router.hostKey(hidUsage: usage, pressed: pressed))
    }

    open func deliver(_ inputs: [WindowsInput]) {
        guard let engine else { return }
        deliverToRuntime(inputs, engine: engine)
    }

    public func deliverToRuntime(_ inputs: [WindowsInput], engine: OpaquePointer) {
        for input in inputs {
            switch input {
            case let .key(code, down): runtime.key(engine, code, down)
            case let .mouseButton(button, down): runtime.mouseButton(engine, button, down)
            case let .mouseMove(p):
                runtime.mouseMove(engine, Int32(p.x * frameSize.width), Int32(p.y * frameSize.height))
            case let .wheel(n): runtime.wheel(engine, Int32(n))
            }
        }
    }

    open override func send(_ event: ControllerEvent) {
        guard !dropsInputWhilePaused || !driver.paused else { return }
        let frame = frameView
        deliver(router.translate(event) { frame.framePoint(fromViewNormalized: $0) })
    }

    open override func setPaused(_ paused: Bool) {
        driver.setPaused(paused) { _ in
            if paused { deliver(router.releaseAll()) }
        }
    }
}
