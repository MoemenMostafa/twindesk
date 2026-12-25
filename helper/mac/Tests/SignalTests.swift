// Tests for the weak-signal warning's pure part, as a plain program (swiftc only, no XCTest). Run with
// ./test.sh, which passes the path of ../signal-cases.txt (the Linux helper and the firmware read it too).
import Foundation

var total = 0
var failed = 0

func check(_ cond: Bool, _ name: String) {
    total += 1
    if !cond {
        failed += 1
        print("FAIL: \(name)")
    }
}

func hex(_ s: String) -> Data {
    var out = [UInt8]()
    var i = s.startIndex
    while i < s.endIndex {
        let j = s.index(i, offsetBy: 2)
        out.append(UInt8(s[i..<j], radix: 16) ?? 0)
        i = j
    }
    return Data(out)
}

/// "m-9,52 k-5" as in the case file.
func reading(_ t: String) -> SignalReading {
    var r = SignalReading(mouse: nil, late: nil, kbd: nil)
    for part in t.split(separator: " ") {
        let n = part.dropFirst().split(separator: ",").map { Int($0) }
        if part.hasPrefix("m") {
            r.mouse = n[0]
            r.late = n.count > 1 ? n[1] : nil
        } else if part.hasPrefix("k") {
            r.kbd = n[0]
        }
    }
    return r
}

let text = try! String(contentsOfFile: CommandLine.arguments[1], encoding: .utf8)
let shown: [String: String] = ["good": "good", "weak": "weak, move the switch closer"]
var packets = 0
var cases = 0
for raw in text.components(separatedBy: "\n") {
    let l = raw.trimmingCharacters(in: .whitespaces)
    if l.isEmpty || l.hasPrefix("#") { continue }
    let p = l.components(separatedBy: "|").map { $0.trimmingCharacters(in: .whitespaces) }
    if p[0] == "packet" && p.count == 4 {
        packets += 1
        check(parseSignal(hex(p[2])) == (p[3] == "none" ? nil : reading(p[3])), "packet: \(p[1])")
    } else if p.count == 5 {
        cases += 1
        let w = SignalWatch()
        var told = [Int]()
        for (i, r) in p[1].components(separatedBy: ";").enumerated()
        where w.feed(reading(r.trimmingCharacters(in: .whitespaces)), now: 1e9 + 60 * Double(i + 1)) {
            told.append(i + 1)
        }
        let n = Int(p[4]) ?? -1
        check(told == (n == 0 ? [] : [n]), "\(p[0]): notified after \(told), want \(n)")
        check(w.mouseLine == shown[p[2]].map { "Mouse signal: \($0)" }, "\(p[0]): mouse line")
        check(w.kbdLine == shown[p[3]].map { "Keyboard signal: \($0)" }, "\(p[0]): keyboard line")
    } else {
        check(false, "bad case line: \(l)")
    }
}
check(packets >= 10, "packet cases read")
check(cases >= 18, "watch cases read")

let bad = SignalReading(mouse: -9, late: 52, kbd: -5)
let day: TimeInterval = 24 * 3600
let once = SignalWatch()
let first = (0..<5).map { once.feed(bad, now: 1e9 + Double($0)) }
check(first == [false, false, false, false, true], "told after five")
check(!once.feed(bad, now: 1e9 + 4 + day - 60), "not again within a day")
check(once.feed(bad, now: 1e9 + 4 + day), "again after a day")
let back = SignalWatch(warned: 2e9)
check((0..<5).map { back.feed(bad, now: 1e9 + Double($0)) }.contains(true), "a clock set back doesn't silence it")
let again = SignalWatch()
for i in 0..<4 { _ = again.feed(bad, now: 1e9 + Double(i)) }
again.reset()
check(again.mouseLine == nil && again.kbdLine == nil, "reset hides both lines")
check(!again.feed(bad, now: 1e9 + 9), "reset starts the count again")

print("signal: \(total - failed) of \(total) passed")
exit(failed == 0 ? 0 : 1)
