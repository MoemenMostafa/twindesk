// The link to the switch: shares the Bluetooth connection macOS already has with it (as a keyboard
// and mouse). Never disconnects it and never opens a second one.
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

func twindeskLog(_ message: String) {
    NSLog("%@", "Twindesk: \(message)" as NSString)
}

final class SwitchLink: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    static let serviceUUID = CBUUID(string: "E7D4B0A0-5F1E-4C3A-9B6D-0B1E5E7A5E01")  // the switch's setup service
    static let characteristicUUID = CBUUID(string: "E7D4B0A0-5F1E-4C3A-9B6D-0B1E5E7A5E02")
    static let hidUUID = CBUUID(string: "1812")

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
    private var inFlight: String?
    private var inFlightSuperseded = false
    private var retryWork: DispatchWorkItem?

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
        if inFlight != nil { inFlightSuperseded = true }
        flush()
    }

    /// Adds one line after any unsent ones (unless it is already waiting): the periodic hello, which
    /// must not replace unsent setup lines.
    func hello(_ line: String) {
        if inFlight == line || pending.contains(line) { return }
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

    /// Forget the link (it is not ours to close) and keep any line that was not confirmed.
    private func reset() {
        retryWork?.cancel()
        retryWork = nil
        if let line = inFlight, !inFlightSuperseded {
            pending.insert(line, at: 0)
        }
        inFlight = nil
        inFlightSuperseded = false
        device = nil
        setupChar = nil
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

    private func flush() {
        guard inFlight == nil, !pending.isEmpty, let d = device, let c = setupChar else { return }
        let line = pending.removeFirst()
        inFlight = line
        inFlightSuperseded = false
        d.writeValue(Data(line.utf8), for: c, type: .withResponse)
    }

    // MARK: CBCentralManagerDelegate

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        apply(central.state)
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        guard isOurs(peripheral) else { return }
        peripheral.discoverServices([SwitchLink.serviceUUID])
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
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        guard isOurs(peripheral) else { return }
        guard let c = service.characteristics?.first(where: { $0.uuid == SwitchLink.characteristicUUID }) else {
            twindeskLog("no setup characteristic (\(error?.localizedDescription ?? "not found"))")
            lost()
            return
        }
        peripheral.readValue(for: c)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard isOurs(peripheral), characteristic.uuid == SwitchLink.characteristicUUID else { return }
        if let e = error {
            twindeskLog("read failed: \(e.localizedDescription)")
            lost()
            return
        }
        let trim = CharacterSet.whitespacesAndNewlines.union(CharacterSet(charactersIn: "\u{0}"))
        let text = characteristic.value.flatMap { String(data: $0, encoding: .utf8) } ?? ""
        let pc = text.trimmingCharacters(in: trim)
        setupChar = characteristic
        twindeskLog("the switch says this Mac is \(pc)")
        state = .connected(pc: pc.isEmpty ? "?" : pc)
        flush()
    }

    func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?) {
        guard isOurs(peripheral), characteristic.uuid == SwitchLink.characteristicUUID else { return }
        if let e = error {
            twindeskLog("write \"\(inFlight ?? "")\" failed: \(e.localizedDescription)")
            lost()
            return
        }
        twindeskLog("sent: \(inFlight ?? "")")
        inFlight = nil
        flush()
    }
}
