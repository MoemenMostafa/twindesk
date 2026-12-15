// Twindesk helper, first test: send this Mac's screens to the switch over the Bluetooth link macOS
// already has with it (as the "Twindesk" keyboard). Chrome can't use that link ("Unsupported device"),
// but a native program can share it: no second connection.
//
// Run in Terminal:  swift twindesk-setup.swift [left|right]   (where the other PC's screen is; default left)
import AppKit
import CoreBluetooth
import Foundation

let SVC = CBUUID(string: "E7D4B0A0-5F1E-4C3A-9B6D-0B1E5E7A5E01")  // the switch's setup service
let CHR = CBUUID(string: "E7D4B0A0-5F1E-4C3A-9B6D-0B1E5E7A5E02")
let HID = CBUUID(string: "1812")
let side = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "left"

func fail(_ m: String) -> Never {
    print("Failed: \(m)")
    exit(1)
}

// All screens as one rectangle, in points (what macOS moves the pointer in)
func desktop() -> (w: Int, h: Int, n: Int) {
    var u = NSRect.null
    for s in NSScreen.screens {
        u = u.union(s.frame)
        print("  screen \(Int(s.frame.width)) x \(Int(s.frame.height)) at (\(Int(s.frame.minX)), \(Int(s.frame.minY)))")
    }
    return (Int(u.width.rounded()), Int(u.height.rounded()), NSScreen.screens.count)
}

final class Setup: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    var cm: CBCentralManager!
    var dev: CBPeripheral?
    var chr: CBCharacteristic?
    var lines: [String] = []

    override init() {
        super.init()
        cm = CBCentralManager(delegate: self, queue: nil)
    }

    func centralManagerDidUpdateState(_ c: CBCentralManager) {
        switch c.state {
        case .poweredOn:
            var found = c.retrieveConnectedPeripherals(withServices: [SVC])
            if found.isEmpty {
                found = c.retrieveConnectedPeripherals(withServices: [HID]).filter { ($0.name ?? "").hasPrefix("Twindesk") }
            }
            guard let d = found.first else { fail("the switch isn't connected to this Mac (Bluetooth settings: Twindesk B)") }
            print("Found \(d.name ?? "the switch"), connecting over the existing link...")
            dev = d
            d.delegate = self
            c.connect(d)
        case .unauthorized:
            fail("no Bluetooth permission. System Settings > Privacy & Security > Bluetooth: allow Terminal, then run again")
        case .poweredOff:
            fail("Bluetooth is off")
        default:
            break
        }
    }

    func centralManager(_ c: CBCentralManager, didConnect d: CBPeripheral) {
        d.discoverServices([SVC])
    }

    func centralManager(_ c: CBCentralManager, didFailToConnect d: CBPeripheral, error: Error?) {
        fail("connect: \(error?.localizedDescription ?? "unknown error")")
    }

    func peripheral(_ d: CBPeripheral, didDiscoverServices error: Error?) {
        guard let s = d.services?.first(where: { $0.uuid == SVC }) else {
            fail("no setup service on the switch (\(error?.localizedDescription ?? "not found"))")
        }
        d.discoverCharacteristics([CHR], for: s)
    }

    func peripheral(_ d: CBPeripheral, didDiscoverCharacteristicsFor s: CBService, error: Error?) {
        guard let c = s.characteristics?.first(where: { $0.uuid == CHR }) else { fail("no setup characteristic") }
        chr = c
        d.readValue(for: c)
    }

    func peripheral(_ d: CBPeripheral, didUpdateValueFor c: CBCharacteristic, error: Error?) {
        let who = c.value.flatMap { String(data: $0, encoding: .utf8) } ?? "?"
        print("The switch says this Mac is \(who).")
        let s = desktop()
        print("Whole desktop: \(s.w) x \(s.h) (\(s.n) screens)")
        // macOS puts an absolute pointer on the main display only: with more screens, a relative one
        lines = ["os mac", "screen \(s.w)x\(s.h)", "other \(side)", s.n > 1 ? "pointer rel" : "pointer abs"]
        sendNext()
    }

    func sendNext() {
        guard let d = dev, let c = chr else { return }
        if lines.isEmpty {
            print("Done. The switch keeps this setup across restarts.")
            exit(0)
        }
        let l = lines.removeFirst()
        print("sending: \(l)")
        d.writeValue(Data(l.utf8), for: c, type: .withResponse)
    }

    func peripheral(_ d: CBPeripheral, didWriteValueFor c: CBCharacteristic, error: Error?) {
        if let e = error { fail("write: \(e.localizedDescription)") }
        sendNext()
    }
}

let setup = Setup()
DispatchQueue.main.asyncAfter(deadline: .now() + 20) { fail("no answer from the switch in 20 s") }
RunLoop.main.run()
