// Tests for the shared clipboard's pure parts, as a plain program (swiftc only, no XCTest). Run with
// ./test.sh, which compiles this file as main.swift together with Sources/Clipboard.swift and passes
// the path of ../clip-cases.txt (the cases the Linux helper and the firmware's host tests also read).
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

/// A case's text field: <N×c> is c N times; \n \r \\ \| are escapes.
func unescape(_ t: String) -> String {
    if t.hasPrefix("<"), t.hasSuffix(">"), let x = t.firstIndex(of: "×") {
        let count = Int(t[t.index(after: t.startIndex)..<x])
        let c = t[t.index(after: x)..<t.index(before: t.endIndex)]
        if let count = count, c.count == 1 {
            return String(repeating: String(c), count: count)
        }
    }
    var out = ""
    var escaped = false
    for ch in t {
        if escaped {
            let m: Character = ch == "n" ? "\n" : (ch == "r" ? "\r" : ch)
            out.append(m)
            escaped = false
        } else if ch == "\\" {
            escaped = true
        } else {
            out.append(ch)
        }
    }
    return out
}

/// Fields split on "|" not preceded by a backslash, trimmed (as the Python reader does).
func splitFields(_ line: String) -> [String] {
    var parts = [String]()
    var cur = ""
    var prev: Character = " "
    for ch in line {
        if ch == "|" && prev != "\\" {
            parts.append(cur)
            cur = ""
        } else {
            cur.append(ch)
        }
        prev = ch
    }
    parts.append(cur)
    return parts.map { $0.trimmingCharacters(in: .whitespaces) }
}

// MARK: the shared cases

check(clipCRC32(Data("123456789".utf8)) == 0xCBF4_3926, "CRC-32 check value")
let casesPath = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "../clip-cases.txt"
var clipCases = 0
if let text = try? String(contentsOfFile: casesPath, encoding: .utf8) {
    for line in text.components(separatedBy: "\n") {
        if line.trimmingCharacters(in: .whitespaces).isEmpty || line.hasPrefix("#") { continue }
        let p = splitFields(line)
        guard p.count == 5, let mtu = Int(p[1]), let id = UInt8(p[2]) else {
            check(false, "bad clip case: \(line)")
            continue
        }
        let data = Data(clipNormalize(unescape(p[3])).utf8)
        let got = clipPackets(data, mtu: mtu, id: id)
        let exp = p[4]
        if exp == "none" {
            check(got.isEmpty, "case \(p[0]): nothing sent")
        } else if exp.hasPrefix("count=") {
            var d = [String: String]()
            for kv in exp.split(separator: " ") {
                let a = kv.split(separator: "=")
                if a.count == 2 { d[String(a[0])] = String(a[1]) }
            }
            check(got.count == Int(d["count"] ?? "") ?? -1, "case \(p[0]): \(got.count) packets")
            check(got.first == hex(d["first"] ?? ""), "case \(p[0]): first packet")
            check(got.last == hex(d["last"] ?? ""), "case \(p[0]): last packet")
        } else {
            check(got == exp.split(separator: ";").map { hex(String($0)) }, "case \(p[0]): packets")
        }
        if exp != "none" {
            let rx = ClipReceiver()
            let results = got.map { rx.feed($0) }
            check(results.last.flatMap { $0 } == data, "case \(p[0]): put back together")
            check(results.dropLast().allSatisfy { $0 == nil }, "case \(p[0]): nothing before the end")
        }
        clipCases += 1
    }
}
check(clipCases >= 10, "clip cases read from \(casesPath)")

// MARK: the receiver drops what's wrong

func start(_ id: UInt8, _ d: Data, crc: UInt32? = nil) -> Data {
    let c = crc ?? clipCRC32(d)
    return Data([1, id, UInt8(d.count & 0xFF), UInt8(d.count >> 8),
                 UInt8(c & 0xFF), UInt8((c >> 8) & 0xFF), UInt8((c >> 16) & 0xFF), UInt8(c >> 24)])
}

func dat(_ id: UInt8, _ off: Int, _ d: Data) -> Data {
    return Data([2, id, UInt8(off & 0xFF), UInt8(off >> 8)]) + d
}

func fresh(_ text: String = "hello", _ id: UInt8 = 9) -> ClipReceiver {
    let rx = ClipReceiver()
    _ = rx.feed(start(id, Data(text.utf8)))
    return rx
}

let hello = Data("hello".utf8)
check(fresh().feed(dat(9, 1, Data("ello".utf8))) == nil, "gap dropped")
check(fresh().feed(dat(8, 0, hello)) == nil, "another id dropped")
check(fresh().feed(dat(9, 0, Data("hello!".utf8))) == nil, "too many bytes dropped")
let badCRC = ClipReceiver()
_ = badCRC.feed(start(9, hello, crc: clipCRC32(hello) &+ 1))
_ = badCRC.feed(dat(9, 0, Data("hel".utf8)))
check(badCRC.feed(dat(9, 3, Data("lo".utf8))) == nil, "bad CRC dropped")
check(ClipReceiver().feed(dat(9, 0, hello)) == nil, "nothing active")
check(ClipReceiver().feed(start(9, Data())) == nil, "length 0")
check(ClipReceiver().feed(Data([2, 9])) == nil, "short packet doesn't crash")
check(ClipReceiver().feed(Data()) == nil, "empty packet")
let tooBig = ClipReceiver()
_ = tooBig.feed(start(9, Data(repeating: 0x61, count: 16385)))
check(tooBig.feed(dat(9, 0, Data("a".utf8))) == nil, "over 16 KB ignored")
check(fresh().feed(dat(9, 0, hello)) == hello, "a good one")
for second: UInt8 in [5, 6] {
    let rx = fresh("abcdef", 5)
    _ = rx.feed(dat(5, 0, Data("abc".utf8)))
    _ = rx.feed(start(second, Data("xy".utf8)))
    check(rx.feed(dat(second, 0, Data("xy".utf8))) == Data("xy".utf8), "any Start restarts (\(second))")
}
check(clipNextID(1) == 2 && clipNextID(255) == 1 && clipNextID(0) == 1, "ids")
check(clipNormalize("a\r\nb\rc\n") == "a\nb\nc\n", "line endings")

// MARK: the share rules (the same cases as the Linux helper's ClipShareTests)

func packetsOf(_ s: String, _ mtu: Int, _ id: UInt8) -> [Data] {
    return clipPackets(Data(s.utf8), mtu: mtu, id: id)
}

do {  // copy sends packets
    let s = ClipShare()
    s.onConnect(mtu: 64)
    check(s.onCopy("hello\r\nworld") == packetsOf("hello\nworld", 64, 1), "copy sends packets")
    check(s.status() == "Clipboard: shared 11 B to the other PC", "copy status: \(s.status())")
}
do {  // not connected, empty, the same again, off
    let s = ClipShare()
    check(s.onCopy("a").isEmpty, "not connected not queued")
    s.onConnect(mtu: 64)
    check(s.status() == "Clipboard: on", "status before any text")
    check(s.onCopy("").isEmpty, "empty not sent")
    check(!s.onCopy("a").isEmpty, "first copy sent")
    check(s.onCopy("a").isEmpty, "same as last crossed not sent")
    s.enabled = false
    check(s.onCopy("b").isEmpty && s.status() == "Clipboard: off", "off")
}
do {
    let s = ClipShare()
    s.onConnect(mtu: 64)
    s.available = false
    check(s.status() == "Clipboard: needs a switch update" && s.onCopy("a").isEmpty, "needs a switch update")
}
do {
    let s = ClipShare()
    s.onConnect(mtu: 64)
    check(s.onCopy(String(repeating: "x", count: 16385)).isEmpty, "too big not sent")
    check(s.status() == "Clipboard: last copy too big to share (16 KB)", "too big: \(s.status())")
}
do {  // received text set once, not sent back
    let s = ClipShare()
    s.onConnect(mtu: 64)
    let text = "مرحبا 👋"
    let got = packetsOf(text, 64, 7).map { s.onPacket($0) }
    check(got.last.flatMap { $0 } == text && got.dropLast().allSatisfy { $0 == nil }, "received text")
    check(s.status() == "Clipboard: got 15 B from the other PC", "received status: \(s.status())")
    check(s.onCopy(text).isEmpty, "received text not sent back")
}
do {  // own set not sent back, even reported twice
    let s = ClipShare()
    s.onConnect(mtu: 64)
    packetsOf("B", 64, 3).forEach { _ = s.onPacket($0) }
    check(s.onCopy("B").isEmpty && s.onCopy("B").isEmpty, "own set not sent back")
}
do {  // copy A, receive B, copy A again: A is sent
    let s = ClipShare()
    s.onConnect(mtu: 64)
    _ = s.onCopy("A")
    packetsOf("B", 64, 3).forEach { _ = s.onPacket($0) }
    check(!s.onCopy("A").isEmpty, "copy A receive B copy A again")
}
do {
    let s = ClipShare()
    s.onConnect(mtu: 64)
    s.enabled = false
    check(packetsOf("B", 64, 3).map { s.onPacket($0) }.last.flatMap { $0 } == nil, "off ignores received")
}
do {  // a reconnect drops half a text
    let s = ClipShare()
    s.onConnect(mtu: 64)
    let pk = clipPackets(Data(repeating: 0x78, count: 200), mtu: 64, id: 4)
    pk.prefix(2).forEach { _ = s.onPacket($0) }
    s.onDisconnect()
    s.onConnect(mtu: 64)
    check(pk.dropFirst(2).map { s.onPacket($0) }.last.flatMap { $0 } == nil, "reconnect drops half")
}
do {
    let s = ClipShare()
    s.onConnect(mtu: 23)
    check(s.onCopy("a").first?[1] == 1 && s.onCopy("b").first?[1] == 2, "ids count up per text")
}
do {
    let s = ClipShare()
    s.problem = "Clipboard: allow pasting in System Settings › Privacy & Security"
    s.onConnect(mtu: 64)
    check(s.status() == "Clipboard: allow pasting in System Settings › Privacy & Security", "problem shown")
}
check([512, 1229, 43008].map(sizeText) == ["512 B", "1.2 KB", "42 KB"], "size text")
for t in secretPasteboardTypes {
    check(isSecretCopy(types: ["public.utf8-plain-text", t]), "secret marker \(t)")
}
check(!isSecretCopy(types: ["public.utf8-plain-text"]), "plain text is not secret")

print("\(total) clipboard checks, \(failed) failed")
if failed > 0 {
    exit(1)
}
