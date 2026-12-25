import Foundation
import FrameHost
import QuartzCore
import VNCore

/// The view the engine draws the game in with Metal, fit to the view with bars beside or above it.
final class ArtemisHostView: VirtualKeyMetalHostView {
    /// A fullscreen movie, over the game.
    let movieLayer = ArtemisHostView.makeMovieLayer()

    init() {
        super.init(pointsPerNotch: ArtemisInputRouter.pointsPerNotch)
        metalLayer.contentsGravity = .resizeAspect
        metalLayer.addSublayer(movieLayer)
    }

    override func willLayoutReady() {
        CATransaction.performWithoutAnimation { movieLayer.frame = bounds }
    }
}

extension ArtemisHostView {
    /// A black layer that fits a movie's frames to the view, as the game is, and starts hidden.
    fileprivate static func makeMovieLayer() -> CALayer {
        let layer = CALayer()
        layer.contentsGravity = .resizeAspect
        layer.backgroundColor = CGColor(gray: 0, alpha: 1)
        layer.isHidden = true
        layer.actions = ["contents": NSNull(), "hidden": NSNull(), "bounds": NSNull(), "position": NSNull()]
        return layer
    }
}

extension CATransaction {
    fileprivate static func performWithoutAnimation(_ body: () -> Void) {
        begin()
        setDisableActions(true)
        body()
        commit()
    }
}
