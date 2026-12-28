// Unit tests for the helper, as a plain program (swiftc only, no XCTest). Run with ./test.sh, which
// compiles this file as main.swift together with Sources/SetupLines.swift and Sources/SwitchLink.swift.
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

// Setup lines from the screen layout
let one = [ScreenFrame(x: 0, y: 0, w: 1512, h: 982)]
let two = [ScreenFrame(x: 0, y: 0, w: 1512, h: 982), ScreenFrame(x: 1512, y: 0, w: 1920, h: 1080)]
let leftOfMain = [ScreenFrame(x: 0, y: 0, w: 1512, h: 982), ScreenFrame(x: -1920, y: -98, w: 1920, h: 1080)]
check(desktopSize(two) == (3432, 1080), "two side by side")
check(desktopSize(leftOfMain) == (3432, 1080), "negative origin")
check(desktopSize([ScreenFrame(x: 0, y: 0, w: 1469.5, h: 956.4)]) == (1470, 956), "rounded")
check(setupLines(screens: one, side: nil) == ["os mac", "screen 1512x982", "pointer abs"], "one screen")
check(setupLines(screens: two, side: nil) == ["os mac", "screen 3432x1080", "pointer rel", "smooth on"], "two screens")
check(setupLines(screens: two, side: "left").last == "other left", "side")
check(!setupLines(screens: two, side: "up").contains { $0.hasPrefix("other") }, "bad side ignored")
check(setupLines(screens: [], side: nil) == ["os mac"], "no screens: no size")
check(setupLines(screens: one, side: nil, version: "0.1.0") == ["helper 0.1.0", "os mac", "screen 1512x982", "pointer abs"], "helper hello first")

// "Smooth pointer" in the menu: the relative pointer, which the switch smooths. One screen: the user's
// choice, off until turned on. More screens: always on (macOS keeps an absolute pointer on the main one).
check(setupLines(screens: one, side: nil, smooth: true) == ["os mac", "screen 1512x982", "pointer rel", "smooth on"], "one screen, smooth on")
check(setupLines(screens: one, side: nil, smooth: false) == ["os mac", "screen 1512x982", "pointer abs"], "one screen, smooth off")
check(setupLines(screens: two, side: nil, smooth: false) == ["os mac", "screen 3432x1080", "pointer rel", "smooth off"], "two screens, smooth off: still relative")
check(setupLines(screens: [], side: nil, smooth: true) == ["os mac"], "no screens: no pointer line")
check(smoothOn(screenCount: 1, saved: nil) == false, "never chosen, one screen: off")
check(smoothOn(screenCount: 2, saved: nil) == true, "never chosen, two screens: on")
check(smoothOn(screenCount: 1, saved: true) == true, "one screen: the user's choice")
check(smoothOn(screenCount: 2, saved: false) == false, "two screens: the user's choice")
check(smoothKey(screenCount: 1) == "smoothPointer", "one screen: saved where 0.4.0 saved it")
check(smoothKey(screenCount: 0) == smoothKey(screenCount: 1), "no screens: as one")
check(smoothKey(screenCount: 3) == smoothKey(screenCount: 2), "several screens: one choice for all")
check(smoothKey(screenCount: 2) != smoothKey(screenCount: 1), "one and several screens: chosen apart")

// Link to the switch (no Bluetooth needed: the link is never started)
let notFound = nextAfterSearch(found: false)
check(notFound.state == .searching && notFound.retryIn == 10, "nothing found: keep searching, retry in 10 s")
check(nextAfterSearch(found: true).retryIn == nil, "found: no retry")
let sw = SwitchLink()
check(sw.state == .starting, "new link: starting")
sw.send(["os mac"])
check(sw.pendingForTest == ["os mac"], "not connected: lines kept for later")
sw.send(["os mac", "screen 1512x982", "pointer abs"])
check(sw.pendingForTest == ["os mac", "screen 1512x982", "pointer abs"], "newer lines replace unsent ones")
sw.hello("helper 0.1.0")
check(sw.pendingForTest == ["os mac", "screen 1512x982", "pointer abs", "helper 0.1.0"], "hello queued after unsent lines")
sw.hello("helper 0.1.0")
check(sw.pendingForTest.filter { $0 == "helper 0.1.0" }.count == 1, "hello not queued twice")
check(helperVersion(nil) == "dev" && helperVersion("") == "dev" && helperVersion("0.1.0") == "0.1.0", "version fallback")
check(isSwitchName("Twindesk PC 1") && isSwitchName("Twindesk PC 2"), "switch names")
check(!isSwitchName("Twindesk setup") && !isSwitchName(nil) && !isSwitchName("Magic Keyboard"), "not the switch")
check(pcLabel(fromName: "Twindesk PC 2") == "PC 2" && pcLabel(fromName: "Twindesk PC 1") == "PC 1", "PC from the name")
check(pcLabel(fromName: nil) == "?" && pcLabel(fromName: "Twindesk") == "?", "no PC in the name")

// Speed and keyboard layout (0.2.0)
check(layoutFromInputSource("com.apple.keylayout.US") == "us", "US input source")
check(layoutFromInputSource("com.apple.keylayout.ABC") == "us", "ABC input source")
check(layoutFromInputSource("com.apple.keylayout.German") == "de", "German input source")
check(layoutFromInputSource("com.apple.keylayout.French") == nil && layoutFromInputSource(nil) == nil, "other layouts: none")
check(speedSetting(NSNumber(value: 2.5)) == 2.5, "speed as a number")
check(speedSetting("0.6875") == 0.6875, "speed as a string")
check(speedSetting(NSNumber(value: -1)) == nil, "acceleration off: no speed")
check(speedSetting(nil) == nil, "speed not set: none")

// The cases shared with the Linux and Windows helpers (../cases.txt, path given by test.sh)
let casesPath = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "../cases.txt"
var macCases = 0
if let text = try? String(contentsOfFile: casesPath, encoding: .utf8) {
    for raw in text.split(separator: "\n") {
        let line = raw.trimmingCharacters(in: .whitespaces)
        if line.isEmpty || line.hasPrefix("#") { continue }
        let p = line.components(separatedBy: "|").map { $0.trimmingCharacters(in: .whitespaces) }
        guard p.count == 8 else { check(false, "bad case line: \(line)"); continue }
        guard p[1] == "mac" else { continue }
        let screens = p[2].split(separator: ";").map { r -> ScreenFrame in
            let v = r.split(separator: ",").map { Double($0.trimmingCharacters(in: .whitespaces)) ?? .nan }
            return ScreenFrame(x: v[0], y: v[1], w: v[2], h: v[3])
        }
        let got = setupLines(screens: screens, side: p[3].isEmpty ? nil : p[3], version: p[4].isEmpty ? nil : p[4],
                             speed: p[5].isEmpty ? nil : Double(p[5]), layout: p[6].isEmpty ? nil : p[6])
        check(got == p[7].split(separator: ";").map(String.init), "case \(p[0]): got \(got)")
        macCases += 1
    }
}
check(macCases >= 4, "shared cases read from \(casesPath)")

// Updates: the cases shared with the Linux helper (../update-cases.txt, path given by test.sh)
check(releaseVersion(fromURL: nil) == nil, "no URL: no version")
let updatePath = CommandLine.arguments.count > 2 ? CommandLine.arguments[2] : "../update-cases.txt"
var updateCases = 0
if let text = try? String(contentsOfFile: updatePath, encoding: .utf8) {
    for raw in text.split(separator: "\n") {
        let line = raw.trimmingCharacters(in: .whitespaces)
        if line.isEmpty || line.hasPrefix("#") { continue }
        let p = line.components(separatedBy: "|").map { $0.trimmingCharacters(in: .whitespaces) }
        guard p.count == 4 else { check(false, "bad update case: \(line)"); continue }
        let got = releaseVersion(fromURL: p[0])
        check(got == (p[2] == "-" ? nil : p[2]), "update case \(p[0]): read \(got ?? "none")")
        check(shouldUpdate(latest: got, current: p[1]) == (p[3] == "yes"), "update case \(p[0]) from \(p[1])")
        updateCases += 1
    }
}
check(updateCases >= 8, "update cases read from \(updatePath)")

print("\(total) checks, \(failed) failed")
if failed > 0 {
    exit(1)
}
