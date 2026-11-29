@preconcurrency import AVFoundation
import OSLog

nonisolated let frameHostLog = Logger(subsystem: "com.chronostriker1.vndegen", category: "framehost")

/// Plays sound a runtime mixes itself: AVAudioEngine pulls interleaved stereo float samples from `render` on its audio
/// thread. The render function must be safe to call there, as the runtimes' C mixers are. Nonisolated, so the render
/// block it builds isn't tied to the main actor.
nonisolated public final class PCMAudioOutput: @unchecked Sendable {
    /// Fills `frames` interleaved stereo frames at `out`.
    public typealias Render = @Sendable (_ out: UnsafeMutablePointer<Float>, _ frames: Int) -> Void

    let engine = AVAudioEngine()
    private let source: AVAudioSourceNode
    let queue = DispatchQueue(label: "com.chronostriker1.vndegen.pcm-audio", qos: .userInitiated)
    private var state = State.idle
    private var observers: [any NSObjectProtocol] = []

    private enum State {
        case idle, playing, paused, stopped
    }

    public init(sampleRate: Double = 44100, render: @escaping Render) {
        let format = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 2)!
        let scratch = Scratch(frames: 8192)
        source = AVAudioSourceNode(format: format) { _, _, frameCount, buffers -> OSStatus in
            let frames = min(Int(frameCount), scratch.frames)
            render(scratch.samples, frames)
            // The node's format is non-interleaved: one buffer per channel.
            let list = UnsafeMutableAudioBufferListPointer(buffers)
            for (channel, buffer) in list.enumerated() where channel < 2 {
                guard let out = buffer.mData?.assumingMemoryBound(to: Float.self) else { continue }
                for i in 0..<frames { out[i] = scratch.samples[i * 2 + channel] }
                for i in frames..<Int(frameCount) { out[i] = 0 }
            }
            return noErr
        }
        engine.attach(source)
        engine.connect(source, to: engine.mainMixerNode, format: format)
        let center = NotificationCenter.default
        observers.append(center.addObserver(forName: .AVAudioEngineConfigurationChange, object: engine, queue: nil) { [weak self] _ in
            self?.restartSoon()
        })
        #if os(iOS)
        observers.append(center.addObserver(forName: AVAudioSession.interruptionNotification, object: nil, queue: nil) { [weak self] note in
            let type = (note.userInfo?[AVAudioSessionInterruptionTypeKey] as? UInt).flatMap(AVAudioSession.InterruptionType.init)
            if type == .ended { self?.restartSoon() }
        })
        #endif
    }

    deinit {
        observers.forEach(NotificationCenter.default.removeObserver)
        engine.stop()
    }

    private func restartSoon() {
        queue.async { [weak self] in self?.restartIfPlaying() }
    }

    private func restartIfPlaying() {
        guard state == .playing, !engine.isRunning else { return }
        do {
            try engine.start()
        } catch {
            frameHostLog.error("audio did not restart: \(error.localizedDescription, privacy: .public)")
        }
    }

    public func start() {
        queue.sync {
            guard state != .stopped else { return }
            do {
                #if os(iOS)
                try AVAudioSession.sharedInstance().setCategory(.playback, mode: .default)
                try AVAudioSession.sharedInstance().setActive(true)
                #endif
                try engine.start()
                state = .playing
            } catch {
                frameHostLog.error("audio did not start: \(error.localizedDescription, privacy: .public)")
            }
        }
    }

    public func pause() {
        queue.sync {
            if state == .playing { state = .paused }
            engine.pause()
        }
    }

    public func resume() {
        queue.sync {
            guard state != .stopped else { return }
            state = .playing
            guard !engine.isRunning else { return }
            try? engine.start()
        }
    }

    public func stop() {
        queue.sync {
            state = .stopped
            engine.stop()
        }
    }
}

/// A buffer the audio thread renders into, allocated once.
nonisolated private final class Scratch: @unchecked Sendable {
    let frames: Int
    let samples: UnsafeMutablePointer<Float>

    init(frames: Int) {
        self.frames = frames
        samples = .allocate(capacity: frames * 2)
        samples.initialize(repeating: 0, count: frames * 2)
    }

    deinit { samples.deallocate() }
}
