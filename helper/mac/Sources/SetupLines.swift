// What the helper tells the switch about this Mac: pure logic, no AppKit, unit-tested.
import Foundation

/// One screen's frame in points, as `NSScreen.frame` gives it (origin can be negative).
struct ScreenFrame {
    let x, y, w, h: Double
}

/// All screens as one rectangle (the union of their frames), in points, rounded.
func desktopSize(_ screens: [ScreenFrame]) -> (w: Int, h: Int) {
    guard let first = screens.first else { return (0, 0) }
    var minX = first.x, minY = first.y
    var maxX = first.x + first.w, maxY = first.y + first.h
    for s in screens {
        minX = min(minX, s.x)
        minY = min(minY, s.y)
        maxX = max(maxX, s.x + s.w)
        maxY = max(maxY, s.y + s.h)
    }
    return (Int((maxX - minX).rounded()), Int((maxY - minY).rounded()))
}

/// The helper's version for the `helper` line: "dev" for a bare binary without one, so the switch
/// still knows the helper runs.
func helperVersion(_ bundleVersion: String?) -> String {
    guard let v = bundleVersion, !v.isEmpty else { return "dev" }
    return v
}

/// The setup lines, in order: `helper <version>` (with a version: tells the switch the helper runs here,
/// so Right Ctrl + S doesn't type the install command again), `os mac`, `screen WxH`, `pointer rel|abs`,
/// then `other left|right` when the user picked a side. macOS puts an absolute pointer on the main
/// display only: with more than one screen the pointer must be relative.
func setupLines(screens: [ScreenFrame], side: String?, version: String? = nil) -> [String] {
    var lines: [String] = []
    if let version = version, !version.isEmpty {
        lines.append("helper \(version)")
    }
    lines.append("os mac")
    if !screens.isEmpty {
        let size = desktopSize(screens)
        lines.append("screen \(size.w)x\(size.h)")
        lines.append(screens.count > 1 ? "pointer rel" : "pointer abs")
    }
    if let side = side, side == "left" || side == "right" {
        lines.append("other \(side)")
    }
    return lines
}
