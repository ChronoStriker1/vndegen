import AVFoundation
import AVKit
import SwiftUI
import VNCore

@MainActor
final class VideoPlayback {
    let gameID: GameID
    let video: Video
    let player: AVPlayer

    init(gameID: GameID, video: Video) {
        self.gameID = gameID
        self.video = video
        player = AVPlayer(url: video.url)
        player.preventsDisplaySleepDuringVideoPlayback = true
        player.allowsExternalPlayback = false
        #if os(iOS)
        try? AVAudioSession.sharedInstance().setCategory(.playback, mode: .moviePlayback)
        #endif
        player.play()
    }

    var isPlaying: Bool { player.rate != 0 }

    func togglePlay() {
        guard !isPlaying else { return player.pause() }
        if let item = player.currentItem, item.duration.isNumeric, item.currentTime() >= item.duration {
            player.seek(to: .zero)
        }
        player.play()
    }

    func skip(_ seconds: Double) {
        let target = max(0, player.currentTime().seconds + seconds)
        player.seek(to: CMTime(seconds: target, preferredTimescale: 600), toleranceBefore: .zero, toleranceAfter: .zero)
    }

    func stop() {
        player.pause()
        player.replaceCurrentItem(with: nil)
    }
}

struct VideoPlayerView: View {
    @Environment(Navigator.self) private var nav
    @Environment(\.hubMetrics) private var metrics
    let playback: VideoPlayback

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            HStack(spacing: 14) {
                CircleButton(systemImage: "xmark", label: "Close") { nav.back() }
                if let title = playback.video.title {
                    Text(title)
                        .font(.system(size: 15, weight: .semibold))
                        .lineLimit(1)
                        .padding(.horizontal, 14)
                        .padding(.vertical, 8)
                        .background(.ultraThinMaterial, in: Capsule(style: .circular))
                        .accessibilityHidden(true)
                }
            }
            .padding(.leading, metrics.topRowPadding(.leading))
            .padding(.trailing, metrics.topRowPadding(.trailing))
            .padding(.top, metrics.cornerClearance + 10)
            #if os(macOS)
            .padding(.top, 18)
            #endif
            PlayerSurface(player: playback.player)
                .padding(.bottom, 8)
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .background { Color.black.ignoresSafeArea() }
        .accessibilityElement(children: .contain)
        .accessibilityLabel(playback.video.title ?? "Video")
        .accessibilityAddTraits(.isModal)
    }
}

#if os(macOS)
private struct PlayerSurface: NSViewRepresentable {
    let player: AVPlayer

    func makeNSView(context: Context) -> KeylessPlayerView {
        let view = KeylessPlayerView()
        view.player = player
        view.controlsStyle = .floating
        view.showsFullScreenToggleButton = false
        view.allowsPictureInPicturePlayback = false
        return view
    }

    func updateNSView(_ view: KeylessPlayerView, context: Context) {
        if view.player !== player { view.player = player }
    }

    static func dismantleNSView(_ view: KeylessPlayerView, coordinator: ()) {
        view.player = nil
    }

    final class KeylessPlayerView: AVPlayerView {
        override var acceptsFirstResponder: Bool { false }
    }
}
#else
private struct PlayerSurface: UIViewControllerRepresentable {
    let player: AVPlayer

    func makeUIViewController(context: Context) -> AVPlayerViewController {
        let controller = AVPlayerViewController()
        controller.player = player
        controller.allowsPictureInPicturePlayback = false
        controller.canStartPictureInPictureAutomaticallyFromInline = false
        controller.entersFullScreenWhenPlaybackBegins = false
        controller.updatesNowPlayingInfoCenter = false
        controller.view.backgroundColor = .black
        return controller
    }

    func updateUIViewController(_ controller: AVPlayerViewController, context: Context) {
        if controller.player !== player { controller.player = player }
    }

    static func dismantleUIViewController(_ controller: AVPlayerViewController, coordinator: ()) {
        controller.player = nil
    }
}
#endif
