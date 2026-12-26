import SwiftUI

public enum HubPalette {
    public static let background = Color(red: 0.035, green: 0.035, blue: 0.06)
    public static let surface = Color.white.opacity(0.07)
    public static let stroke = Color.white.opacity(0.12)
    public static let accent = Color(red: 1.0, green: 0.25, blue: 0.5)
    public static let actionFill = Color(red: 0.76, green: 0.04, blue: 0.33)
    public static let secondaryText = Color.white.opacity(0.78)
    public static let tertiaryText = Color.white.opacity(0.64)
    public static let focusAnimation = Animation.spring(response: 0.28, dampingFraction: 0.78)
}

public struct HubButtonStyle: ButtonStyle {
    public enum Kind { case primary, secondary, icon, destructive }
    public let kind: Kind
    public let focused: Bool
    public let dimsWhenDisabled: Bool
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    @Environment(\.isEnabled) private var isEnabled

    public init(kind: Kind, focused: Bool = false, dimsWhenDisabled: Bool = false) {
        self.kind = kind
        self.focused = focused
        self.dimsWhenDisabled = dimsWhenDisabled
    }

    public func makeBody(configuration: Configuration) -> some View {
        // Circular, not the default continuous style: issue 10's lines show at a capsule's ends on real devices.
        let shape = kind == .icon ? AnyShape(Circle()) : AnyShape(Capsule(style: .circular))
        configuration.label
            .font(.system(size: kind == .primary ? 17 : 15, weight: .bold))
            .foregroundStyle(kind == .primary || kind == .destructive ? .white : (focused ? .black : .white))
            .padding(.horizontal, kind == .icon ? 0 : (kind == .primary ? 28 : 18))
            .frame(minWidth: kind == .icon ? 44 : nil, minHeight: kind == .primary ? 52 : 44)
            .background {
                switch kind {
                case .primary: shape.fill(HubPalette.actionFill)
                case .destructive: shape.fill(Color(red: 0.75, green: 0.12, blue: 0.15))
                case .secondary, .icon:
                    if focused { shape.fill(.white) } else { shape.fill(.ultraThinMaterial).overlay(shape.fill(.white.opacity(0.06))) }
                }
            }
            .overlay { shape.stroke(focused ? .white : HubPalette.stroke, lineWidth: focused ? (kind == .primary || kind == .destructive ? 3 : 0) : 1) }
            .contentShape(shape)
            .opacity(!dimsWhenDisabled || isEnabled ? 1 : 0.4)
            .opacity(reduceMotion && configuration.isPressed ? 0.7 : 1)
            .scaleEffect(reduceMotion ? 1 : configuration.isPressed ? 0.95 : (focused ? 1.06 : 1))
            .shadow(color: focused ? HubPalette.accent.opacity(kind == .primary ? 0.7 : 0.35) : .clear, radius: 16)
            .animation(HubPalette.focusAnimation, value: focused)
            .animation(HubPalette.focusAnimation, value: configuration.isPressed)
    }
}
