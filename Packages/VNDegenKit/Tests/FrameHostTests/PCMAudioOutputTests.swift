import AVFoundation
import Foundation
import Testing
@testable import FrameHost

private var hasAudioOutputDevice: Bool {
    let engine = AVAudioEngine()
    return withExtendedLifetime(engine) { engine.outputNode.outputFormat(forBus: 0).channelCount > 0 }
}

private func configurationChanged(_ output: PCMAudioOutput) async throws {
    output.engine.stop()
    NotificationCenter.default.post(name: .AVAudioEngineConfigurationChange, object: output.engine)
    output.queue.sync {}
}

@Test(.enabled(if: hasAudioOutputDevice)) func soundComesBackAfterTheOutputDeviceChangesUnlessPaused() async throws {
    let output = PCMAudioOutput { out, frames in out.update(repeating: 0, count: frames * 2) }
    output.start()
    defer { output.stop() }
    try #require(output.engine.isRunning)

    try await configurationChanged(output)
    #expect(output.engine.isRunning)

    output.pause()
    try await configurationChanged(output)
    #expect(!output.engine.isRunning)

    output.resume()
    #expect(output.engine.isRunning)
    output.stop()
    try await configurationChanged(output)
    #expect(!output.engine.isRunning)
}

@Test(.enabled(if: hasAudioOutputDevice)) func aDeviceChangeRacingStopNeverRestartsSound() async throws {
    for _ in 0..<8 {
        let output = PCMAudioOutput { out, frames in out.update(repeating: 0, count: frames * 2) }
        output.start()
        try #require(output.engine.isRunning)
        output.queue.sync { output.engine.stop() }

        let changes = Task.detached {
            for _ in 0..<200 { NotificationCenter.default.post(name: .AVAudioEngineConfigurationChange, object: output.engine) }
        }
        output.stop()
        await changes.value
        output.queue.sync {}
        #expect(!output.engine.isRunning)

        output.start()
        output.resume()
        NotificationCenter.default.post(name: .AVAudioEngineConfigurationChange, object: output.engine)
        output.queue.sync {}
        #expect(!output.engine.isRunning)
    }
}
