import CoreGraphics
import Testing
import VNCore
@testable import HubUI

private let iPhonePortrait = CGSize(width: 402, height: 874)
private let iPhoneLandscape = CGSize(width: 874, height: 402)

@MainActor @Test func aLandscapeGameWaitsWhileAFullScreenIPhoneIsStillPortrait() {
    #expect(PlayOrientation.landscape.needsRotation(window: iPhonePortrait, screen: iPhonePortrait))
    #expect(!PlayOrientation.landscape.needsRotation(window: iPhoneLandscape, screen: iPhoneLandscape))
}

@MainActor @Test func aPortraitGameWaitsWhileAFullScreenIPhoneIsStillLandscape() {
    #expect(PlayOrientation.portrait.needsRotation(window: iPhoneLandscape, screen: iPhoneLandscape))
    #expect(!PlayOrientation.portrait.needsRotation(window: iPhonePortrait, screen: iPhonePortrait))
}

@MainActor @Test func aGameThatFollowsTheDeviceNeverWaits() {
    #expect(!PlayOrientation.followDevice.needsRotation(window: iPhonePortrait, screen: iPhonePortrait))
    #expect(!PlayOrientation.followDevice.needsRotation(window: iPhoneLandscape, screen: iPhoneLandscape))
}

@MainActor @Test func aGameInAnIPadWindowFollowsTheWindowShape() {
    let screen = CGSize(width: 1376, height: 1032)
    let tallWindow = CGSize(width: 680, height: 1032)
    #expect(!PlayOrientation.landscape.shows(in: tallWindow))
    #expect(!PlayOrientation.landscape.needsRotation(window: tallWindow, screen: screen))
}

@MainActor @Test func aSquareWindowCountsAsPortrait() {
    let square = CGSize(width: 800, height: 800)
    #expect(!PlayOrientation.landscape.shows(in: square))
    #expect(PlayOrientation.portrait.shows(in: square))
}
