import CNekoSDK
import Foundation
import Testing
import TestSupport

// The SDK's film noise: command 51 puts a crop of its frame over the scene, in slot 10000, which a save keeps as the PC's
// saves do, a record of kind 4 with no picture, and a load brings back.
@Suite struct NekoSDKNoiseTests {
    private func game(_ folder: String = "waffle\\alchemy") throws -> URL {
        try NekoSDKFlowFixture.game([
            "cfg/init.ini": Data("UserDataDirectory\t\(folder)\nFirstFlow\tflow\\t.txt\n".utf8),
            // A 2 by 2 red picture as a 24-bit BMP, standing in for the noise frame: its crop is the top left pixel.
            "sys/noise2_small.bmp": NekoSDKFlowFixture.bmp(2, 2, [0, 0, 255]),
            "flow/t.txt": NekoSDKFlowFixture.scriptFlow,
            "scr/s.txt": NekoSDKFlowFixture.flow([
                .init(op: 0, next: 2),
                .init(op: 51, next: 3),
                .init(op: 9, next: 4),
                .init(op: 2, next: 0, p: [0: 100_000]),
            ]),
        ])
    }

    private func topLeft(_ e: OpaquePointer) -> [UInt8] {
        _ = vnneko_step(e, 16)
        var w: Int32 = 0, h: Int32 = 0, changed: Bool = false
        guard let px = vnneko_frame(e, &w, &h, &changed) else { return [] }
        return [px[0], px[1], px[2]]
    }

    @Test func noiseDrawsAndASaveKeepsIt() throws {
        let root = try game()
        defer { try? FileManager.default.removeItem(at: root) }
        let data = root.appendingPathComponent("data")
        let first = try #require(NekoSDKFlowFixture.start(root, data: data))
        // The Alchemist's menus come with its save folder, so the story starts from the title.
        #expect(vnneko_debug_press(first, "start"))
        for _ in 0..<10 { _ = vnneko_step(first, 16) }
        #expect(topLeft(first) == [255, 0, 0])
        #expect(vnneko_debug_save(first, 1))
        vnneko_stop(first)

        // The record the PC writes for it: not an ordinary picture, slot 10000, kind 4.
        let save = try NekoSDKFlowFixture.unpacked(Data(contentsOf: data.appendingPathComponent("AppData/Roaming/waffle/alchemy/save/save001.sav")))
        #expect(save.range(of: Data([1, 0, 0x10, 0x27, 0, 0, 4, 0, 0, 0])) != nil)

        let second = try #require(NekoSDKFlowFixture.start(root, data: data))
        defer { vnneko_stop(second) }
        #expect(topLeft(second) != [255, 0, 0])
        #expect(vnneko_debug_load(second, 1))
        for _ in 0..<3 { _ = vnneko_step(second, 16) }
        #expect(topLeft(second) == [255, 0, 0])
    }

    @Test func noiseInTestGame90sLayoutHolds255() throws {
        let root = try game("vndegen\\layout90")
        defer { try? FileManager.default.removeItem(at: root) }
        let data = root.appendingPathComponent("data")
        let e = try #require(NekoSDKFlowFixture.start(root, data: data))
        for _ in 0..<10 { _ = vnneko_step(e, 16) }
        #expect(topLeft(e) == [255, 0, 0])
        #expect(vnneko_debug_save(e, 1))
        vnneko_stop(e)
        let saves = data.appendingPathComponent("AppData/Roaming/vndegen/layout90/save")
        let file = try #require(try FileManager.default.contentsOfDirectory(at: saves, includingPropertiesForKeys: nil)
            .first { $0.lastPathComponent.lowercased() == "save001.sav" })
        let save = try NekoSDKFlowFixture.unpacked(Data(contentsOf: file))
        let record = try #require(save.range(of: Data([1, 0, 0x10, 0x27, 0, 0, 4, 0, 0, 0])))
        let alpha = record.lowerBound + 18 + 249
        let value = save.subdata(in: alpha..<(alpha + 4)).withUnsafeBytes { $0.loadUnaligned(as: Int32.self) }
        #expect(value == 255)
        var built = [UInt8](repeating: 0, count: save.count + 64)
        let size = save.withUnsafeBytes { vnneko_debug_rebuild_save("vndegen\\layout90", $0.bindMemory(to: UInt8.self).baseAddress, save.count, &built, built.count) }
        #expect(size == save.count)
        #expect(Data(built.prefix(size)) == save)
    }

    @Test func aPictureLoadedIntoTheNoisesSlotReplacesIt() throws {
        let root = try NekoSDKFlowFixture.game([
            "cfg/init.ini": Data("UserDataDirectory\tvndegen\\layout94\nFirstFlow\tflow\\t.txt\n".utf8),
            "sys/noise2_small.bmp": NekoSDKFlowFixture.bmp(2, 2, [0, 0, 255]),
            "obj.pak": NekoSDKFlowFixture.archive([("blue.bmp", NekoSDKFlowFixture.bmp(2, 2, [255, 0, 0]))]),
            "flow/t.txt": NekoSDKFlowFixture.scriptFlow,
            "scr/s.txt": NekoSDKFlowFixture.flow([
                .init(op: 0, next: 2),
                .init(op: 51, next: 3),
                .init(op: 9, next: 4),
                .init(op: 2, next: 5, p: [0: 300]),
                .init(op: 15, next: 6, p: [3: 10000], s: [1: "obj\\blue.bmp"]),
                .init(op: 9, next: 7),
                .init(op: 2, next: 0, p: [0: 100_000]),
            ]),
        ])
        defer { try? FileManager.default.removeItem(at: root) }
        let data = root.appendingPathComponent("data")
        let first = try #require(NekoSDKFlowFixture.start(root, data: data))
        for _ in 0..<10 { _ = vnneko_step(first, 16) }
        #expect(topLeft(first) == [255, 0, 0])
        for _ in 0..<40 { _ = vnneko_step(first, 16) }
        #expect(topLeft(first) == [0, 0, 255])
        #expect(vnneko_debug_save(first, 1))
        vnneko_stop(first)
        let saves = data.appendingPathComponent("AppData/Roaming/vndegen/layout94/save")
        let file = try #require(try FileManager.default.contentsOfDirectory(at: saves, includingPropertiesForKeys: nil)
            .first { $0.lastPathComponent.lowercased() == "save001.sav" })
        let save = try NekoSDKFlowFixture.unpacked(Data(contentsOf: file))
        let name = try #require(save.range(of: Data("obj\\blue.bmp".utf8))).lowerBound
        #expect(save[name - 13] == 1)
        let second = try #require(NekoSDKFlowFixture.start(root, data: data))
        defer { vnneko_stop(second) }
        #expect(vnneko_debug_load(second, 1))
        for _ in 0..<3 { _ = vnneko_step(second, 16) }
        #expect(topLeft(second) == [0, 0, 255])
    }
}
