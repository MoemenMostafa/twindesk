// The link to the switch: shares the Bluetooth connection macOS already has with it (as a keyboard
// and mouse). Never disconnects it and never opens a second one.
// It asks the switch nothing that needs an answer: no reads, writes without response. The switch may
// drop an answer while its link is full of mouse reports, and macOS then ends the whole link 30 s
// later (Bluetooth's ATT timeout), keyboard and mouse included.
// One exception, once per connection (and again if the switch changes its table): switching on the clipboard notifications (a descriptor write
// the switch answers). Benched on the C3 with 20 on/off rounds while moving hard: no link dropped.
import CoreBluetooth
import Foundation

enum LinkState: Equatable {
    case starting, noPermission, bluetoothOff, searching, connected(pc: String)
}

/// What to do after looking for the switch: keep searching (while connecting, or again in 10 s).
func nextAfterSearch(found: Bool) -> (state: LinkState, retryIn: TimeInterval?) {
    if found {
        return (.searching, nil)
    }
    return (.searching, 10)
}

/// The switch's own names ("Twindesk PC 1", "Twindesk PC 2"), not the temporary "Twindesk setup".
func isSwitchName(_ name: String?) -> Bool {
    guard let name = name else { return false }
    return name.hasPrefix("Twindesk") && !name.hasPrefix("Twindesk setup")
}

/// "PC 2" from "Twindesk PC 2"; "?" when the name carries no PC number.
func pcLabel(fromName name: String?) -> String {
    guard let name = name, let r = name.range(of: "PC ", options: .backwards) else { return "?" }
    let n = name[r.upperBound...].trimmingCharacters(in: .whitespaces)
    return n.isEmpty || !n.allSatisfy({ $0.isNumber }) ? "?" : "PC \(n)"
}

func twindeskLog(_ message: String) {
    NSLog("%@", "Twindesk: \(message)" as NSString)
}

final class SwitchLink: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    static let serviceUUID = CBUUID(string: "E7D4B0A0-5F1E-4C3A-9B6D-0B1E5E7A5E01")  // the switch's setup service
    static let characteristicUUID = CBUUID(string: "E7D4B0A0-5F1E-4C3A-9B6D-0B1E5E7A5E02")
    static let hidUUID = CBUUID(string: "1812")
    /// The shared clipboard (switch firmware with it): its own service, one characteristic for both
    /// directions (writes without response from here, notifications from the switch).
    static let clipServiceUUID = CBUUID(string: "E7D4B0A0-5F1E-4C3A-9B6D-0B1E5E7A5E04")
    static let clipCharUUID = CBUUID(string: "E7D4B0A0-5F1E-4C3A-9B6D-0B1E5E7A5E03")
    static let clipPace: TimeInterval = 0.015  // one clipboard packet per 15 ms

    /// A clipboard notification from the switch (one packet).
    var onClipPacket: ((Data) -> Void)?
    /// After each connection: whether the switch has the clipboard, and the link's ATT MTU.
    var onClipAvailable: ((Bool, Int) -> Void)?
    /// Switching the clipboard notifications on failed (true) or worked (false).
    var onClipNotifyFailed: ((Bool) -> Void)?

    var onState: ((LinkState) -> Void)?
    private(set) var state: LinkState = .starting {
        didSet {
            if state != oldValue { onState?(state) }
        }
    }

    private var manager: CBCentralManager?
    private var device: CBPeripheral?
    private var setupChar: CBCharacteristic?
    private var pending: [String] = []
    private var retryWork: DispatchWorkItem?
    private var clipChar: CBCharacteristic?
    private var clipQueue: [Data] = []
    private var clipTimer: Timer?

    /// Lines not yet written (for tests).
    var pendingForTest: [String] { return pending }

    /// `central`: nil makes the link create its own manager (on the main queue) in `start()`, so a
    /// link that is never started (tests) never touches Bluetooth.
    init(central: CBCentralManager? = nil) {
        manager = central
        super.init()
        central?.delegate = self
    }

    /// Begin: ask for Bluetooth (first run: macOS asks the user), then find the switch.
    func start() {
        if let m = manager {
            m.delegate = self
            apply(m.state)
        } else {
            manager = CBCentralManager(delegate: self, queue: nil)
        }
    }

    /// Replaces any lines not sent yet; they are written as soon as the switch is connected.
    func send(_ lines: [String]) {
        pending = lines
        flush()
    }

    /// Clipboard packets, written one per 15 ms; replaces any not written yet. [] stops sending.
    func sendClip(_ packets: [Data]) {
        clipQueue = packets
        if packets.isEmpty || clipTimer != nil { return }
        clipTimer = Timer.scheduledTimer(withTimeInterval: SwitchLink.clipPace, repeats: true) { [weak self] _ in
            self?.pumpClip()
        }
    }

    private func pumpClip() {
        guard let d = device, let c = clipChar, !clipQueue.isEmpty else {
            clipTimer?.invalidate()
            clipTimer = nil
            return
        }
        if d.canSendWriteWithoutResponse {
            d.writeValue(clipQueue.removeFirst(), for: c, type: .withoutResponse)
        }
    }

    /// Adds one line after any unsent ones (unless it is already waiting): the periodic hello, which
    /// must not replace unsent setup lines.
    func hello(_ line: String) {
        if pending.contains(line) { return }
        pending.append(line)
        flush()
    }

    // MARK: finding the switch

    private func apply(_ s: CBManagerState) {
        switch s {
        case .poweredOn:
            if device == nil { search() }
        case .unauthorized:
            reset()
            state = .noPermission
        case .poweredOff, .unsupported:
            reset()
            state = .bluetoothOff
        case .unknown, .resetting:
            reset()
            state = .starting
        @unknown default:
            reset()
            state = .starting
        }
    }

    private func search() {
        retryWork?.cancel()
        retryWork = nil
        guard let m = manager, m.state == .poweredOn, device == nil else { return }
        var found = m.retrieveConnectedPeripherals(withServices: [SwitchLink.serviceUUID])
            .filter { !($0.name ?? "").hasPrefix("Twindesk setup") }
        if found.isEmpty {
            found = m.retrieveConnectedPeripherals(withServices: [SwitchLink.hidUUID])
                .filter { isSwitchName($0.name) }
        }
        let next = nextAfterSearch(found: !found.isEmpty)
        state = next.state
        if let wait = next.retryIn {
            scheduleRetry(after: wait)
            return
        }
        let d = found[0]
        twindeskLog("found \(d.name ?? "the switch"), connecting over the existing link")
        device = d
        d.delegate = self
        m.connect(d)
    }

    private func scheduleRetry(after seconds: TimeInterval) {
        retryWork?.cancel()
        let work = DispatchWorkItem { [weak self] in
            self?.search()
        }
        retryWork = work
        DispatchQueue.main.asyncAfter(deadline: .now() + seconds, execute: work)
    }

    /// Forget the link (it is not ours to close).
    private func reset() {
        retryWork?.cancel()
        retryWork = nil
        device = nil
        setupChar = nil
        clipChar = nil
        clipQueue = []
        clipTimer?.invalidate()
        clipTimer = nil
    }

    /// The link dropped or failed: search again later.
    private func lost() {
        reset()
        let next = nextAfterSearch(found: false)
        state = next.state
        if let wait = next.retryIn { scheduleRetry(after: wait) }
    }

    private func isOurs(_ p: CBPeripheral) -> Bool {
        return device != nil && p.identifier == device?.identifier
    }

    // MARK: writing

    /// Writes without response, as fast as macOS takes them (it says when it has room again).
    private func flush() {
        guard let d = device, let c = setupChar else { return }
        while !pending.isEmpty && d.canSendWriteWithoutResponse {
            let line = pending.removeFirst()
            d.writeValue(Data(line.utf8), for: c, type: .withoutResponse)
            twindeskLog("sent: \(line)")
        }
    }

    // MARK: CBCentralManagerDelegate

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        apply(central.state)
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        guard isOurs(peripheral) else { return }
        peripheral.discoverServices([SwitchLink.serviceUUID, SwitchLink.clipServiceUUID])
    }

    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        guard isOurs(peripheral) else { return }
        twindeskLog("connect failed: \(error?.localizedDescription ?? "unknown error")")
        lost()
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        guard isOurs(peripheral) else { return }
        twindeskLog("the switch went away")
        lost()
    }

    // MARK: CBPeripheralDelegate

    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        guard isOurs(peripheral) else { return }
        guard let s = peripheral.services?.first(where: { $0.uuid == SwitchLink.serviceUUID }) else {
            twindeskLog("no setup service on the switch (\(error?.localizedDescription ?? "not found"))")
            lost()
            return
        }
        peripheral.discoverCharacteristics([SwitchLink.characteristicUUID], for: s)
        if let clip = peripheral.services?.first(where: { $0.uuid == SwitchLink.clipServiceUUID }) {
            peripheral.discoverCharacteristics([SwitchLink.clipCharUUID], for: clip)
        } else {
            twindeskLog("this switch has no shared clipboard (needs a switch update)")
            onClipAvailable?(false, 0)
        }
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        guard isOurs(peripheral) else { return }
        if service.uuid == SwitchLink.clipServiceUUID {
            guard let c = service.characteristics?.first(where: { $0.uuid == SwitchLink.clipCharUUID }) else {
                twindeskLog("no clipboard characteristic (\(error?.localizedDescription ?? "not found"))")
                onClipAvailable?(false, 0)
                return
            }
            clipChar = c
            peripheral.setNotifyValue(true, for: c)  // once per discovery (a connection, or a table change)
            let mtu = peripheral.maximumWriteValueLength(for: .withoutResponse) + 3
            twindeskLog("clipboard: found (MTU \(mtu))")
            onClipAvailable?(true, mtu)
            return
        }
        guard let c = service.characteristics?.first(where: { $0.uuid == SwitchLink.characteristicUUID }) else {
            twindeskLog("no setup characteristic (\(error?.localizedDescription ?? "not found"))")
            lost()
            return
        }
        setupChar = c
        let pc = pcLabel(fromName: peripheral.name)
        twindeskLog("connected to the switch as \(pc)")
        state = .connected(pc: pc)
        flush()
    }

    /// The switch changed its GATT table (its Service Changed, as on the first connection after an
    /// update: macOS had the old table cached). Every characteristic may be stale: find both again.
    func peripheral(_ peripheral: CBPeripheral, didModifyServices invalidatedServices: [CBService]) {
        guard isOurs(peripheral) else { return }
        twindeskLog("the switch changed its services: looking again")
        setupChar = nil
        clipChar = nil
        clipQueue = []
        clipTimer?.invalidate()
        clipTimer = nil
        peripheral.discoverServices([SwitchLink.serviceUUID, SwitchLink.clipServiceUUID])
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateNotificationStateFor characteristic: CBCharacteristic,
                    error: Error?) {
        guard isOurs(peripheral), characteristic.uuid == SwitchLink.clipCharUUID else { return }
        if let error = error {
            twindeskLog("clipboard: notifications not switched on: \(error.localizedDescription)")
        }
        onClipNotifyFailed?(error != nil)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard isOurs(peripheral), characteristic.uuid == SwitchLink.clipCharUUID,
              error == nil, let value = characteristic.value else { return }
        onClipPacket?(value)
    }

    func peripheralIsReady(toSendWriteWithoutResponse peripheral: CBPeripheral) {
        guard isOurs(peripheral) else { return }
        flush()
    }
}
