import SwiftUI
import VNCore

/// What touches do in a running game.
nonisolated public enum TouchControlsMode: Sendable {
    /// The touch gamepad. Touches between its buttons reach the game.
    case gamepad
    /// Dragging moves a virtual cursor.
    case cursor
    /// No overlay. Touches reach the game where they land.
    case direct
    /// No overlay, and the game ignores touches.
    case off

    /// Whether `TouchControlsOverlay` draws anything in this mode.
    public var hasOverlay: Bool { self == .gamepad || self == .cursor }
}

/// Reports a touch gamepad button going down or up. A nil input is the Home button.
typealias TouchPress = (ControlInput?, _ pressed: Bool) -> Void

/// On-screen controls drawn over a running game. Gamepad mode presses buttons through `input`, which does what its
/// button mapping says, the same as for a controller. `mapping` is that same mapping, for the buttons' badges. Cursor
/// mode moves the virtual mouse's pointer, which a controller's sticks can move too, and sends pointer events. Both have a Home button that opens the VNDegen menu. The modes
/// without an overlay draw nothing.
/// Place it in a `ZStack` over the session view. The gamepad controls keep to the safe area, while the cursor surface covers
/// the full screen. The cursor's pointer moves over the game's view: the full screen like the surface, or `gameFrame`.
public struct TouchControlsOverlay: View {
    let mode: TouchControlsMode
    let mapping: ButtonMapping
    let input: InputHub
    /// The game's view in the global coordinate space when it doesn't fill the screen, for the cursor's pointer.
    let gameFrame: CGRect?
    /// Whether the controls keep below `gameFrame`, so none of them covers the game, as on a phone held upright.
    let controlsBelowGame: Bool
    let keepClear: [CGRect]
    let drawsPointer: Bool

    public init(mode: TouchControlsMode, mapping: ButtonMapping, input: InputHub, gameFrame: CGRect? = nil,
                controlsBelowGame: Bool = false, keepClear: [CGRect] = [], drawsPointer: Bool = true) {
        self.mode = mode
        self.mapping = mapping
        self.input = input
        self.gameFrame = gameFrame
        self.controlsBelowGame = controlsBelowGame
        self.keepClear = keepClear
        self.drawsPointer = drawsPointer
    }

    /// The height `mode`'s controls take below the game in a portrait screen `width` wide, above the safe area's bottom
    /// inset: the whole gamepad, or the cursor's Home button, since its trackpad covers the screen.
    public static func portraitControlsHeight(_ mode: TouchControlsMode, width: CGFloat) -> CGFloat {
        let unit = GamepadLayout.unit(for: width)
        return switch mode {
        case .gamepad: GamepadLayout.height(unit: unit)
        case .cursor: unit * 0.62 + 16
        case .direct, .off: 0
        }
    }

    public var body: some View {
        GeometryReader { geometry in
            let unit = GamepadLayout.unit(for: min(geometry.size.width, geometry.size.height))
            let frame = geometry.frame(in: .global)
            // How far down the overlay the controls may start: below the game, when it sits above them.
            let top = controlsBelowGame ? gameFrame.map { max(0, $0.maxY - frame.minY) } ?? 0 : 0
            switch mode {
            case .gamepad:
                GamepadControls(layout: GamepadLayout(size: geometry.size, top: top)
                    .keepingClear(of: keepClear.map { $0.offsetBy(dx: -frame.minX, dy: -frame.minY) }, in: geometry.size),
                                mapping: mapping, press: press)
            case .cursor:
                ZStack(alignment: .topTrailing) {
                    MouseControls(mouse: input.mouse, gameFrame: gameFrame, drawsPointer: drawsPointer, send: sendPointer)
                    // Below the game the screen is all trackpad, which nothing else would show. Home sits in its corner.
                    if controlsBelowGame {
                        TrackpadHint()
                            .padding(.top, top + 12)
                            .padding([.horizontal, .bottom], 16)
                    }
                    HomeButton(size: unit * 0.62, press: press)
                        .padding(.top, top + (controlsBelowGame ? 24 : 8))
                        .padding(.trailing, controlsBelowGame ? 28 : 16)
                }
            case .direct, .off: EmptyView()
            }
        }
        .environment(\.colorScheme, .dark)
    }

    private func press(_ control: ControlInput?, _ pressed: Bool) {
        if pressed, control.map(mapping.action) != .nothing { TouchHaptics.tap() }
        input.touch(control, pressed: pressed)
    }

    private func sendPointer(_ event: ControllerEvent) {
        if case let .pointer(pointer) = event, pointer.phase == .began { TouchHaptics.tap() }
        input.touchPointer(event)
    }
}

/// Opens the VNDegen menu. Never remapped, so the player can always get back to the menu.
private struct HomeButton: View {
    let size: CGFloat
    let press: TouchPress

    var body: some View {
        TouchButton(nil, title: "VNDegen menu", press: press) { pressed in
            RoundKey(symbol: "house.fill", size: size, pressed: pressed)
        }
    }
}

// MARK: - Gamepad mode

private struct GamepadControls: View {
    let layout: GamepadLayout
    let mapping: ButtonMapping
    let press: TouchPress

    var body: some View {
        let unit = layout.unit
        ZStack(alignment: .topLeading) {
            // The triggers sit above the bumpers, as on an Xbox controller.
            shoulder(.l2).placed(at: layout.l2)
            shoulder(.r2).placed(at: layout.r2)
            shoulder(.l).placed(at: layout.l)
            HomeButton(size: unit * 0.62, press: press).placed(at: layout.home)
            MappedButton(input: .view, mapping: mapping, press: press) { pressed in
                RoundKey(symbol: "rectangle.on.rectangle", size: unit * 0.62, pressed: pressed)
            }
            .placed(at: layout.view)
            MappedButton(input: .menu, mapping: mapping, press: press) { pressed in
                RoundKey(symbol: "line.3.horizontal", size: unit * 0.62, pressed: pressed)
            }
            .placed(at: layout.menu)
            shoulder(.r).placed(at: layout.r)
            DPad(size: layout.dpad.width, mapping: mapping, press: press).placed(at: layout.dpad)
            FaceButtons(unit: unit, mapping: mapping, press: press).placed(at: layout.face)
        }
    }

    private func shoulder(_ input: ControlInput) -> some View {
        MappedButton(input: input, mapping: mapping, press: press) { pressed in
            Text(input.title)
                .font(.system(size: layout.unit * 0.3, weight: .bold, design: .rounded))
                .foregroundStyle(.white.opacity(0.9))
                .frame(width: layout.l2.width, height: layout.l2.height)
                .background(KeyFill(shape: Capsule(style: .circular), pressed: pressed))
        }
    }
}

extension View {
    fileprivate func placed(at frame: CGRect) -> some View { position(x: frame.midX, y: frame.midY) }
}

/// A touch gamepad button that does what the mapping says. A remapped button shows its binding in a small badge, and a
/// button bound to nothing dims.
private struct MappedButton<Label: View>: View {
    let input: ControlInput
    let mapping: ButtonMapping
    let press: TouchPress
    @ViewBuilder let label: (Bool) -> Label

    var body: some View {
        let action = mapping.action(for: input)
        TouchButton(input, title: input.title, press: press, label: label)
            .overlay(alignment: .topTrailing) {
                if mapping.isRemapped(input), let badge = action.badge { Badge(text: badge).offset(x: 6, y: -6) }
            }
            .opacity(action == .nothing ? 0.35 : 1)
            .accessibilityValue(mapping.isRemapped(input) ? action.title : "")
    }
}

private struct Badge: View {
    let text: String

    var body: some View {
        Text(text)
            .font(.system(size: 11, weight: .heavy, design: .rounded))
            .foregroundStyle(.black)
            .lineLimit(1)
            .fixedSize()
            .padding(.horizontal, 5)
            .frame(minWidth: 18, minHeight: 18)
            .background(.white.opacity(0.92), in: Capsule(style: .circular))
            .allowsHitTesting(false)
    }
}

/// Xbox layout: A at the bottom, B right, X left, Y top.
private struct FaceButtons: View {
    @Environment(\.accessibilityReduceTransparency) private var reduceTransparency
    @Environment(\.colorSchemeContrast) private var contrast
    let unit: CGFloat
    let mapping: ButtonMapping
    let press: TouchPress

    var body: some View {
        let spread = unit * 0.82
        ZStack {
            face(.y, Color(red: 1, green: 0.83, blue: 0.36)).offset(y: -spread)
            face(.x, Color(red: 0.36, green: 0.66, blue: 1)).offset(x: -spread)
            face(.b, Color(red: 1, green: 0.42, blue: 0.42)).offset(x: spread)
            face(.a, Color(red: 0.42, green: 0.83, blue: 0.42)).offset(y: spread)
        }
        .frame(width: unit + spread * 2, height: unit + spread * 2)
    }

    private func face(_ input: ControlInput, _ tint: Color) -> some View {
        MappedButton(input: input, mapping: mapping, press: press) { pressed in
            Text(input.title)
                .font(.system(size: unit * 0.4, weight: .heavy, design: .rounded))
                .foregroundStyle(pressed ? Color.black : tint)
                .frame(width: unit, height: unit)
                .background {
                    Circle().fill(pressed ? tint : Color.black.opacity(reduceTransparency || contrast == .increased ? 1 : 0.76))
                    Circle().strokeBorder(tint, lineWidth: contrast == .increased ? 3 : 2)
                }
        }
    }
}

/// One finger drives the whole pad, so a thumb can roll between directions. Diagonals hold two directions.
private struct DPad: View {
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    let size: CGFloat
    let mapping: ButtonMapping
    let press: TouchPress
    @State private var held: Set<ControlInput> = []

    var body: some View {
        let arm = size * 0.34
        let cross = DPadCross(arm: arm, length: size * 0.94)
        let fade = LinearGradient(stops: [
            .init(color: Color(red: 0.95, green: 0.18, blue: 0.47), location: 0.03),
            .init(color: Color(red: 0.8, green: 0.06, blue: 0.34).opacity(0.9), location: 0.17),
            .init(color: .clear, location: 0.33)
        ], startPoint: .top, endPoint: .bottom)
        ZStack {
            cross.fill(Color(red: 0.06, green: 0.07, blue: 0.11).opacity(0.85))
            ForEach(Self.directions, id: \.self) { direction in
                cross.fill(fade)
                    .rotationEffect(direction.armAngle)
                    .opacity(held.contains(direction) ? 1 : 0)
            }
            cross.stroke(.white.opacity(0.6), lineWidth: 1)
            Circle().fill(.black.opacity(0.25))
                .overlay { Circle().stroke(.white.opacity(0.25), lineWidth: 1) }
                .frame(width: arm * 0.5)
            ForEach(Self.directions, id: \.self) { direction in
                Image(systemName: "chevron.up")
                    .font(.system(size: arm * 0.38, weight: .heavy))
                    .foregroundStyle(.white.opacity(held.contains(direction) ? 1 : 0.9))
                    .offset(y: -size * 0.31)
                    .rotationEffect(direction.armAngle)
                    .opacity(mapping.action(for: direction) == .nothing ? 0.35 : 1)
            }
            // Badges sit beside each arm's outer end, unrotated so they read upright.
            ForEach(Self.directions, id: \.self) { direction in
                if mapping.isRemapped(direction), let badge = mapping.action(for: direction).badge {
                    let angle = direction.armAngle.radians
                    Badge(text: badge)
                        .offset(x: sin(angle) * size * 0.44 + cos(angle) * size * 0.17,
                                y: -cos(angle) * size * 0.44 + sin(angle) * size * 0.17)
                }
            }
        }
        .animation(reduceMotion ? nil : .easeOut(duration: 0.08), value: held)
        .frame(width: size, height: size)
        .overlay {
            TouchSurface(circular: true) { location in
                let directions = location.map {
                    dpadDirections(dx: $0.x - size / 2, dy: $0.y - size / 2, deadZone: size * 0.12)
                } ?? []
                let old = held
                held = directions
                for direction in Self.directions where old.contains(direction) && !directions.contains(direction) { press(direction, false) }
                for direction in Self.directions where directions.contains(direction) && !old.contains(direction) { press(direction, true) }
            }
        }
        .onDisappear {
            for direction in held { press(direction, false) }
            held = []
        }
        .accessibilityElement()
        .accessibilityLabel("Direction pad")
    }

    private static let directions: [ControlInput] = [.up, .right, .down, .left]
}

/// Directions for a touch offset from the pad's center, with y growing downward. Each direction covers 135 degrees,
/// so the 45 degrees between two neighbors press both.
nonisolated func dpadDirections(dx: CGFloat, dy: CGFloat, deadZone: CGFloat) -> Set<ControlInput> {
    let distance = (dx * dx + dy * dy).squareRoot()
    guard distance > deadZone else { return [] }
    let cos = dx / distance, sin = -dy / distance
    let edge = 0.38 // cos(67.5 degrees)
    var result: Set<ControlInput> = []
    if cos > edge { result.insert(.right) }
    if cos < -edge { result.insert(.left) }
    if sin > edge { result.insert(.up) }
    if sin < -edge { result.insert(.down) }
    return result
}

private extension ControlInput {
    var armAngle: Angle {
        switch self {
        case .right: .degrees(90)
        case .down: .degrees(180)
        case .left: .degrees(270)
        default: .zero
        }
    }
}

/// A plus sign with rounded corners, centered in its rect: one piece, like a controller's D-pad.
nonisolated private struct DPadCross: Shape {
    let arm: CGFloat
    let length: CGFloat

    func path(in rect: CGRect) -> Path {
        let a = arm / 2, b = length / 2
        let c = CGPoint(x: rect.midX, y: rect.midY)
        // Clockwise from the top arm's top left corner. Every third corner, where two arms meet, turns inward.
        let corners: [(CGFloat, CGFloat)] = [
            (-a, -b), (a, -b), (a, -a), (b, -a), (b, a), (a, a), (a, b), (-a, b), (-a, a), (-b, a), (-b, -a), (-a, -a),
        ]
        let points = corners.map { CGPoint(x: c.x + $0.0, y: c.y + $0.1) }
        var path = Path()
        path.move(to: CGPoint(x: c.x, y: c.y - b))
        for index in points.indices {
            let inner = index % 3 == 2
            path.addArc(tangent1End: points[(index + 1) % points.count], tangent2End: points[(index + 2) % points.count],
                        radius: arm * (inner ? 0.1 : 0.2))
        }
        path.closeSubpath()
        return path
    }
}

/// Presses when a finger lands and releases when it lifts or the system cancels the touch.
/// Each button tracks its own finger, so several can be held at once.
private struct TouchButton<Label: View>: View {
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    let control: ControlInput?
    let title: String
    let press: TouchPress
    let label: (Bool) -> Label
    @State private var pressed = false

    init(_ control: ControlInput?, title: String, press: @escaping TouchPress, @ViewBuilder label: @escaping (Bool) -> Label) {
        self.control = control
        self.title = title
        self.press = press
        self.label = label
    }

    var body: some View {
        label(pressed)
            .scaleEffect(pressed && !reduceMotion ? 0.92 : 1)
            .animation(reduceMotion ? nil : .easeOut(duration: 0.08), value: pressed)
            .overlay {
                TouchSurface { location in
                    let now = location != nil
                    guard now != pressed else { return }
                    pressed = now
                    press(control, now)
                }
            }
            .onDisappear {
                if pressed { press(control, false) }
                pressed = false
            }
            .accessibilityElement()
            .accessibilityLabel(title)
            .accessibilityAddTraits(.isButton)
    }
}

#if canImport(UIKit)
/// Reports one finger's position from the moment it lands, as it moves, and nil when it lifts or the system cancels it.
/// UIKit hands a gesture recognizer each touch as it lands. A SwiftUI DragGesture here saw a touch-down only once the
/// finger lifted, so every button pressed and released together.
private struct TouchSurface: UIViewRepresentable {
    var circular = false
    let touch: (CGPoint?) -> Void

    func makeUIView(context: Context) -> SurfaceView {
        let view = SurfaceView()
        view.backgroundColor = .clear
        view.addGestureRecognizer(TouchRecognizer())
        return view
    }

    func updateUIView(_ view: SurfaceView, context: Context) {
        view.circular = circular
        (view.gestureRecognizers?.first as? TouchRecognizer)?.report = touch
    }

    final class SurfaceView: UIView {
        var circular = false

        override func point(inside point: CGPoint, with event: UIEvent?) -> Bool {
            guard circular else { return super.point(inside: point, with: event) }
            let dx = point.x - bounds.midX, dy = point.y - bounds.midY, radius = min(bounds.width, bounds.height) / 2
            return dx * dx + dy * dy <= radius * radius
        }
    }

    /// Never recognizes, so it blocks no other gesture, and nothing else can stop it from seeing its touch.
    final class TouchRecognizer: UIGestureRecognizer {
        var report: (CGPoint?) -> Void = { _ in }
        private var finger: UITouch?

        override init(target: Any?, action: Selector?) {
            super.init(target: target, action: action)
            cancelsTouchesInView = false
            delaysTouchesBegan = false
            delaysTouchesEnded = false
        }

        override func canPrevent(_ preventedGestureRecognizer: UIGestureRecognizer) -> Bool { false }
        override func canBePrevented(by preventingGestureRecognizer: UIGestureRecognizer) -> Bool { false }

        override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent) {
            guard finger == nil, let touch = touches.first else { return }
            finger = touch
            report(touch.location(in: view))
        }

        override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent) {
            if let finger, touches.contains(finger) { report(finger.location(in: view)) }
        }

        override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent) {
            lift(touches)
        }

        override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent) { lift(touches) }

        override func reset() {
            super.reset()
            if finger != nil {
                finger = nil
                report(nil)
            }
        }

        private func lift(_ touches: Set<UITouch>) {
            guard let finger, touches.contains(finger) else { return }
            self.finger = nil
            report(nil)
            state = .failed
        }
    }
}
#else
/// The touch gamepad shows only on touch devices.
private struct TouchSurface: View {
    var circular = false
    let touch: (CGPoint?) -> Void

    var body: some View { Color.clear }
}
#endif

extension Color {
    fileprivate static let touchKey = Color(white: 0.12, opacity: 0.5)
}

#if canImport(UIKit)
private enum TouchHaptics {
    private static let generator = UIImpactFeedbackGenerator(style: .light)

    static func tap() { generator.impactOccurred(intensity: 0.7) }
}
#else
private enum TouchHaptics {
    static func tap() {}
}
#endif

private struct KeyFill<S: InsettableShape>: View {
    let shape: S
    let pressed: Bool

    var body: some View {
        // Light enough that the game shows through where the keys sit over it, with an outline that holds on any scene.
        ZStack {
            shape.fill(Color.touchKey)
            shape.fill(.white.opacity(pressed ? 0.4 : 0.04))
            shape.strokeBorder(.white.opacity(pressed ? 0.6 : 0.32), lineWidth: 1)
        }
    }
}

private struct RoundKey: View {
    let symbol: String
    let size: CGFloat
    let pressed: Bool

    var body: some View {
        Image(systemName: symbol)
            .font(.system(size: size * 0.4, weight: .semibold))
            .foregroundStyle(.white.opacity(0.9))
            .frame(width: size, height: size)
            .background(KeyFill(shape: Circle(), pressed: pressed))
    }
}

// MARK: - Cursor mode

/// Marks the trackpad below the game and says how it works. It takes no touches, so they reach the trackpad under it.
private struct TrackpadHint: View {
    var body: some View {
        let shape = RoundedRectangle(cornerRadius: 22, style: .continuous)
        VStack(spacing: 8) {
            Image(systemName: "hand.draw")
                .font(.system(size: 26, weight: .regular))
            Text("Drag to move the pointer")
                .font(.system(size: 15, weight: .semibold))
            Text("Tap to click · Touch and hold to drag\nTwo-finger tap to right click · Two fingers to scroll")
                .font(.system(size: 12))
                .multilineTextAlignment(.center)
                .opacity(0.8)
        }
        .foregroundStyle(.white.opacity(0.62))
        .padding(16)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(.white.opacity(0.05), in: shape)
        .overlay { shape.strokeBorder(.white.opacity(0.18), lineWidth: 1) }
        .allowsHitTesting(false)
        .accessibilityHidden(true)
    }
}

private struct MouseControls: View {
    let mouse: VirtualMouse
    /// The game's view in the global space, when it doesn't fill the screen as this surface does.
    let gameFrame: CGRect?
    let drawsPointer: Bool
    let send: (ControllerEvent) -> Void

    private var cursor: CGPoint { mouse.location }

    var body: some View {
        GeometryReader { geometry in
            let surface = geometry.frame(in: .global)
            let game = gameFrame ?? surface
            ZStack(alignment: .topLeading) {
                #if canImport(UIKit)
                TrackpadSurface(gameSize: game.size, handle: handle)
                #endif
                if drawsPointer {
                    PointerArrow(location: cursor, size: game.size)
                        .offset(x: game.minX - surface.minX, y: game.minY - surface.minY)
                }
            }
        }
        .ignoresSafeArea()
    }

    private func handle(_ gesture: TrackpadGesture) {
        switch gesture {
        case let .move(delta):
            moveCursor(by: delta)
            send(.pointer(PointerEvent(phase: .moved, location: cursor)))
        case let .press(phase):
            send(.pointer(PointerEvent(phase: phase, location: cursor)))
        case let .click(button):
            send(.pointer(PointerEvent(phase: .began, location: cursor, button: button)))
            send(.pointer(PointerEvent(phase: .ended, location: cursor, button: button)))
        case let .scroll(dy):
            send(.scroll(dy: dy))
        }
    }

    private func moveCursor(by delta: CGVector) {
        mouse.place(at: CGPoint(x: cursor.x + delta.dx, y: cursor.y + delta.dy))
    }
}

enum TrackpadGesture {
    /// Relative motion as a fraction of the surface size.
    case move(CGVector)
    /// Touch and hold, then drag, holds the primary button down.
    case press(PointerEvent.Phase)
    case click(PointerEvent.Button)
    /// Points, positive when the content should scroll down, as with a natural-scrolling trackpad.
    case scroll(Double)
}

#if canImport(UIKit)
import UIKit

/// SwiftUI has no two-finger tap, so the trackpad uses UIKit recognizers.
private struct TrackpadSurface: UIViewRepresentable {
    /// The game view's size. Moves are fractions of it, so the pointer travels the same distance on screen whatever the
    /// game's share of the surface.
    let gameSize: CGSize
    let handle: (TrackpadGesture) -> Void

    func makeCoordinator() -> Coordinator { Coordinator() }

    func makeUIView(context: Context) -> UIView {
        let view = UIView()
        view.backgroundColor = .clear
        view.isMultipleTouchEnabled = true
        let coordinator = context.coordinator

        let hold = UILongPressGestureRecognizer(target: coordinator, action: #selector(Coordinator.hold))
        hold.minimumPressDuration = 0.35
        hold.allowableMovement = 8
        let pan = UIPanGestureRecognizer(target: coordinator, action: #selector(Coordinator.pan))
        pan.maximumNumberOfTouches = 1
        let scroll = UIPanGestureRecognizer(target: coordinator, action: #selector(Coordinator.scroll))
        scroll.minimumNumberOfTouches = 2
        scroll.maximumNumberOfTouches = 2
        let tap = UITapGestureRecognizer(target: coordinator, action: #selector(Coordinator.tap))
        let twoFingerTap = UITapGestureRecognizer(target: coordinator, action: #selector(Coordinator.twoFingerTap))
        twoFingerTap.numberOfTouchesRequired = 2
        tap.require(toFail: twoFingerTap)
        for recognizer in [hold, pan, scroll, tap, twoFingerTap] { view.addGestureRecognizer(recognizer) }
        return view
    }

    func updateUIView(_ view: UIView, context: Context) {
        context.coordinator.handle = handle
        context.coordinator.gameSize = gameSize
    }

    final class Coordinator: NSObject {
        static let sensitivity: CGFloat = 1.6
        var handle: (TrackpadGesture) -> Void = { _ in }
        var gameSize = CGSize.zero
        private var last: CGPoint = .zero

        private func normalized(_ x: CGFloat, _ y: CGFloat) -> CGVector {
            guard gameSize.width > 0, gameSize.height > 0 else { return .zero }
            return CGVector(dx: x / gameSize.width * Self.sensitivity, dy: y / gameSize.height * Self.sensitivity)
        }

        // Pans read the translation on every state with one, so a short flick that goes straight from began to ended still counts.
        private static let moving: Set<UIGestureRecognizer.State> = [.began, .changed, .ended]

        @objc func pan(_ recognizer: UIPanGestureRecognizer) {
            guard Self.moving.contains(recognizer.state) else { return }
            let translation = recognizer.translation(in: recognizer.view)
            recognizer.setTranslation(.zero, in: recognizer.view)
            handle(.move(normalized(translation.x, translation.y)))
        }

        @objc func hold(_ recognizer: UILongPressGestureRecognizer) {
            let point = recognizer.location(in: recognizer.view)
            switch recognizer.state {
            case .began: handle(.press(.began))
            case .changed: handle(.move(normalized(point.x - last.x, point.y - last.y)))
            case .ended: handle(.press(.ended))
            case .cancelled, .failed: handle(.press(.cancelled))
            default: break
            }
            last = point
        }

        @objc func scroll(_ recognizer: UIPanGestureRecognizer) {
            guard Self.moving.contains(recognizer.state) else { return }
            let translation = recognizer.translation(in: recognizer.view)
            guard translation.y != 0 else { return }
            recognizer.setTranslation(.zero, in: recognizer.view)
            handle(.scroll(-translation.y))
        }

        @objc func tap(_ recognizer: UITapGestureRecognizer) { handle(.click(.primary)) }
        @objc func twoFingerTap(_ recognizer: UITapGestureRecognizer) { handle(.click(.secondary)) }
    }
}
#endif
