import CoreGraphics
import Foundation
import Testing
@testable import HubUI

@MainActor
struct MinervaBackdropTests {
    @Test func bundledAssetsExist() {
        #expect(HubBundleImages.wordmarkBadge != nil)
        for splash in MinervaSplash.allCases {
            #expect(splash.resourceURL != nil, "Missing resource for \(splash.rawValue)")
            #expect(HubBundleImages.splash(splash) != nil, "Failed to decode \(splash.rawValue)")
        }
        #expect(MinervaSplash.allCases.count == 10)
    }

    @Test func portraitOffsetCentersFocusPoint() {
        let imageSize = CGSize(width: 1376, height: 768)
        let portrait = CGSize(width: 390, height: 844)
        let focusX: CGFloat = 0.70
        let offset = MinervaBackdrop.imageOffset(imageSize: imageSize, containerSize: portrait, portraitFocusX: focusX)
        let scale = max(portrait.width / imageSize.width, portrait.height / imageSize.height)
        let drawnWidth = imageSize.width * scale
        let focusScreenX = (portrait.width - drawnWidth) / 2 + focusX * drawnWidth + offset.width
        #expect(abs(focusScreenX - portrait.width / 2) < 0.5)
        #expect(offset.height == 0)
    }

    @Test func landscapeOffsetStaysCenteredAndClamped() {
        let imageSize = CGSize(width: 1376, height: 768)
        let landscape = CGSize(width: 1376, height: 768)
        let offset = MinervaBackdrop.imageOffset(imageSize: imageSize, containerSize: landscape, portraitFocusX: 0.70)
        #expect(offset == .zero)

        let ultrawide = CGSize(width: 2400, height: 768)
        let wideOffset = MinervaBackdrop.imageOffset(imageSize: imageSize, containerSize: ultrawide, portraitFocusX: 0.70)
        #expect(wideOffset.width == 0)
        #expect(wideOffset.height > 0)
    }

    @Test func randomExcludingChangesSplash() {
        for splash in MinervaSplash.allCases {
            #expect(MinervaSplash.random(excluding: splash) != splash)
        }
    }
}
