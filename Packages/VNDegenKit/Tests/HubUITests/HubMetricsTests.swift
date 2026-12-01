import SwiftUI
import Testing
@testable import HubUI

private func close(_ a: CGFloat, _ b: CGFloat) -> Bool { abs(a - b) < 0.01 }

@MainActor
@Test func theClosedDuoShowsThreeCapsulesAndOneHeaderAcross() {
    let metrics = HubMetrics(size: CGSize(width: 466, height: 644))
    #expect(metrics.gridColumns == 3)
    #expect(close(metrics.gridTileWidth, 134))
    #expect(metrics.headerColumns == 1)
    #expect(close(metrics.headerWidth, 426))
}

@MainActor
@Test func anOddColumnCountGoesEvenWhereTheWindowCanFold() {
    let flat = HubMetrics(size: CGSize(width: 669, height: 917))
    #expect(flat.gridColumns == 5)
    var foldable = flat
    foldable.foldable = true
    #expect(foldable.gridColumns == 6)
    #expect(foldable.headerColumns == 2)
}

@MainActor
@Test func theGapAtAnActiveFoldWidensAndTheOuterMarginsStay() {
    var metrics = HubMetrics(size: CGSize(width: 951, height: 635), foldable: true)
    #expect(metrics.gridColumns == 6)
    #expect(close(metrics.gridTileWidth, 130.82))
    metrics.foldGap = 40
    #expect(metrics.gridColumns == 6)
    #expect(close(metrics.gridTileWidth, 127.15))
    #expect(metrics.columnSpacing(after: 2, of: 6) == 40)
    #expect(metrics.columnSpacing(after: 1, of: 6) == 18)
    #expect(metrics.headerColumns == 2)
    #expect(close(metrics.headerWidth, 417.46))
    #expect(metrics.gridItems(columns: 6, width: 100).map(\.spacing) == [18, 18, 40, 18, 18, 18])
}

@MainActor
@Test func anIPadKeepsItsColumns() {
    let metrics = HubMetrics(size: CGSize(width: 1024, height: 1366))
    #expect(metrics.gridColumns == 6)
    #expect(close(metrics.gridTileWidth, 142.01))
    #expect(metrics.headerColumns == 2)
    #expect(close(metrics.headerWidth, 462.04))
}

@MainActor
@Test func aGamePageBannerFollowsTheWidthBetweenAFloorAndACap() {
    #expect(HubMetrics(size: CGSize(width: 466, height: 644)).bannerHeight == 180)
    #expect(close(HubMetrics(size: CGSize(width: 951, height: 635)).bannerHeight, 307.09))
    #expect(HubMetrics(size: CGSize(width: 1920, height: 1080)).bannerHeight == 540)
    #expect(HubMetrics(size: CGSize(width: 951, height: 300)).bannerHeight == HubMetrics(size: CGSize(width: 951, height: 1200)).bannerHeight)
}

private let duoOnItsSide = CGSize(width: 594, height: 432)
@MainActor private var cameraLeading: HubMetrics {
    HubMetrics(size: duoOnItsSide, insets: EdgeInsets(top: 0, leading: 84, bottom: 34, trailing: 0),
               occlusions: [CGRect(x: 0, y: 0, width: 84, height: 82), CGRect(x: 23.67, y: 29.33, width: 37, height: 37)])
}
@MainActor private var cameraTrailing: HubMetrics {
    HubMetrics(size: duoOnItsSide, insets: EdgeInsets(top: 0, leading: 0, bottom: 34, trailing: 84),
               occlusions: [CGRect(x: 594, y: 384, width: 84, height: 82), CGRect(x: 617.33, y: 399.67, width: 37, height: 37)])
}

@MainActor
@Test func onTheClosedDuoOnItsSideFullWidthClearsNothing() {
    #expect(cameraLeading.gameClearance(.fullWidth, pictureSize: CGSize(width: 640, height: 480)) == EdgeInsets())
    #expect(cameraTrailing.gameClearance(.fullWidth, pictureSize: nil) == EdgeInsets())
}

@MainActor
@Test func aFourByThreePictureClearOfTheCameraSitsBesideItsColumn() {
    let picture = CGSize(width: 640, height: 480)
    #expect(cameraLeading.gameClearance(.clearOfCamera, pictureSize: picture) == EdgeInsets(top: 0, leading: 84, bottom: 0, trailing: 0))
    #expect(cameraTrailing.gameClearance(.clearOfCamera, pictureSize: picture) == EdgeInsets(top: 0, leading: 0, bottom: 0, trailing: 84))
}

@MainActor
@Test func aWidePictureClearOfTheCameraSitsBelowOrAboveItsHousing() {
    let picture = CGSize(width: 1280, height: 800)
    #expect(cameraLeading.gameClearance(.clearOfCamera, pictureSize: picture) == EdgeInsets(top: 82, leading: 0, bottom: 0, trailing: 0))
    #expect(cameraTrailing.gameClearance(.clearOfCamera, pictureSize: picture) == EdgeInsets(top: 0, leading: 0, bottom: 82, trailing: 0))
}

@MainActor
@Test func clearOfTheCameraKeepsBesideTheColumnUntilThePictureSizeAndTheCameraAreKnown() {
    #expect(cameraLeading.gameClearance(.clearOfCamera, pictureSize: nil) == EdgeInsets(top: 0, leading: 84, bottom: 0, trailing: 0))
    let noRegions = HubMetrics(size: duoOnItsSide, insets: EdgeInsets(top: 0, leading: 0, bottom: 34, trailing: 84))
    #expect(noRegions.gameClearance(.clearOfCamera, pictureSize: CGSize(width: 1280, height: 800)) == EdgeInsets(top: 0, leading: 0, bottom: 0, trailing: 84))
}

@MainActor
@Test func theGameClearsNothingWithoutASideCameraHeldSideways() {
    let picture = CGSize(width: 1280, height: 800)
    let upright = HubMetrics(size: CGSize(width: 382, height: 644), insets: EdgeInsets(top: 0, leading: 0, bottom: 34, trailing: 84),
                             occlusions: [CGRect(x: 399.67, y: 29.33, width: 37, height: 37), CGRect(x: 382, y: 0, width: 84, height: 82)])
    #expect(upright.gameClearance(.clearOfCamera, pictureSize: picture) == EdgeInsets())
    let iPhone = HubMetrics(size: CGSize(width: 756, height: 381), insets: EdgeInsets(top: 0, leading: 59, bottom: 21, trailing: 59))
    #expect(iPhone.gameClearance(.clearOfCamera, pictureSize: picture) == EdgeInsets())
    let book = HubMetrics(size: CGSize(width: 951, height: 635), insets: EdgeInsets(top: 0, leading: 0, bottom: 34, trailing: 0))
    #expect(book.gameClearance(.clearOfCamera, pictureSize: picture) == EdgeInsets())
}

@MainActor
@Test func onlyFullWidthOnTheDuoOnItsSideLaysTheControlsAcrossTheCamera() {
    #expect(cameraLeading.controlsAcrossSideCamera(.fullWidth))
    #expect(cameraTrailing.controlsAcrossSideCamera(.fullWidth))
    #expect(!cameraLeading.controlsAcrossSideCamera(.clearOfCamera))
    #expect(!cameraTrailing.controlsAcrossSideCamera(.clearOfCamera))
    let upright = HubMetrics(size: CGSize(width: 382, height: 644), insets: EdgeInsets(top: 0, leading: 0, bottom: 34, trailing: 84))
    let iPhone = HubMetrics(size: CGSize(width: 756, height: 381), insets: EdgeInsets(top: 0, leading: 59, bottom: 21, trailing: 59))
    let book = HubMetrics(size: CGSize(width: 951, height: 635), insets: EdgeInsets(top: 0, leading: 0, bottom: 34, trailing: 0))
    #expect(!upright.controlsAcrossSideCamera(.fullWidth))
    #expect(!iPhone.controlsAcrossSideCamera(.fullWidth))
    #expect(!book.controlsAcrossSideCamera(.fullWidth))
}

@MainActor
@Test func theMenuButtonAcrossTheCameraStepsOffItTheShorterWay() {
    let screen = CGRect(x: 0, y: 0, width: 678, height: 432)
    let left = HubMetrics(size: duoOnItsSide, insets: EdgeInsets(top: 0, leading: 84, bottom: 34, trailing: 0),
                          occlusions: [CGRect(x: 0, y: 0, width: 84, height: 82), CGRect(x: 29.33, y: 29.33, width: 37, height: 37)])
    let right = HubMetrics(size: duoOnItsSide, insets: EdgeInsets(top: 0, leading: 0, bottom: 34, trailing: 84),
                           occlusions: [CGRect(x: 594, y: 384, width: 84, height: 82), CGRect(x: 611.67, y: 399.67, width: 37, height: 37)])
    #expect(left.menuButtonClearance(.topLeading, in: screen) == CGSize(width: 0, height: 72))
    #expect(left.menuButtonClearance(.topTrailing, in: screen) == .zero)
    #expect(left.menuButtonClearance(.bottomLeading, in: screen) == .zero)
    let bottomRight = right.menuButtonClearance(.bottomTrailing, in: screen)
    #expect(bottomRight.width == 0 && abs(bottomRight.height + 38) < 0.001)
    #expect(right.menuButtonClearance(.topTrailing, in: screen) == .zero)
    #expect(left.menuButtonClearance(.topLeading, in: CGRect(x: 84, y: 0, width: 594, height: 432)) == .zero)
}

@MainActor private var logoScreens: KeyValuePairs<String, HubMetrics> {
    ["Mac": HubMetrics(size: CGSize(width: 1440, height: 972)),
     "small Mac window": HubMetrics(size: CGSize(width: 1024, height: 692)),
     "iPad Pro 13 landscape": HubMetrics(size: CGSize(width: 1376, height: 988)),
     "iPad Pro 13 portrait": HubMetrics(size: CGSize(width: 1032, height: 1332)),
     "iPhone portrait": HubMetrics(size: CGSize(width: 402, height: 778)),
     "iPhone landscape": HubMetrics(size: CGSize(width: 750, height: 381)),
     "closed Duo": HubMetrics(size: CGSize(width: 466, height: 610)),
     "open Duo": HubMetrics(size: CGSize(width: 951, height: 601), foldable: true)]
}

private func fitted(_ aspect: CGFloat, in box: CGSize) -> CGSize {
    aspect > box.width / box.height ? CGSize(width: box.width, height: box.width / aspect) : CGSize(width: box.height * aspect, height: box.height)
}

@MainActor
@Test func aGamePageLogoLeavesMostOfTheBannerArtClear() {
    for (screen, metrics) in logoScreens {
        let box = metrics.pageLogoMaxSize
        #expect((0.28...0.38).contains(box.height / metrics.bannerHeight), "\(screen)")
        for aspect: CGFloat in [1.97, 3.22] {
            let logo = fitted(aspect, in: box)
            #expect(logo.width / metrics.size.width <= (metrics.isCompact ? 0.55 : 0.4), "\(screen), aspect \(aspect)")
            #expect(logo.height / metrics.bannerHeight >= 0.3, "\(screen), aspect \(aspect)")
        }
    }
}

@MainActor
@Test func aHomeHeroLogoTakesUnderAThirdOfTheStage() {
    for (screen, metrics) in logoScreens {
        let box = metrics.logoMaxSize
        #expect(box.height / metrics.stageHeight <= 0.31, "\(screen)")
        #expect(box.height >= 64, "\(screen)")
        #expect(box.width / metrics.size.width <= (metrics.isCompact ? 0.55 : 0.4), "\(screen)")
    }
}

@MainActor
@Test func logoBoxesOnAnIPhoneHeldUpright() {
    let metrics = HubMetrics(size: CGSize(width: 402, height: 778))
    #expect(close(metrics.pageLogoMaxSize.width, 221.1))
    #expect(close(metrics.pageLogoMaxSize.height, 64.8))
    #expect(close(metrics.logoMaxSize.width, 221.1))
    #expect(close(metrics.logoMaxSize.height, 93.36))
}

private func logoImage(width: Int, height: Int, ink: CGRect?, faint: CGRect? = nil) -> CGImage {
    let context = CGContext(data: nil, width: width, height: height, bitsPerComponent: 8, bytesPerRow: 0,
                            space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    let flip = { (rect: CGRect) in CGRect(x: rect.minX, y: CGFloat(height) - rect.maxY, width: rect.width, height: rect.height) }
    if let faint {
        context.setFillColor(red: 1, green: 1, blue: 1, alpha: 0.02)
        context.fill(flip(faint))
    }
    if let ink {
        context.setFillColor(red: 0, green: 0, blue: 0, alpha: 1)
        context.fill(flip(ink))
    }
    return context.makeImage()!
}

@Test func inkBoundsSkipTransparentPaddingMeasuredFromTheTopLeft() throws {
    let image = logoImage(width: 100, height: 50, ink: CGRect(x: 10, y: 5, width: 50, height: 10), faint: CGRect(x: 0, y: 40, width: 100, height: 10))
    let bounds = try #require(ArtworkCache.inkBounds(image))
    #expect(close(bounds.minX, 0.1))
    #expect(close(bounds.minY, 0.1))
    #expect(close(bounds.width, 0.5))
    #expect(close(bounds.height, 0.2))
    #expect(ArtworkCache.inkBounds(logoImage(width: 20, height: 20, ink: nil)) == nil)
}
