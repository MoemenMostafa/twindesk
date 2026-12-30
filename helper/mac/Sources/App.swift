// Twindesk menu-bar app: sends this Mac's screens to the switch at start and whenever they change.
import AppKit
import Carbon
import Foundation
import ServiceManagement
import UserNotifications

@main
enum TwindeskApp {
    static func main() {
        let app = NSApplication.shared
        app.setActivationPolicy(.accessory)
        quitOtherCopies()
        let controller = MenuController()
        withExtendedLifetime(controller) {
            controller.start()
            app.run()
        }
    }
}

/// One Twindesk at a time, and the newest wins. An update (install.sh) replaces the app and starts the
/// new copy with `open -n`; the old copy may still be running (on 0.2.1 the installer's pkill left it
/// running and `open` only brought it forward). So at start, every other running Twindesk is told to
/// quit (SIGTERM: no Apple event, so no Automation prompt) and killed if it is still there after 2 s.
func quitOtherCopies() {
    guard let id = Bundle.main.bundleIdentifier else { return }
    let me = ProcessInfo.processInfo.processIdentifier
    let others = NSRunningApplication.runningApplications(withBundleIdentifier: id)
        .filter { $0.processIdentifier != me }
    guard !others.isEmpty else { return }
    for other in others {
        twindeskLog("another Twindesk (pid \(other.processIdentifier)) is running: asking it to quit")
        kill(other.processIdentifier, SIGTERM)
    }
    DispatchQueue.main.asyncAfter(deadline: .now() + 2) {
        for other in others where !other.isTerminated {
            twindeskLog("Twindesk pid \(other.processIdentifier) did not quit: stopping it")
            other.forceTerminate()
        }
    }
}

final class MenuController: NSObject, UNUserNotificationCenterDelegate {
    private let link = SwitchLink()
    private let defaults = UserDefaults.standard
    private var statusItem: NSStatusItem?
    private let statusLine = NSMenuItem(title: "Looking for the switch…", action: nil, keyEquivalent: "")
    private let settingsItem = NSMenuItem(title: "Open Bluetooth settings…", action: nil, keyEquivalent: "")
    private let sendItem = NSMenuItem(title: "Send setup now", action: nil, keyEquivalent: "")
    private let leftItem = NSMenuItem(title: "Other PC is on the left", action: nil, keyEquivalent: "")
    private let rightItem = NSMenuItem(title: "Other PC is on the right", action: nil, keyEquivalent: "")
    /// Saved apart for one and for several screens (see smoothOn, smoothKey).
    private let smoothItem = NSMenuItem(title: "Smooth pointer", action: nil, keyEquivalent: "")
    private let loginItem = NSMenuItem(title: "Start at login", action: nil, keyEquivalent: "")
    private let clipItem = NSMenuItem(title: "Share clipboard", action: nil, keyEquivalent: "")
    private let clipLine = NSMenuItem(title: "Clipboard: on", action: nil, keyEquivalent: "")
    /// The shared clipboard: on by default, saved as "shareClipboard".
    private lazy var share = ClipShare(enabled: defaults.object(forKey: "shareClipboard") as? Bool ?? true)
    private var pasteTimer: Timer?
    private var lastChange = NSPasteboard.general.changeCount
    private let mouseLine = NSMenuItem(title: "", action: nil, keyEquivalent: "")
    private let kbdLine = NSMenuItem(title: "", action: nil, keyEquivalent: "")
    /// The keyboard's and mouse's signal at the switch; the last notification's time is saved as "signalWarned".
    private lazy var signal = SignalWatch(warned: defaults.double(forKey: "signalWarned"))
    private var signalAt = Date.distantPast  // the last signal packet
    private let quitItem = NSMenuItem(title: "Quit Twindesk", action: nil, keyEquivalent: "q")
    /// "Update to x.y.z", shown once a newer release is out. One click runs the installer, which quits
    /// this copy, puts the new one in place and opens it. Never automatic: an ad-hoc signed app that
    /// changed can make macOS ask for Bluetooth permission again, so the user should be there.
    private let updateItem = NSMenuItem(title: "", action: nil, keyEquivalent: "")
    private var updateVersion: String?
    private var updateTimer: Timer?
    private static let releases = "https://github.com/MoemenMostafa/twindesk-setup/releases"
    private static let installScript = "https://moemenmostafa.github.io/twindesk-setup/install.sh"
    /// The lines last handed to the switch on this connection (nil: none yet).
    private var lastSent: [String]?
    private var debounce: DispatchWorkItem?
    private let version = helperVersion(Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String)
    private var helloTimer: Timer?

    func start() {
        let item = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
        // Twindesk's own icon (two screens, the pointer crossing): black on clear, so macOS tints it for
        // light and dark menu bars. Resources/menubar.png and @2x, rendered from helper/icon/menubar.svg.
        if let image = Bundle.main.image(forResource: "menubar")
            ?? NSImage(systemSymbolName: "keyboard", accessibilityDescription: "Twindesk") {
            image.isTemplate = true
            image.accessibilityDescription = "Twindesk"
            item.button?.image = image
        } else {
            item.button?.title = "Twindesk"
        }
        item.button?.toolTip = "Twindesk"
        item.menu = buildMenu()
        statusItem = item

        link.onState = { [weak self] state in
            self?.linkChanged(state)
        }
        link.onClipAvailable = { [weak self] available, mtu in
            guard let self = self else { return }
            if available {
                self.share.onConnect(mtu: mtu)
            } else {
                self.share.available = false
            }
            self.updateMenu()
        }
        link.onClipNotifyFailed = { [weak self] failed in
            self?.share.linkProblem = failed ? "Clipboard: Bluetooth refused, see the log" : nil
            self?.updateMenu()
        }
        link.onClipPacket = { [weak self] data in
            self?.clipPacket(data)
        }
        // macOS has no clipboard change notification: look at the change count twice a second
        pasteTimer = Timer.scheduledTimer(withTimeInterval: 0.5, repeats: true) { [weak self] _ in
            self?.pasteboardTick()
        }
        NotificationCenter.default.addObserver(
            self, selector: #selector(screensChanged(_:)),
            name: NSApplication.didChangeScreenParametersNotification, object: nil)
        registerLoginOnce()
        updateMenu()
        sendScreens(force: false)  // kept by the link until the switch is found
        link.start()
        // Say hello every 30 s while connected: a switch whose ESP32 restarted (the Bluetooth link to
        // this Mac stays up) learns again that the helper runs here, and forgets it 75 s after a quit.
        // Each time, read the tracking speed and keyboard layout again: changed, the full set goes.
        helloTimer = Timer.scheduledTimer(withTimeInterval: 30, repeats: true) { [weak self] _ in
            guard let self = self, case .connected = self.link.state else { return }
            if Date().timeIntervalSince(self.signalAt) > signalStale { self.signal.reset() }
            if !self.sendScreens(force: false) {  // draws the menu again, too
                self.sayHello()
            }
        }
        // Look for an update 10 min after start (not in the login rush), then once a day
        updateTimer = Timer.scheduledTimer(withTimeInterval: 600, repeats: false) { [weak self] _ in
            self?.checkForUpdate()
            self?.updateTimer = Timer.scheduledTimer(withTimeInterval: 24 * 3600, repeats: true) { [weak self] _ in
                self?.checkForUpdate()
            }
        }
    }

    // MARK: menu

    private func buildMenu() -> NSMenu {
        let menu = NSMenu()
        menu.autoenablesItems = false
        let versionLine = NSMenuItem(title: "Twindesk \(version)", action: nil, keyEquivalent: "")
        versionLine.isEnabled = false
        menu.addItem(versionLine)
        updateItem.isHidden = true
        add(updateItem, #selector(installUpdate), to: menu)
        statusLine.isEnabled = false
        menu.addItem(statusLine)
        for line in [mouseLine, kbdLine] {
            line.isEnabled = false
            line.isHidden = true
            menu.addItem(line)
        }
        add(settingsItem, #selector(openBluetoothSettings), to: menu)
        menu.addItem(NSMenuItem.separator())
        add(sendItem, #selector(sendNow), to: menu)
        add(leftItem, #selector(otherLeft), to: menu)
        add(rightItem, #selector(otherRight), to: menu)
        add(smoothItem, #selector(toggleSmooth), to: menu)
        add(loginItem, #selector(toggleLogin), to: menu)
        add(clipItem, #selector(toggleClip), to: menu)
        clipLine.isEnabled = false
        menu.addItem(clipLine)
        menu.addItem(NSMenuItem.separator())
        add(quitItem, #selector(quit), to: menu)
        return menu
    }

    private func add(_ item: NSMenuItem, _ action: Selector, to menu: NSMenu) {
        item.target = self
        item.action = action
        menu.addItem(item)
    }

    private func updateMenu() {
        let screens = currentScreens()
        let size = desktopSize(screens)
        let state = link.state
        switch state {
        case .connected(let pc):
            let count = screens.count == 1 ? "1 screen" : "\(screens.count) screens"
            statusLine.title = "Connected: \(pc) · \(size.w)×\(size.h), \(count)"
        case .starting, .searching:
            statusLine.title = "Looking for the switch…"
        case .noPermission:
            statusLine.title = "Bluetooth permission needed"
        case .bluetoothOff:
            statusLine.title = "Bluetooth is off"
        }
        settingsItem.isHidden = state != .noPermission
        let side = defaults.string(forKey: "otherSide")
        leftItem.state = side == "left" ? .on : .off
        rightItem.state = side == "right" ? .on : .off
        smoothItem.state = smoothOn(screenCount: screens.count, saved: savedSmooth(screens.count)) ? .on : .off
        loginItem.state = SMAppService.mainApp.status == .enabled ? .on : .off
        clipItem.state = share.enabled ? .on : .off
        clipLine.title = share.status()
        for (item, line) in [(mouseLine, signal.mouseLine), (kbdLine, signal.kbdLine)] {
            item.title = line ?? ""
            item.isHidden = line == nil
        }
    }

    @objc private func openBluetoothSettings() {
        if let url = URL(string: "x-apple.systempreferences:com.apple.preference.security?Privacy_Bluetooth") {
            _ = NSWorkspace.shared.open(url)
        }
    }

    @objc private func sendNow() {
        sendScreens(force: true)
    }

    @objc private func otherLeft() {
        pickSide("left")
    }

    @objc private func otherRight() {
        pickSide("right")
    }

    private func pickSide(_ side: String) {
        defaults.set(side, forKey: "otherSide")
        sendScreens(force: true)
    }

    /// The user's "Smooth pointer" choice for this many screens; nil when they never made one.
    private func savedSmooth(_ screenCount: Int) -> Bool? {
        return defaults.object(forKey: smoothKey(screenCount: screenCount)) as? Bool
    }

    @objc private func toggleSmooth() {
        let count = NSScreen.screens.count
        let on = !smoothOn(screenCount: count, saved: savedSmooth(count))
        defaults.set(on, forKey: smoothKey(screenCount: count))
        twindeskLog("smooth pointer \(on ? "on" : "off"), \(count) screen(s)")
        sendScreens(force: true)
    }

    @objc private func toggleLogin() {
        let service = SMAppService.mainApp
        do {
            if service.status == .enabled {
                try service.unregister()
            } else {
                try service.register()
            }
        } catch {
            twindeskLog("start at login: \(error.localizedDescription)")
        }
        updateMenu()
    }

    @objc private func toggleClip() {
        share.enabled.toggle()
        defaults.set(share.enabled, forKey: "shareClipboard")
        if !share.enabled { link.sendClip([]) }
        twindeskLog("share clipboard \(share.enabled ? "on" : "off")")
        updateMenu()
    }

    @objc private func quit() {
        NSApplication.shared.terminate(nil)
    }

    // MARK: updates

    /// Asks GitHub for releases/latest (it redirects to that release's page, whose tag is the version).
    private func checkForUpdate() {
        guard let url = URL(string: MenuController.releases + "/latest") else { return }
        var request = URLRequest(url: url, timeoutInterval: 20)
        request.httpMethod = "HEAD"
        URLSession.shared.dataTask(with: request) { [weak self] _, response, error in
            let latest = releaseVersion(fromURL: response?.url?.absoluteString)
            DispatchQueue.main.async {
                guard let self = self else { return }
                if let error = error {
                    twindeskLog("update check: \(error.localizedDescription)")
                } else if let latest = latest, shouldUpdate(latest: latest, current: self.version) {
                    twindeskLog("update: \(latest) is out")
                    self.updateVersion = latest
                    self.updateItem.title = "Update to \(latest)"
                    self.updateItem.isEnabled = true
                    self.updateItem.isHidden = false
                }
            }
        }.resume()
    }

    /// Runs the installer, which quits this copy once the download is in. If it fails before that, this
    /// copy is still running: the item comes back. Its output goes to ~/Library/Logs/Twindesk-update.log.
    @objc private func installUpdate() {
        guard let latest = updateVersion else { return }
        updateItem.title = "Updating to \(latest)…"
        updateItem.isEnabled = false
        let process = Process()
        process.executableURL = URL(fileURLWithPath: "/bin/sh")
        // Download, then run: with `curl | sh` a failed download would run nothing and still succeed
        process.arguments = ["-c", """
            mkdir -p "$HOME/Library/Logs"; exec >"$HOME/Library/Logs/Twindesk-update.log" 2>&1
            f="$(mktemp)" && curl -fsSL "$0" -o "$f" && sh "$f"; r=$?; rm -f "$f"; exit $r
            """, MenuController.installScript]
        process.terminationHandler = { [weak self] p in
            let failed = p.terminationStatus != 0
            DispatchQueue.main.async {
                if failed {
                    twindeskLog("update to \(latest) failed (\(p.terminationStatus)); see ~/Library/Logs/Twindesk-update.log")
                }
                self?.updateItem.title = failed ? "Update to \(latest) (last try failed)" : "Update to \(latest)"
                self?.updateItem.isEnabled = true
            }
        }
        do {
            try process.run()
        } catch {
            twindeskLog("update: \(error.localizedDescription)")
            updateItem.title = "Update to \(latest)"
            updateItem.isEnabled = true
        }
    }

    // MARK: shared clipboard

    /// Twice a second: a new copy goes to the switch (not secrets, not what just came from it).
    private func pasteboardTick() {
        let pb = NSPasteboard.general
        let count = pb.changeCount
        guard count != lastChange else { return }
        lastChange = count
        guard share.enabled, share.connected, share.available else { return }  // not read at all then
        if #available(macOS 15.4, *) {
            if pb.accessBehavior == .alwaysDeny {
                share.problem = "Clipboard: allow pasting in System Settings › Privacy & Security"
                updateMenu()
                return
            }
        }
        share.problem = nil
        if isSecretCopy(types: (pb.types ?? []).map { $0.rawValue }) {
            twindeskLog("secret copy skipped")
            return
        }
        guard let text = pb.string(forType: .string) else { return }
        let packets = share.onCopy(text)
        if !packets.isEmpty {
            twindeskLog("clipboard: sending \(packets.count) packets")
            link.sendClip(packets)
        }
        updateMenu()
    }

    private func clipPacket(_ data: Data) {
        if let reading = parseSignal(data) {
            signalPacket(reading)
            return
        }
        guard let text = share.onPacket(data) else { return }
        let pb = NSPasteboard.general
        pb.clearContents()
        pb.setString(text, forType: .string)  // the next tick sees it as the last text that crossed
        twindeskLog("clipboard: got \(text.utf8.count) bytes from the other PC")
        updateMenu()
    }

    // MARK: signal

    private func signalPacket(_ reading: SignalReading) {
        signalAt = Date()
        if signal.feed(reading, now: signalAt.timeIntervalSince1970) {
            defaults.set(signal.warned, forKey: "signalWarned")
            notify(signalText)
        }
        updateMenu()
    }

    /// A notification. macOS asks the user for permission the first time; refused: only the menu line tells.
    private func notify(_ text: String) {
        twindeskLog("notification: \(text)")
        let center = UNUserNotificationCenter.current()
        center.delegate = self
        center.requestAuthorization(options: [.alert]) { allowed, error in
            guard allowed else {
                twindeskLog("notification not shown: \(error?.localizedDescription ?? "not allowed")")
                return
            }
            let content = UNMutableNotificationContent()
            content.title = "Twindesk"
            content.body = text
            center.add(UNNotificationRequest(identifier: "signal", content: content, trigger: nil)) { error in
                if let error = error { twindeskLog("notification not shown: \(error.localizedDescription)") }
            }
        }
    }

    /// Show it also while Twindesk is the active app (its menu was just used).
    func userNotificationCenter(_ center: UNUserNotificationCenter, willPresent notification: UNNotification,
                                withCompletionHandler done: @escaping (UNNotificationPresentationOptions) -> Void) {
        done([.banner, .list])
    }

    // MARK: sending

    private func linkChanged(_ state: LinkState) {
        signal.reset()
        lastSent = nil  // a new connection (or none): send again once connected
        if case .connected = state {} else { share.onDisconnect() }
        if case .connected = state {
            sendScreens(force: false)
        } else {
            updateMenu()
        }
    }

    private func sayHello() {
        if case .connected = link.state {
            link.hello("helper \(version)")
        }
    }

    /// Docking fires several notifications within a second: send once, 1 s after the last.
    @objc private func screensChanged(_ notification: Notification) {
        debounce?.cancel()
        let work = DispatchWorkItem { [weak self] in
            self?.sendScreens(force: false)
        }
        debounce = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 1, execute: work)
    }

    private func currentScreens() -> [ScreenFrame] {
        return NSScreen.screens.map { screen -> ScreenFrame in
            let f = screen.frame
            return ScreenFrame(x: Double(f.minX), y: Double(f.minY), w: Double(f.width), h: Double(f.height))
        }
    }

    /// The keyboard layout in use (Carbon's input source id), as us/de or none.
    private func currentLayout() -> String? {
        let source = TISCopyCurrentKeyboardLayoutInputSource().takeRetainedValue()
        guard let ptr = TISGetInputSourceProperty(source, kTISPropertyInputSourceID) else { return nil }
        return layoutFromInputSource(Unmanaged<CFString>.fromOpaque(ptr).takeUnretainedValue() as String)
    }

    /// Sends the lines unless they are what this connection already got. True when it sent them.
    @discardableResult
    private func sendScreens(force: Bool) -> Bool {
        let screens = currentScreens()
        let lines = setupLines(screens: screens, side: defaults.string(forKey: "otherSide"), version: version,
                               speed: speedSetting(UserDefaults.standard.object(forKey: "com.apple.mouse.scaling")),
                               layout: currentLayout(), smooth: savedSmooth(screens.count))
        if !force, let last = lastSent, last == lines {
            updateMenu()
            return false
        }
        if case .connected = link.state {
            lastSent = lines
        }
        twindeskLog("setup: \(lines.joined(separator: ", "))")
        link.send(lines)
        updateMenu()
        return true
    }

    /// First run: start at login (the user can turn it off in the menu).
    private func registerLoginOnce() {
        guard !defaults.bool(forKey: "didRegisterLogin") else { return }
        do {
            try SMAppService.mainApp.register()
        } catch {
            twindeskLog("start at login: \(error.localizedDescription)")
        }
        defaults.set(true, forKey: "didRegisterLogin")
    }
}
