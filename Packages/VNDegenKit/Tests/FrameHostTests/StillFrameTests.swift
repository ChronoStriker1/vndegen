import CoreGraphics
import Metal
import TestSupport
import Testing
@testable import FrameHost

@MainActor private func shownBytes(_ view: FrameView) -> [UInt8] {
    guard let texture = view.texture else { return [] }
    var bytes = [UInt8](repeating: 0, count: texture.width * texture.height * 4)
    texture.getBytes(&bytes, bytesPerRow: texture.width * 4, from: MTLRegionMake2D(0, 0, texture.width, texture.height), mipmapLevel: 0)
    return bytes
}

@MainActor private func present(_ view: FrameView, _ bytes: [UInt8], _ width: Int, _ height: Int) {
    bytes.withUnsafeBytes { view.present($0.baseAddress!, width: width, height: height) }
}

private let frameA: [UInt8] = [1, 2, 3, 255, 4, 5, 6, 255, 7, 8, 9, 255, 10, 11, 12, 255]
private let frameALastPixelChanged: [UInt8] = [1, 2, 3, 255, 4, 5, 6, 255, 7, 8, 9, 255, 10, 11, 13, 255]

@MainActor @Test func anUnchangedFrameIsNotUploadedAgain() throws {
    try #require(MTLCreateSystemDefaultDevice() != nil)
    let view = FrameView()
    present(view, frameA, 2, 2)
    #expect(view.current == 0)
    present(view, frameA, 2, 2)
    present(view, frameA, 2, 2)
    #expect(view.current == 0)
    #expect(shownBytes(view) == frameA)
}

@MainActor @Test func aFrameDifferingOnlyInItsLastPixelIsShown() throws {
    try #require(MTLCreateSystemDefaultDevice() != nil)
    let view = FrameView()
    present(view, frameA, 2, 2)
    present(view, frameALastPixelChanged, 2, 2)
    #expect(view.current == 1)
    #expect(shownBytes(view) == frameALastPixelChanged)
    present(view, frameA, 2, 2)
    #expect(view.current == 2)
    #expect(shownBytes(view) == frameA)
}

@MainActor @Test func theSameBytesAtAnotherShapeAreANewFrame() throws {
    try #require(MTLCreateSystemDefaultDevice() != nil)
    let view = FrameView()
    let resized = NotificationCount(.gamePictureSizeChanged, object: view)
    present(view, frameA, 2, 2)
    present(view, frameA, 4, 1)
    #expect(view.pictureSize == CGSize(width: 4, height: 1))
    #expect(shownBytes(view) == frameA)
    present(view, frameA, 1, 4)
    #expect(view.pictureSize == CGSize(width: 1, height: 4))
    #expect(resized.count == 3)
}

@MainActor @Test func aFrameAfterAnEmptyOrZeroSizedOneIsStillShown() throws {
    try #require(MTLCreateSystemDefaultDevice() != nil)
    let view = FrameView()
    present(view, frameA, 0, 2)
    present(view, frameA, 2, 0)
    #expect(view.pictureSize == nil)
    present(view, frameA, 2, 2)
    #expect(view.pictureSize == CGSize(width: 2, height: 2))
    #expect(shownBytes(view) == frameA)
}

@MainActor @Test func aLargeFrameChangedOnlyInItsLastRowIsShown() throws {
    try #require(MTLCreateSystemDefaultDevice() != nil)
    let view = FrameView()
    var frame = [UInt8](repeating: 200, count: 1920 * 1080 * 4)
    present(view, frame, 1920, 1080)
    frame[1920 * 1079 * 4 + 7] = 9
    present(view, frame, 1920, 1080)
    #expect(view.current == 1)
    let shown = shownBytes(view)
    #expect(shown[1920 * 1079 * 4 + 7] == 9)
    #expect(shown[0] == 200)
    present(view, frame, 1920, 1080)
    #expect(view.current == 1)
}
