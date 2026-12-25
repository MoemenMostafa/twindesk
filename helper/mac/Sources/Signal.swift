// How well the switch hears its keyboard and mouse: two menu lines and, at most once a day, a
// notification. Once a minute the switch sends a packet 0x03 on the clipboard characteristic (also with
// sharing off). Rules as in the Linux helper; both are tested against ../signal-cases.txt.
import Foundation

let signalWeakDB = -8.0                       // this or lower, the median of the last readings, is weak
let signalLatePM = 40                         // more late mouse reports per thousand than this is what a hand notices
let signalReadings = 5                        // one a minute
let signalLineReadings = 3                    // fewer say nothing in the menu: one minute can be 10 dB off the next (bench)
let signalQuiet: TimeInterval = 24 * 3600     // at most one notification in this time
let signalStale: TimeInterval = 150           // no packet for this long: not known any more
let signalText = "Your mouse's signal is weak. Try moving the switch closer to it."

/// One minute's reading; nil for what isn't known. dB under Bluetooth's ideal range (0 = in it).
struct SignalReading: Equatable {
    var mouse: Int?
    var late: Int?  // mouse reports per thousand
    var kbd: Int?
}

/// The reading in a packet from the switch; nil when it isn't a signal packet.
func parseSignal(_ packet: Data) -> SignalReading? {
    let b = [UInt8](packet)
    guard b.count >= 5, b[0] == 3 else { return nil }
    let mouse = Int(Int8(bitPattern: b[1]))
    let late = Int(b[2]) | Int(b[3]) << 8
    let kbd = Int(Int8(bitPattern: b[4]))
    return SignalReading(mouse: mouse == 127 ? nil : mouse, late: late == 0xFFFF ? nil : late,
                         kbd: kbd == 127 ? nil : kbd)
}

private func median(_ values: [Int]) -> Double {
    let v = values.sorted()
    return Double(v[(v.count - 1) / 2] + v[v.count / 2]) / 2
}

/// The last minutes' readings: the two menu lines, and when to notify.
final class SignalWatch {
    private(set) var warned: TimeInterval  // unix time of the last notification
    private var mouse = [Int]()
    private var kbd = [Int]()
    private var used = [(db: Int, late: Int)]()  // the minutes in a row with the mouse in use on this Mac

    init(warned: TimeInterval = 0) {
        self.warned = warned
    }

    func reset() {
        mouse = []
        kbd = []
        used = []
    }

    /// One minute's reading; true when the user should be told now.
    func feed(_ r: SignalReading, now: TimeInterval) -> Bool {
        mouse = r.mouse.map { Array((mouse + [$0]).suffix(signalReadings)) } ?? []
        kbd = r.kbd.map { Array((kbd + [$0]).suffix(signalReadings)) } ?? []
        if let db = r.mouse, let late = r.late {
            used = Array((used + [(db: db, late: late)]).suffix(signalReadings))
        } else {
            used = []
        }
        guard used.count == signalReadings, abs(now - warned) >= signalQuiet,
              median(used.map { $0.db }) <= signalWeakDB,
              used.reduce(0, { $0 + $1.late }) > signalLatePM * signalReadings else { return false }
        warned = now
        return true
    }

    private func line(_ what: String, _ readings: [Int]) -> String? {
        if readings.count < signalLineReadings { return nil }
        return "\(what) signal: " + (median(readings) <= signalWeakDB ? "weak, move the switch closer" : "good")
    }

    var mouseLine: String? { return line("Mouse", mouse) }
    var kbdLine: String? { return line("Keyboard", kbd) }
}
