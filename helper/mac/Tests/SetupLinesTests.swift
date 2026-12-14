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
check(setupLines(screens: two, side: nil) == ["os mac", "screen 3432x1080", "pointer rel"], "two screens")
check(setupLines(screens: two, side: "left").last == "other left", "side")
check(!setupLines(screens: two, side: "up").contains { $0.hasPrefix("other") }, "bad side ignored")
check(setupLines(screens: [], side: nil) == ["os mac"], "no screens: no size")
check(setupLines(screens: one, side: nil, version: "0.1.0") == ["helper 0.1.0", "os mac", "screen 1512x982", "pointer abs"], "helper hello first")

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

print("\(total) checks, \(failed) failed")
if failed > 0 {
    exit(1)
}
