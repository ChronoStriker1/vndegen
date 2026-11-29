import AVFoundation
import Foundation
import Testing
@testable import FrameHost

private func configurationChanged(_ output: PCMAudioOutput) async throws {
    output.engine.stop()
    NotificationCenter.default.post(name: .AVAudioEngineConfigurationChange, object: output.engine)
    output.queue.sync {}
}

@Test func soundComesBackAfterTheOutputDeviceChangesUnlessPaused() async throws {
    let output = PCMAudioOutput { out, frames in out.update(repeating: 0, count: frames * 2) }
    output.start()
    guard output.engine.isRunning else { return }
    defer { output.stop() }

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

@Test func aDeviceChangeRacingStopNeverRestartsSound() async throws {
    for _ in 0..<8 {
        let output = PCMAudioOutput { out, frames in out.update(repeating: 0, count: frames * 2) }
        output.start()
        guard output.engine.isRunning else { return }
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
