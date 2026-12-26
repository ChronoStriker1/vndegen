import ControllerUI
import SwiftUI
import VNCore
import GameInput
import Lock

/// Hosts a running engine session full screen, with touch controls and the hub menu over it.
struct PlayerView: View {
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    let hub: Hub
    let session: any EngineSession
    @Environment(Navigator.self) private var nav
    @State private var menu = PlayerMenu()
    @State private var mappingEditor: ButtonMappingEditor?
    /// Asks the game for its Game commands while VNDegen's menu is open.
    @State private var menuLoad: Task<Void, Never>?
    @AppStorage(ControlMethod.storageKey) private var defaultMethod = ControlMethod.automatic
    @AppStorage(SideCameraPicture.storageKey) private var picture = SideCameraPicture.fullWidth
    /// Whether the menu or the unlock screen has input rather than the game. Nil until the view first takes input.
    @State private var navigating: Bool?
    @State private var needsRotation = false
    /// The game view's frame in the global space, for touch controls that keep below it.
    @State private var gameFrame = CGRect.zero
    @State private var pictureSize: CGSize?
    @State private var airPlay = AirPlayOutput()
    @Environment(\.scenePhase) private var scenePhase
    @Environment(\.hubMetrics) private var metrics

    var body: some View {
        ZStack {
            SessionViewHost(session: session, orientation: orientation)
                .accessibilityHidden(menu.isOpen || isCovered)
                .onGeometryChange(for: CGRect.self) { $0.frame(in: .global) } action: { gameFrame = $0 }
                .modifier(GamePane(height: gamePaneHeight, top: gamePaneTop, clearance: metrics.gameClearance(picture, pictureSize: pictureSize)))
            #if os(iOS)
            if airPlay.isPlaying { Color.black.ignoresSafeArea() }
            #endif
            if !menu.isOpen, !isCovered, !session.drawsOwnMenu {
                // The same frame as the game's view, so its normalized locations match the game's.
                PointerView(mouse: hub.input.mouse, drawsArrow: overlayMode != .cursor && !onTV)
                    .modifier(GamePane(height: gamePaneHeight, top: gamePaneTop, clearance: metrics.gameClearance(picture, pictureSize: pictureSize)))
            }
            #if os(iOS)
            if #available(iOS 26, *), OrientationLock.usesSceneLock {
                // Full size so every window resize lays it out again.
                SceneOrientationLock(orientation: orientation, needsRotation: $needsRotation)
                    .ignoresSafeArea()
                    .allowsHitTesting(false)
            }
            if needsRotation, !onTV {
                RotateHint(orientation: orientation)
                    .transition(.opacity.combined(with: .scale(scale: 0.96)))
            }
            if overlayMode == .off {
                // Swallows touches above the game. Disabling interaction on the game view would cut off its keyboard too.
                Color.clear
                    .contentShape(.rect)
                    .gesture(DragGesture(minimumDistance: 0))
                    .ignoresSafeArea()
            }
            if let overlayMode, overlayMode.hasOverlay {
                // In a short iPad window the gamepad's top row would reach the window's controls. The cursor's pad covers
                // the whole screen, so it keeps the full height, and its Home button sits in the other corner.
                TouchControlsOverlay(mode: overlayMode, mapping: mapping, input: hub.input,
                                     gameFrame: onTV || gamePaneHeight == nil && metrics.landscapeSideCamera == nil ? nil : gameFrame,
                                     controlsBelowGame: onTV ? overlayMode == .cursor : gamePaneHeight != nil,
                                     keepClear: metrics.occlusions, drawsPointer: !onTV)
                    .padding(.top, overlayMode == .gamepad ? metrics.cornerClearance : 0)
                    // Below the game, a side inset's camera is up beside the game, so the gamepad keeps the safe area's
                    // width but sits in the middle of the screen. The cursor's pad keeps the whole screen. The on-screen
                    // keyboard covers the controls rather than pushing them up over the game.
                    .padding(.horizontal, gamePaneHeight == nil || overlayMode != .gamepad ? 0
                             : (metrics.insets.leading + metrics.insets.trailing) / 2)
                    .ignoresSafeArea(gamePaneHeight != nil || overlayMode == .gamepad && controlsAcrossCamera ? .container : [],
                                     edges: .horizontal)
                    .ignoresSafeArea(gamePaneHeight == nil ? [] : .keyboard)
            }
            if hub.input.mouse.showsKeyboard, !menu.isOpen, !isCovered {
                KeyboardBridge(session: session) { hub.input.mouse.hideKeyboard() }
                    .frame(width: 1, height: 1)
                    .allowsHitTesting(false)
                    .accessibilityHidden(true)
            }
            if onTV, overlayMode == .off {
                PlayingOnTV(name: airPlay.device?.name ?? "TV")
            }
            #endif
            if menu.isOpen {
                PlayerMenuView(menu: menu, title: title, method: method, showsFocus: hub.input.lastInputKind != .touch,
                               onResume: resume, onQuit: hub.endSession, onMethod: setMethod, onMapping: openMapping,
                               onGameItem: choose, onCheats: openCheats,
                               picture: picture, onPicture: { picture = $0 },
                               airPlay: airPlay, onAirPlay: openAirPlay, onAirPlayDevice: playOnTV, onAirPlayBack: closeAirPlay)
                    .besideSideCamera(metrics)
                    .accessibilityAddTraits(.isModal)
                    .transition(.opacity)
            } else if overlayMode?.hasOverlay != true {
                // The touch overlays have their own Home button. Without one, this small button is how touch and pointer
                // users get back to the menu.
                MenuButton(corner: game?.menuButtonCorner ?? .standard, metrics: metrics, action: menuButton,
                           move: setMenuButtonCorner)
                    .ignoresSafeArea(controlsAcrossCamera ? .container : [], edges: .horizontal)
            }
            if isCovered {
                // Recreated when the app becomes active, so the Face ID prompt starts in the foreground rather than
                // failing while the app is still in the background.
                unlockView
                    .id(scenePhase == .active)
                    .transition(.opacity)
            }
        }
        // The game and the touch gamepad get touches near the screen edges at once. iOS otherwise holds them while its own
        // edge gestures, such as the Home indicator's, decide.
        #if os(iOS)
        .defersSystemGestures(on: .all)
        #endif
        .animation(reduceMotion ? nil : .easeOut(duration: 0.2), value: menu.isOpen)
        .animation(.easeOut(duration: 0.2), value: isCovered)
        .animation(.easeOut(duration: 0.25), value: needsRotation)
        .background(.black)
        #if os(macOS)
        .background(WindowButtonsHider(hidden: !menu.isOpen))
        #endif
        .sheet(item: $mappingEditor) { editor in
            ButtonMappingSheet(editor: editor) { mappingEditor = nil }
                .sheetSideBar()
                .environment(\.hubMetrics, metrics.besideSideCamera)
                .environment(hub)
                .environment(nav)
        }
        .onAppear {
            readPictureSize()
            #if DEBUG
            if Self.airPlayTo != nil { airPlay.look() }
            #endif
            hub.input.mouse.start()
            applyInputMode()
            #if os(iOS)
            OrientationLock.apply(orientation)
            #endif
        }
        // Typing on the Cheats page's keyboard reaches its text field rather than the menu, as in the hub's sheets.
        .onChange(of: menu.page == .cheats && menu.cheats?.keyboard != nil) { _, typing in
            if menu.isOpen { hub.input.translatesKeyboard = !typing }
        }
        .onChange(of: metrics.landscapeSideCamera != nil, initial: true) { _, offers in menu.offersPicture = offers }
        .onChange(of: mapping) { _, mapping in
            if navigating == false { hub.input.buttonMapping = mapping }
        }
        .onReceive(NotificationCenter.default.publisher(for: .gamePictureSizeChanged, object: session.view)) { _ in readPictureSize() }
        .onChange(of: isCovered, initial: true) { _, covered in
            applyInputMode()
            if covered {
                session.setPaused(true)
            } else if !menu.isOpen {
                session.setPaused(false)
            }
        }
        .onChange(of: airPlay.devices) { _, devices in
            if menu.airPlayFocus != AirPlayOutput.steadyRow, !devices.contains(where: { $0.id == menu.airPlayFocus }) { menu.airPlayFocus = devices.first?.id }
            #if DEBUG
            if airPlay.state == .off, airPlay.failure == nil, let device = devices.first(where: { $0.name == Self.airPlayTo }) {
                airPlay.play(session, on: device)
            }
            #endif
        }
        .onChange(of: airPlay.isPlaying) { _, isPlaying in
            if isPlaying, menu.page == .airPlay { resume() }
        }
        .onChange(of: onTV && overlayMode == .cursor, initial: true) { _, shows in session.tv?.tvShowsPointer = shows }
        .onDisappear { airPlay.close() }
        #if os(iOS)
        .onDisappear { OrientationLock.apply(nil) }
        // The game's view takes the keyboard back from the on-screen keyboard, so a hardware keyboard reaches it again.
        .onChange(of: hub.input.mouse.showsKeyboard) { _, shows in
            if !shows, !menu.isOpen { session.view.becomeFirstResponder() }
        }
        .onReceive(NotificationCenter.default.publisher(for: .gameWantsKeyboard, object: session)) { note in
            if note.userInfo?["wants"] as? Bool == true { hub.input.mouse.showKeyboard() } else { hub.input.mouse.hideKeyboard() }
        }
        #endif
    }

    private var onTV: Bool {
        #if os(iOS)
        airPlay.isPlaying
        #else
        false
        #endif
    }

    #if DEBUG
    private static let airPlayTo = UserDefaults.standard.string(forKey: "airPlayTo")
    #endif

    private func openAirPlay() {
        if airPlay.isPlaying {
            airPlay.stop()
            return resume()
        }
        airPlay.look()
        menu.airPlayFocus = airPlay.devices.first?.id
        menu.page = .airPlay
    }

    private func playOnTV(_ device: AirPlayDevice) {
        if airPlay.device?.id == device.id { airPlay.stop() } else { airPlay.play(session, on: device) }
    }

    private func closeAirPlay() {
        if !airPlay.isPlaying { airPlay.stop() }
        menu.page = .main
        menu.focus = .airPlay
    }

    private func navigateAirPlay(_ button: VirtualButton) {
        let rows = airPlay.devices.map(\.id) + [AirPlayOutput.steadyRow]
        let index = rows.firstIndex { $0 == menu.airPlayFocus } ?? 0
        switch button {
        case .up: menu.airPlayFocus = rows[max(0, index - 1)]
        case .down: menu.airPlayFocus = rows[min(rows.count - 1, index + 1)]
        case .confirm where rows[index] == AirPlayOutput.steadyRow: airPlay.isSteady.toggle()
        case .confirm: playOnTV(airPlay.devices[index])
        case .cancel, .left: closeAirPlay()
        case .hub, .menu: resume()
        default: break
        }
    }

    private var game: Game? {
        guard case let .playing(id, _) = hub.screen else { return nil }
        return hub.library.game(id)
    }

    private var orientation: PlayOrientation { game?.orientation ?? PlayOrientation.setting }

    private var method: ControlMethod { game?.controlMethod ?? defaultMethod }

    private var mapping: ButtonMapping { game.map { hub.layouts.mapping(for: $0, in: hub.library) } ?? ButtonMapping() }

    /// What touches do in the game under its control method. Nil for a game that reads touches itself, and on a Mac,
    /// which has no touch screen.
    private var touchMode: TouchControlsMode? {
        #if os(iOS)
        guard !session.drawsOwnMenu else { return nil }
        let controllerConnected = !hub.input.controllerNames.isEmpty
        if onTV { return method.tvControls(lastInput: hub.input.lastInputKind, controllerConnected: controllerConnected) }
        return method.touchControls(lastInput: hub.input.lastInputKind, controllerConnected: controllerConnected)
        #else
        return nil
        #endif
    }

    /// What touches do in the game now. Nil while the menu or the unlock screen covers it.
    private var overlayMode: TouchControlsMode? { menu.isOpen || isCovered ? nil : touchMode }

    private var controlsAcrossCamera: Bool { gamePaneHeight == nil && metrics.controlsAcrossSideCamera(picture) }

    /// The game's height when it sits at the top of a portrait screen or window, above touch controls that would otherwise
    /// cover it. Nil when it fills the screen, as in landscape, and when the controls would leave the game no room.
    /// The hub doesn't know the game's shape, so the pane is at most 4:3, which a 4:3 game fills and a wider one fills
    /// across. It follows the control method rather than the menu, so opening the menu leaves the game where it is.
    private var gamePaneHeight: CGFloat? {
        guard !onTV, let touchMode, touchMode.hasOverlay, metrics.fullHeight > metrics.fullWidth else { return nil }
        // From the full height and an allowance for the Home indicator, because the on-screen keyboard changes the
        // bottom inset and shouldn't move the game.
        let controls = TouchControlsOverlay.portraitControlsHeight(touchMode, width: metrics.size.width) + 34
        let height = min(metrics.fullWidth * 0.75, metrics.fullHeight - gamePaneTop - controls)
        return height > 0 ? height : nil
    }

    /// Where the game starts when it sits above the controls: below the camera housing. The iPhone Duo's inner display
    /// holds its camera in a side inset rather than the top one, near the top, within a square as tall as the inset is
    /// wide, so the game starts below that square.
    private var gamePaneTop: CGFloat { max(metrics.insets.top, metrics.insets.leading, metrics.insets.trailing) }

    private var title: String { game.map(hub.displayTitle) ?? "" }

    /// A hidden game stays paused behind the unlock screen while the library is locked, such as after the app went to
    /// the background mid-game. Ending the session instead would lose progress the game has not saved.
    private var isCovered: Bool { game?.isLocked == true && !hub.lock.isUnlocked }

    /// Unlocking resumes the game. Cancel quits to the library through the normal path, so play time is recorded.
    private var unlockView: UnlockView {
        UnlockView(lock: hub.lock) { unlocked in
            if !unlocked { hub.endSession() }
        }
    }

    /// The game's input consumer. The VNDegen menu button never reaches the game.
    private func play(_ event: ControllerEvent) {
        if case let .button(.hub, pressed) = event {
            if pressed { openMenu() }
        } else {
            session.send(event)
        }
    }

    /// The input consumer while the menu or the unlock screen is up.
    private func navigate(_ event: ControllerEvent) {
        if isCovered {
            unlockView.handle(event)
            return
        }
        guard case let .button(button, pressed: true) = event else { return }
        if let mappingEditor {
            if let keyboard = mappingEditor.keyboard {
                keyboard.handle(button)
                return
            }
            if !mappingEditor.handle(button), button == .cancel || button == .hub { self.mappingEditor = nil }
            return
        }
        switch menu.page {
        case .main: break
        case .game: return navigateGameMenu(button)
        case .cheats: return navigateCheats(button)
        case .airPlay: return navigateAirPlay(button)
        }
        let items = menu.items(for: method)
        let index = items.firstIndex(of: menu.focus) ?? 0
        switch button {
        case .up: menu.focus = items[max(0, index - 1)]
        case .down: menu.focus = items[min(items.count - 1, index + 1)]
        case .left, .right:
            switch menu.focus {
            case .method: setMethod(method.stepped(by: button == .left ? -1 : 1))
            case .mouseStyle: setMethod(method.switchingMouseStyle)
            case .picture: picture = picture.other
            case .resume, .airPlay, .gameMenu, .cheats, .quit, .controllerMouse, .mapping: break
            }
        case .confirm:
            switch menu.focus {
            case .resume: resume()
            case .airPlay: openAirPlay()
            case .gameMenu: menu.openGameMenu()
            case .cheats: openCheats()
            case .quit: hub.endSession()
            case .method: setMethod(method.stepped(by: 1))
            case .controllerMouse: setMethod(method.togglingMouse)
            case .mouseStyle: setMethod(method.switchingMouseStyle)
            case .mapping: openMapping()
            case .picture: picture = picture.other
            }
        case .cancel, .hub, .menu: resume()
        default: break
        }
    }

    /// Up and down move through the current level of Game commands, and confirm opens a submenu or runs a command. Cancel goes
    /// back a level, and from the top back to VNDegen's menu.
    private func navigateGameMenu(_ button: VirtualButton) {
        switch button {
        case .up: menu.moveGameFocus(by: -1)
        case .down: menu.moveGameFocus(by: 1)
        case .confirm: if let item = menu.focusedGameItem { choose(item) }
        case .right: if let item = menu.focusedGameItem, case .submenu = item.kind { choose(item) }
        case .cancel, .left: menu.gameBack()
        case .hub, .menu: resume()
        default: break
        }
    }

    /// A command closes VNDegen's menu and the game runs it as it resumes, as a PC game runs a menu bar command once its
    /// menu closes. The command can open the game's own screens and dialogs, which need the game running.
    private func choose(_ item: GameMenuItem) {
        guard item.isEnabled else { return }
        switch item.kind {
        case .submenu: menu.openSubmenu(item)
        case .command:
            session.chooseGameMenuItem(item.id)
            resume()
        case .separator: break
        }
    }

    /// The page keeps its tab and search while the game runs, and reads the game again each time it opens.
    private func openCheats() {
        guard let cheats = session.cheats, let game else { return }
        if menu.cheats == nil {
            let id = game.id
            menu.cheats = CheatsPage(cheats: cheats, settings: game.cheats ?? CheatSettings()) { [hub] settings in
                hub.library.update(id) { $0.cheats = settings }
            }
        }
        // Opened with a controller or the keyboard, the page shows its focus ring at once, as the menu does, so the
        // first press moves it.
        if hub.input.lastInputKind != .touch { menu.cheats?.focus.showsFocus = true }
        menu.page = .cheats
    }

    /// The home button resumes the game, and so does Menu unless the keyboard, where it finishes typing, is open.
    private func navigateCheats(_ button: VirtualButton) {
        guard let cheats = menu.cheats else { return menu.closeCheats() }
        if button == .hub || (button == .menu && cheats.keyboard == nil) { return resume() }
        if !cheats.handle(button) { menu.closeCheats() }
    }

    private func menuButton() {
        if session.drawsOwnMenu {
            session.send(.button(.hub, pressed: true))
            session.send(.button(.hub, pressed: false))
        } else {
            openMenu()
        }
    }

    /// Takes input from the game before pausing it, so the game handles the releases of the buttons it holds.
    private func openMenu() {
        menu.focus = .resume
        menu.page = .main
        menu.isOpen = true
        menu.offersCheats = session.cheats != nil
        menu.offersAirPlay = session.tv != nil
        applyInputMode()
        session.setPaused(true)
        menu.gameItems = []
        menuLoad?.cancel()
        menuLoad = Task {
            let items = await session.gameMenu()
            guard !Task.isCancelled, menu.isOpen else { return }
            menu.gameItems = items
        }
    }

    private func resume() {
        mappingEditor = nil
        menuLoad?.cancel()
        if airPlay.state != .playing { airPlay.stop() }
        menu.page = .main
        menu.isOpen = false
        applyInputMode()
        session.setPaused(false)
    }

    /// Saved on the game, so the method sticks the next time it plays too.
    /// A menu row the new method hides hands focus to the methods row.
    private func setMethod(_ method: ControlMethod) {
        guard let id = game?.id else { return }
        hub.library.update(id) { $0.controlMethod = method }
        if !menu.items(for: method).contains(menu.focus) { menu.focus = .method }
    }

    private func readPictureSize() {
        pictureSize = (session.view as? GamePictureSource)?.pictureSize
    }

    private func setMenuButtonCorner(_ corner: MenuButtonCorner) {
        guard let id = game?.id else { return }
        hub.library.update(id) { $0.menuButtonCorner = corner }
    }

    private func openMapping() {
        guard let id = game?.id else { return }
        mappingEditor = ButtonMappingEditor(library: hub.library, layouts: hub.layouts, gameID: id)
    }

    /// The game reads the keyboard itself and wants raw presses through its own button mapping. The menu and the unlock
    /// screen want translated, repeating navigation in the hub's own layout. Each switch replaces the input consumer, which
    /// releases everything the outgoing one holds and keeps buttons still held silent until they are pressed again. A
    /// game that reads controllers itself gets none from the hub, so no press reaches it twice.
    private func applyInputMode() {
        let navigating = menu.isOpen || isCovered
        guard navigating != self.navigating else { return }
        self.navigating = navigating
        hub.input.onEvent = navigating ? navigate : session.drawsOwnMenu ? nil : play
        hub.input.translatesKeyboard = navigating
        hub.input.repeatsDirections = navigating
        hub.input.buttonMapping = navigating ? nil : mapping
    }
}

@MainActor
@Observable
final class PlayerMenu {
    enum Item { case resume, airPlay, gameMenu, cheats, quit, method, controllerMouse, mouseStyle, mapping, picture }
    /// What the menu's card shows: its main buttons, or a page that one of them opened.
    enum Page { case main, game, cheats, airPlay }

    /// Top to bottom. Game commands show when the game has any. The control method only matters on a touch device.
    func items(for method: ControlMethod) -> [Item] {
        let session: [Item] = [.resume] + (offersAirPlay ? [.airPlay] : []) + (gameItems.isEmpty ? [] : [.gameMenu]) + (offersCheats ? [.cheats] : []) + [.quit]
        guard Platform.current == .iOS else { return session + [.mapping] }
        var items = session + [.method]
        if method.kind == .controller { items.append(.controllerMouse) }
        if method.mouse != nil { items.append(.mouseStyle) }
        return items + [.mapping] + (offersPicture ? [.picture] : [])
    }

    var isOpen = false
    var page = Page.main
    var focus = Item.resume
    /// The game's own menu, read from the game each time this menu opens.
    var gameItems: [GameMenuItem] = []
    /// The submenus open in Game commands, outermost first, and empty at its top.
    var gamePath: [GameMenuItem] = []
    var gameFocus: GameMenuItem.ID?
    var offersCheats = false
    var offersPicture = false
    var offersAirPlay = false
    var airPlayFocus: AirPlayDevice.ID?
    /// The Cheats page, made the first time it opens.
    var cheats: CheatsPage?

    func closeCheats() {
        page = .main
        focus = .cheats
    }

    /// What Game commands show now.
    var gameLevel: [GameMenuItem] { gamePath.last?.items ?? gameItems }

    var focusedGameItem: GameMenuItem? { gameLevel.first { $0.id == gameFocus } }

    func openGameMenu() {
        page = .game
        gamePath = []
        gameFocus = Self.firstChoice(gameItems)
    }

    func openSubmenu(_ item: GameMenuItem) {
        gamePath.append(item)
        gameFocus = Self.firstChoice(item.items)
    }

    /// Up a level, with focus on the submenu just left. From the top, back to VNDegen's menu.
    func gameBack() {
        if let left = gamePath.popLast() {
            gameFocus = left.id
        } else {
            page = .main
            focus = .gameMenu
        }
    }

    /// Separators take no focus. Disabled items do, so a controller shows them as a mouse would, and choosing them
    /// does nothing.
    func moveGameFocus(by step: Int) {
        let choices = gameLevel.filter { $0.kind != .separator }
        guard !choices.isEmpty else { return }
        let index = choices.firstIndex { $0.id == gameFocus } ?? (step > 0 ? -1 : choices.count)
        gameFocus = choices[min(choices.count - 1, max(0, index + step))].id
    }

    private static func firstChoice(_ items: [GameMenuItem]) -> GameMenuItem.ID? {
        items.first { $0.kind != .separator }?.id
    }
}

private struct PlayerMenuView: View {
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    @Environment(\.hubMetrics) private var metrics
    let menu: PlayerMenu
    let title: String
    let method: ControlMethod
    let showsFocus: Bool
    let onResume: () -> Void
    let onQuit: () -> Void
    let onMethod: (ControlMethod) -> Void
    let onMapping: () -> Void
    let onGameItem: (GameMenuItem) -> Void
    let onCheats: () -> Void
    let picture: SideCameraPicture
    let onPicture: (SideCameraPicture) -> Void
    let airPlay: AirPlayOutput
    let onAirPlay: () -> Void
    let onAirPlayDevice: (AirPlayDevice) -> Void
    let onAirPlayBack: () -> Void
    @State private var cardSize = CGSize.zero

    var body: some View {
        ZStack {
            Rectangle().fill(.black.opacity(0.55)).ignoresSafeArea()
                .onTapGesture(perform: onResume)
                .accessibilityHidden(true)
            Group {
                switch menu.page {
                case .main: card
                case .game:
                    GameMenuView(menu: menu, showsFocus: showsFocus, onChoose: onGameItem)
                        .padding(isNarrow ? 20 : 28)
                case .cheats:
                    if let cheats = menu.cheats {
                        CheatsView(page: cheats, showsFocus: showsFocus) { menu.closeCheats() }
                            .padding(isNarrow || metrics.isShort ? 16 : 28)
                    }
                case .airPlay:
                    AirPlayView(menu: menu, airPlay: airPlay, showsFocus: showsFocus, onChoose: onAirPlayDevice, onBack: onAirPlayBack)
                        .padding(isNarrow ? 20 : 28)
                }
            }
            .background(.regularMaterial, in: .rect(cornerRadius: 24, style: .continuous))
            .overlay { RoundedRectangle(cornerRadius: 24, style: .continuous).strokeBorder(Theme.stroke) }
            .padding(12)
            // The cards reach across a side camera's inset, so they keep below the camera.
            .padding(.top, metrics.acrossSideCamera ? metrics.cornerClearance : 0)
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .outOfFold(vertical: .trailing, horizontal: .bottom)
        }
        .onScreenKeyboard(menu.page == .cheats ? menu.cheats?.keyboard : nil)
    }

    private var card: some View {
        // Side by side when a landscape phone or a short window has no room for one column, and is wide enough for
        // two: the columns' 220 pt buttons, spacing and padding need about 620 pt. Not ViewThatFits: after a tap on
        // Quit inside its second choice, SwiftUI kept the player in place, so the next game reused this view and
        // never started.
        let sideBySide = metrics.isShort && metrics.size.width >= 640
        let layout = sideBySide ? AnyLayout(HStackLayout(alignment: .center, spacing: 28)) : AnyLayout(VStackLayout(spacing: 18))
        return ScrollViewReader { proxy in
            ScrollView(.vertical) {
                layout {
                    session
                    VStack(spacing: 18) {
                        controls
                        if menu.items(for: method).contains(.picture) { pictureFit }
                    }
                }
                .padding(isNarrow ? 20 : 28)
                .onGeometryChange(for: CGSize.self) { $0.size } action: { cardSize = $0 }
            }
            .scrollBounceBehavior(.basedOnSize)
            .frame(width: cardSize == .zero ? nil : cardSize.width)
            .frame(maxHeight: cardSize == .zero ? nil : cardSize.height)
            .onChange(of: menu.focus) { _, focus in
                withAnimation(reduceMotion ? nil : Theme.focusAnimation) { proxy.scrollTo(focus, anchor: .center) }
            }
        }
    }

    private var session: some View {
        VStack(spacing: 14) {
            Wordmark().padding(.bottom, 4)
            Text(title)
                .font(.system(size: 15, weight: .semibold))
                .foregroundStyle(Theme.secondaryText)
                .lineLimit(1)
            menuButton("Resume", systemImage: "play.fill", item: .resume, kind: .primary, action: onResume)
            if menu.offersAirPlay {
                menuButton(airPlay.isPlaying ? "Stop AirPlay" : "AirPlay", systemImage: "airplay.video", item: .airPlay, action: onAirPlay)
            }
            if !menu.gameItems.isEmpty {
                menuButton("Game commands", systemImage: "list.bullet", item: .gameMenu, action: menu.openGameMenu)
            }
            if menu.offersCheats {
                menuButton("Cheats", systemImage: "wand.and.stars", item: .cheats, action: onCheats)
            }
            menuButton("Quit to library", systemImage: "rectangle.portrait.and.arrow.right", item: .quit, action: onQuit)
                .padding(.top, 8)
        }
    }

    private var controls: some View {
        VStack(spacing: 12) {
            SectionLabel(text: "Controls", systemImage: "gamecontroller")
            let items = menu.items(for: method)
            if items.contains(.method) { methods }
            if items.contains(.controllerMouse) { controllerMouse }
            if items.contains(.mouseStyle), let style = method.mouse { mouseStyles(style) }
            menuButton("Controller layout", systemImage: "slider.horizontal.3", item: .mapping, action: onMapping)
        }
    }

    private func menuButton(_ title: String, systemImage: String, item: PlayerMenu.Item,
                            kind: HubButtonStyle.Kind = .secondary, action: @escaping () -> Void) -> some View {
        Button(action: action) { Label(title, systemImage: systemImage).frame(minWidth: buttonWidth) }
            .buttonStyle(HubButtonStyle(kind: kind, focused: isFocused(item)))
            .onHover { if $0 { menu.focus = item } }
            .id(item)
    }

    private var pictureFit: some View {
        VStack(spacing: 12) {
            SectionLabel(text: "Picture", systemImage: "rectangle.inset.filled")
            segments(.picture) {
                ForEach(SideCameraPicture.allCases, id: \.self) { fit in
                    segment(fit.title, selected: fit == picture, item: .picture) { onPicture(fit) }
                }
            }
        }
    }

    /// Below about 400 pt, the width of an iPhone in portrait, the four methods don't fit in one row, so they take two.
    private var isNarrow: Bool { metrics.size.width < 400 }

    /// The buttons' label width. In a narrow window, room for the button style's 56 pt, the card's padding, and its margin.
    private var buttonWidth: CGFloat { isNarrow ? max(0, min(220, metrics.size.width - 56 - 40 - 24)) : 220 }

    /// One focus target for the whole row. Left and right switch the method, like tabs.
    private var methods: some View {
        let kinds = ControlMethod.Kind.allCases
        let rows = isNarrow ? [Array(kinds.prefix(2)), Array(kinds.dropFirst(2))] : [Array(kinds)]
        return segments(.method, rows: rows.count) {
            VStack(spacing: 4) {
                ForEach(rows, id: \.self) { row in
                    HStack(spacing: 4) {
                        ForEach(row, id: \.self) { kind in
                            segment(kind.shortTitle, selected: kind == method.kind, item: .method) { onMethod(ControlMethod(kind)) }
                                .accessibilityLabel(kind.title)
                        }
                    }
                }
            }
        }
    }

    private var controllerMouse: some View {
        segments(.controllerMouse) {
            Toggle("Mouse", isOn: Binding(get: { method.mouse != nil }, set: { _ in
                menu.focus = .controllerMouse
                onMethod(method.togglingMouse)
            }))
            .toggleStyle(CheckboxSegmentStyle())
        }
    }

    private func mouseStyles(_ current: MouseStyle) -> some View {
        segments(.mouseStyle) {
            ForEach(MouseStyle.allCases, id: \.self) { style in
                segment(style.title, selected: style == current, item: .mouseStyle) { onMethod(method.with(mouse: style)) }
            }
        }
    }

    /// A capsule of segments that takes focus as one item. Two rows round their corners as one row's ends are.
    private func segments(_ item: PlayerMenu.Item, rows: Int = 1, @ViewBuilder content: () -> some View) -> some View {
        let focused = isFocused(item)
        let shape = RoundedRectangle(cornerRadius: rows > 1 ? 21 : .infinity, style: .circular)
        let stroke = focused ? Color.white : Theme.stroke
        let lineWidth: CGFloat = focused ? 2.5 : 1
        return HStack(spacing: 4) { content() }
            .padding(4)
            .background(Theme.surface, in: shape)
            .overlay { shape.strokeBorder(stroke, lineWidth: lineWidth) }
            .scaleEffect(reduceMotion ? 1 : focused ? 1.04 : 1)
            .animation(Theme.focusAnimation, value: focused)
            .onHover { if $0 { menu.focus = item } }
            .id(item)
    }

    private func segment(_ title: String, selected: Bool, item: PlayerMenu.Item, action: @escaping () -> Void) -> some View {
        Button {
            menu.focus = item
            action()
        } label: {
            SegmentLabel(title: title, selected: selected)
        }
        .buttonStyle(.plain)
        .accessibilityAddTraits(selected ? .isSelected : [])
    }

    private func isFocused(_ item: PlayerMenu.Item) -> Bool { showsFocus && menu.focus == item }
}

struct SegmentLabel: View {
    let title: String
    let selected: Bool

    var body: some View {
        Text(title)
            .font(.system(size: 13, weight: .semibold))
            .lineLimit(1)
            .fixedSize()
            .padding(.horizontal, 12)
            .frame(minHeight: 44)
            .background { Capsule(style: .circular).fill(selected ? AnyShapeStyle(Theme.actionFill) : AnyShapeStyle(.clear)) }
            .overlay { if selected { Capsule().strokeBorder(.white.opacity(0.8), lineWidth: 1.5) } }
            .contentShape(.capsule)
    }
}

/// A checkbox the size of a menu segment.
private struct CheckboxSegmentStyle: ToggleStyle {
    func makeBody(configuration: Configuration) -> some View {
        Button { configuration.isOn.toggle() } label: {
            HStack(spacing: 6) {
                Image(systemName: configuration.isOn ? "checkmark.square.fill" : "square")
                    .font(.system(size: 15, weight: .semibold))
                    .foregroundStyle(configuration.isOn ? Theme.accent : .white)
                configuration.label
                    .font(.system(size: 13, weight: .semibold))
                    .lineLimit(1)
                    .fixedSize()
            }
            .padding(.horizontal, 12)
            .frame(minHeight: 44)
            .contentShape(.capsule)
        }
        .buttonStyle(.plain)
    }
}

private struct PlayingOnTV: View {
    let name: String

    var body: some View {
        VStack(spacing: 12) {
            Image(systemName: "tv")
                .font(.system(size: 40, weight: .semibold))
                .foregroundStyle(Theme.accent)
            Text("Playing on \(name)")
                .font(.display(17, weight: .heavy))
                .foregroundStyle(.white)
            Text("Play with your controller. The house button opens the VNDegen menu.")
                .font(.system(size: 14))
                .foregroundStyle(Theme.secondaryText)
                .multilineTextAlignment(.center)
        }
        .padding(.horizontal, 32)
        .accessibilityElement(children: .combine)
        .allowsHitTesting(false)
    }
}

/// Asks the player to turn a full-screen iPad that shows the game in the wrong orientation.
private struct RotateHint: View {
    let orientation: PlayOrientation

    var body: some View {
        let landscape = orientation == .landscape
        VStack(spacing: 12) {
            Image(systemName: landscape ? "rectangle.landscape.rotate" : "rectangle.portrait.rotate")
                .font(.system(size: 40, weight: .semibold))
                .foregroundStyle(Theme.accent)
                .symbolEffect(.wiggle.byLayer, options: .repeat(.periodic(delay: 1.5)))
            Text(landscape ? "Rotate to landscape" : "Rotate to portrait")
                .font(.display(17, weight: .heavy))
                .foregroundStyle(.white)
            Text("The game locks once it is \(landscape ? "landscape" : "portrait").")
                .font(.system(size: 14))
                .foregroundStyle(Theme.secondaryText)
        }
        .padding(.horizontal, 32)
        .padding(.vertical, 26)
        .background(.ultraThinMaterial, in: .rect(cornerRadius: 24, style: .continuous))
        .overlay { RoundedRectangle(cornerRadius: 24, style: .continuous).strokeBorder(Theme.stroke) }
        .accessibilityElement(children: .combine)
        .allowsHitTesting(false)
    }
}

/// Places the game's view: full screen, or `height` tall at the top, below the camera housing, when it sits above the touch
/// controls. The engine keeps the game's aspect ratio inside the view either way.
private struct GamePane: ViewModifier {
    let height: CGFloat?
    let top: CGFloat
    let clearance: EdgeInsets

    func body(content: Content) -> some View {
        content
            .frame(height: height)
            .padding(.top, height == nil ? 0 : top)
            .padding(clearance)
            .frame(maxHeight: .infinity, alignment: .top)
            .ignoresSafeArea()
    }
}

#if canImport(UIKit)
private struct SessionViewHost: UIViewRepresentable {
    let session: any EngineSession
    let orientation: PlayOrientation
    func makeUIView(context: Context) -> SessionContainer { SessionContainer(game: session.view, orientation: orientation) }
    func updateUIView(_ view: SessionContainer, context: Context) {}
}

private final class SessionContainer: UIView {
    private let game: UIView
    private let orientation: PlayOrientation

    init(game: UIView, orientation: PlayOrientation) {
        self.game = game
        self.orientation = orientation
        super.init(frame: .zero)
        backgroundColor = .black
        NotificationCenter.default.addObserver(self, selector: #selector(setNeedsLayout), name: .orientationRefused, object: nil)
    }

    required init?(coder: NSCoder) { fatalError("not used") }

    override func layoutSubviews() {
        super.layoutSubviews()
        guard game.superview == nil, let window,
              OrientationLock.refused || !orientation.needsRotation(window: window.bounds.size, screen: window.screen.bounds.size) else { return }
        game.frame = bounds
        game.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        addSubview(game)
    }
}
#else
private struct SessionViewHost: NSViewRepresentable {
    let session: any EngineSession
    let orientation: PlayOrientation
    func makeNSView(context: Context) -> NSView { session.view }
    func updateNSView(_ view: NSView, context: Context) {}
}
#endif
