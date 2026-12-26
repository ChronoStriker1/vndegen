import ControllerUI
import SwiftUI

struct AirPlayView: View {
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    @Environment(\.hubMetrics) private var metrics
    let menu: PlayerMenu
    let airPlay: AirPlayOutput
    let showsFocus: Bool
    let onChoose: (AirPlayDevice) -> Void
    let onBack: () -> Void
    @State private var code = ""

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Button(action: onBack) {
                HStack(spacing: 8) {
                    Image(systemName: "chevron.left").font(.system(size: 15, weight: .bold))
                    Text("AirPlay").font(.display(17, weight: .heavy))
                }
                .foregroundStyle(.white)
                .frame(minHeight: 44)
                .contentShape(.rect)
            }
            .buttonStyle(.plain)
            .accessibilityLabel("Back to the VNDegen menu")
            if airPlay.devices.isEmpty {
                HStack(spacing: 10) {
                    ProgressView().controlSize(.small)
                    Text("Looking for AirPlay devices…")
                }
                .font(.system(size: 14))
                .foregroundStyle(Theme.secondaryText)
                .frame(maxWidth: .infinity, minHeight: 44, alignment: .leading)
            } else {
                ScrollViewReader { proxy in
                    ScrollView {
                        VStack(spacing: 4) {
                            ForEach(airPlay.devices) { row($0).id($0.id) }
                        }
                        .padding(4)
                    }
                    .scrollIndicators(.hidden)
                    .onChange(of: menu.airPlayFocus) { _, focus in
                        withAnimation(reduceMotion ? nil : .easeOut(duration: 0.15)) { proxy.scrollTo(focus) }
                    }
                }
                .frame(maxHeight: max(120, metrics.size.height - 280))
                .fixedSize(horizontal: false, vertical: true)
            }
            steadyRow
            if let failure = airPlay.failure {
                Text(failure)
                    .font(.system(size: 13))
                    .foregroundStyle(Theme.secondaryText)
                    .fixedSize(horizontal: false, vertical: true)
            }
        }
        .frame(width: min(380, max(0, metrics.size.width - 64)))
        .alert(asksPassword ? "AirPlay password" : "AirPlay code", isPresented: Binding(get: { asks }, set: { _ in })) {
            TextField(asksPassword ? "Password" : "Code", text: $code)
                #if os(iOS)
                .keyboardType(asksPassword ? .default : .numberPad)
                #endif
            Button("Connect") {
                airPlay.enter(code)
                code = ""
            }
            Button("Cancel", role: .cancel) {
                airPlay.stop()
                code = ""
            }
        } message: {
            let name = airPlay.device?.name ?? "the TV"
            Text(asksPassword ? "Enter the AirPlay password for \(name)." : "Enter the code shown on \(name).")
        }
    }

    private var asksPassword: Bool { airPlay.state == .password }
    private var asks: Bool { airPlay.state == .code || asksPassword }

    private var steadyRow: some View {
        let focused = showsFocus && menu.airPlayFocus == AirPlayOutput.steadyRow
        return Button { airPlay.isSteady.toggle() } label: {
            HStack(spacing: 10) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("Steadier picture and sound").font(.system(size: 14, weight: .semibold))
                    Text("For a TV that stutters. Adds a little delay the next time you connect.")
                        .font(.system(size: 12))
                        .opacity(0.7)
                        .fixedSize(horizontal: false, vertical: true)
                }
                Spacer(minLength: 8)
                Image(systemName: airPlay.isSteady ? "checkmark.circle.fill" : "circle").font(.system(size: 18))
            }
            .foregroundStyle(focused ? .black : .white)
            .padding(.horizontal, 14)
            .padding(.vertical, 8)
            .frame(maxWidth: .infinity, minHeight: 44, alignment: .leading)
            .background(focused ? AnyShapeStyle(.white) : AnyShapeStyle(.clear), in: .rect(cornerRadius: 12, style: .continuous))
            .contentShape(.rect)
        }
        .buttonStyle(.plain)
        .accessibilityAddTraits(airPlay.isSteady ? .isSelected : [])
        .onHover { if $0 { menu.airPlayFocus = AirPlayOutput.steadyRow } }
    }

    private func row(_ device: AirPlayDevice) -> some View {
        let focused = showsFocus && menu.airPlayFocus == device.id
        return Button { onChoose(device) } label: {
            HStack(spacing: 10) {
                Image(systemName: device.txt["model"]?.hasPrefix("Mac") == true ? "desktopcomputer" : "tv")
                    .font(.system(size: 15, weight: .semibold))
                    .frame(width: 22)
                Text(device.name)
                    .font(.system(size: 15, weight: .semibold))
                    .lineLimit(1)
                Spacer(minLength: 8)
                if airPlay.device?.id == device.id { ProgressView().controlSize(.small) }
            }
            .foregroundStyle(focused ? .black : .white)
            .padding(.horizontal, 14)
            .frame(maxWidth: .infinity, minHeight: 44, alignment: .leading)
            .background(focused ? AnyShapeStyle(.white) : AnyShapeStyle(Theme.surface), in: .rect(cornerRadius: 12, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: 12, style: .continuous).strokeBorder(focused ? .white : Theme.stroke) }
            .contentShape(.rect)
        }
        .buttonStyle(.plain)
        .onHover { if $0 { menu.airPlayFocus = device.id } }
    }
}
