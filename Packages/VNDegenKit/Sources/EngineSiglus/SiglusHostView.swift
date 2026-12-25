import Foundation
import FrameHost
import QuartzCore
import VNCore
#if canImport(UIKit)
import UIKit
#else
import AppKit
#endif

/// The view the engine draws the game in through wgpu's Metal backend, which fits the game to the view with bars
/// beside or above it.
final class SiglusHostView: VirtualKeyMetalHostView {
    /// Called when the view's size in pixels changes after it is ready.
    var onResize: (() -> Void)?

    init() {
        super.init(pointsPerNotch: SiglusInputRouter.pointsPerNotch)
    }

    override func didLayoutReady() {
        onResize?()
    }

    #if !canImport(UIKit)
    override func viewDidChangeBackingProperties() {
        super.viewDidChangeBackingProperties()
        onResize?()
    }
    #endif

    /// The view's size in pixels, and its pixels per point.
    var pixelSize: (width: UInt32, height: UInt32, scale: Double) {
        #if canImport(UIKit)
        let scale = window?.screen.scale ?? traitCollection.displayScale
        #else
        let scale = window?.backingScaleFactor ?? 2
        #endif
        return (UInt32(max(1, (bounds.width * scale).rounded())), UInt32(max(1, (bounds.height * scale).rounded())), scale)
    }
}
