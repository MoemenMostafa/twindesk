// Twindesk menu-bar app: sends this Mac's screens to the switch at start and whenever they change.
import AppKit
import Foundation
import ServiceManagement

@main
enum TwindeskApp {
    static func main() {
        let app = NSApplication.shared
        app.setActivationPolicy(.accessory)
        let controller = MenuController()
        withExtendedLifetime(controller) {
            controller.start()
            app.run()
        }
    }
}

final class MenuController: NSObject {
    private let link = SwitchLink()
    private let defaults = UserDefaults.standard
    private var statusItem: NSStatusItem?
    private let statusLine = NSMenuItem(title: "Looking for the switch…", action: nil, keyEquivalent: "")
    private let settingsItem = NSMenuItem(title: "Open Bluetooth settings…", action: nil, keyEquivalent: "")
    private let sendItem = NSMenuItem(title: "Send setup now", action: nil, keyEquivalent: "")
    private let leftItem = NSMenuItem(title: "Other PC is on the left", action: nil, keyEquivalent: "")
    private let rightItem = NSMenuItem(title: "Other PC is on the right", action: nil, keyEquivalent: "")
    private let loginItem = NSMenuItem(title: "Start at login", action: nil, keyEquivalent: "")
    private let quitItem = NSMenuItem(title: "Quit Twindesk", action: nil, keyEquivalent: "q")
    /// The lines last handed to the switch on this connection (nil: none yet).
    private var lastSent: [String]?
    private var debounce: DispatchWorkItem?
    private let version = helperVersion(Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String)
    private var helloTimer: Timer?

    func start() {
        let item = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
        if let image = NSImage(systemSymbolName: "keyboard", accessibilityDescription: "Twindesk") {
            image.isTemplate = true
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
        NotificationCenter.default.addObserver(
            self, selector: #selector(screensChanged(_:)),
            name: NSApplication.didChangeScreenParametersNotification, object: nil)
        registerLoginOnce()
        updateMenu()
        sendScreens(force: false)  // kept by the link until the switch is found
        link.start()
        // Say hello every 30 s while connected: a switch whose ESP32 restarted (the Bluetooth link to
        // this Mac stays up) learns again that the helper runs here, and forgets it 75 s after a quit.
        helloTimer = Timer.scheduledTimer(withTimeInterval: 30, repeats: true) { [weak self] _ in
            self?.sayHello()
        }
    }

    // MARK: menu

    private func buildMenu() -> NSMenu {
        let menu = NSMenu()
        menu.autoenablesItems = false
        statusLine.isEnabled = false
        menu.addItem(statusLine)
        add(settingsItem, #selector(openBluetoothSettings), to: menu)
        menu.addItem(NSMenuItem.separator())
        add(sendItem, #selector(sendNow), to: menu)
        add(leftItem, #selector(otherLeft), to: menu)
        add(rightItem, #selector(otherRight), to: menu)
        add(loginItem, #selector(toggleLogin), to: menu)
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
        loginItem.state = SMAppService.mainApp.status == .enabled ? .on : .off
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

    @objc private func quit() {
        NSApplication.shared.terminate(nil)
    }

    // MARK: sending

    private func linkChanged(_ state: LinkState) {
        lastSent = nil  // a new connection (or none): send again once connected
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

    private func sendScreens(force: Bool) {
        let lines = setupLines(screens: currentScreens(), side: defaults.string(forKey: "otherSide"), version: version)
        if !force, let last = lastSent, last == lines {
            updateMenu()
            return
        }
        if case .connected = link.state {
            lastSent = lines
        }
        twindeskLog("setup: \(lines.joined(separator: ", "))")
        link.send(lines)
        updateMenu()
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
