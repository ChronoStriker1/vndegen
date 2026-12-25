import CoreGraphics
import Foundation
import ImageIO
import TestSupport
import Testing
import UniformTypeIdentifiers
@testable import HubUI

private func artFolder() -> URL {
    let folder = TestFolders.root.appendingPathComponent("artwork-\(UUID().uuidString)", isDirectory: true)
    try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    return folder
}

private func writePNG(_ url: URL, width: Int, height: Int, shade: CGFloat = 0.5) {
    let context = CGContext(data: nil, width: width, height: height, bitsPerComponent: 8, bytesPerRow: 0,
                            space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    context.setFillColor(red: shade, green: 0.2, blue: 0.7, alpha: 1)
    context.fill(CGRect(x: 0, y: 0, width: width, height: height))
    let destination = CGImageDestinationCreateWithURL(url as CFURL, UTType.png.identifier as CFString, 1, nil)!
    CGImageDestinationAddImage(destination, context.makeImage()!, nil)
    CGImageDestinationFinalize(destination)
}

@MainActor @Test func twoRequestsForTheSameImageBothGetItAtTheDrawnSize() async throws {
    let folder = artFolder()
    let url = folder.appendingPathComponent("Capsule Ünïcode #1.PNG")
    writePNG(url, width: 300, height: 450)
    let cache = ArtworkCache()
    let rendering = ArtworkRendering.fill(width: 128, height: 192)
    async let first = cache.image(url, rendering)
    async let second = cache.image(url, rendering)
    let images = await [first, second]
    for image in images {
        let image = try #require(image)
        #expect(image.width == 128)
        #expect(image.height == 192)
    }
    let again = try #require(await cache.image(url, rendering))
    #expect(images.contains { $0 === again })
}

@MainActor @Test func missingAndCorruptFilesGiveNoImageAndLaterRequestsStillWork() async throws {
    let folder = artFolder()
    let corrupt = folder.appendingPathComponent("corrupt.jpg")
    try Data("not an image".utf8).write(to: corrupt)
    let empty = folder.appendingPathComponent("empty.png")
    try Data().write(to: empty)
    let good = folder.appendingPathComponent("good.png")
    writePNG(good, width: 64, height: 96)
    let cache = ArtworkCache()
    let rendering = ArtworkRendering.fill(width: 64, height: 128)
    let bad = (0..<12).map { i in [corrupt, empty, folder.appendingPathComponent("missing-\(i).png")][i % 3] }
    let tasks = bad.map { url in Task { await cache.image(url, rendering) == nil } }
    var results: [Bool] = []
    for task in tasks { results.append(await task.value) }
    #expect(results == Array(repeating: true, count: 12))
    let image = try #require(await cache.image(good, rendering))
    #expect(image.height == 96)
}

@MainActor @Test func manyRequestsAtOnceAllFinish() async {
    let folder = artFolder()
    let urls = (0..<40).map { folder.appendingPathComponent("cover-\($0).png") }
    for (i, url) in urls.enumerated() { writePNG(url, width: 200, height: 300, shade: CGFloat(i) / 40) }
    let cache = ArtworkCache()
    let rendering = ArtworkRendering.fill(width: 64, height: 128)
    let tasks = urls.map { url in Task { await cache.image(url, rendering) != nil } }
    var finished = 0
    for task in tasks where await task.value { finished += 1 }
    #expect(finished == 40)
}

@MainActor @Test func decodedArtStopsGrowingPastTheCostLimit() async {
    let folder = artFolder()
    let urls = (0..<24).map { folder.appendingPathComponent("hero-\($0).png") }
    for (i, url) in urls.enumerated() { writePNG(url, width: 2560, height: 2048, shade: CGFloat(i) / 24) }
    let cache = ArtworkCache()
    let rendering = ArtworkRendering.fill(width: 2560, height: 2048)
    var decoded: [CGImage] = []
    for url in urls { if let image = await cache.image(url, rendering) { decoded.append(image) } }
    #expect(decoded.count == 24)
    var kept = 0
    for (url, image) in zip(urls, decoded).reversed() {
        guard await cache.image(url, rendering) === image else { break }
        kept += 1
    }
    #expect(kept >= 1)
    #expect(kept <= 12)
}
