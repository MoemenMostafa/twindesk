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
/// so Right Ctrl + S doesn't type the install command again), `os mac`, `speed <v>` (the tracking
/// speed, so the switch's estimate of the cursor keeps up with it), `screen WxH`, `pointer rel|abs`,
/// `smooth on|off` with a relative pointer (the switch smooths only that one),
/// `other left|right` when the user picked a side, then `layout us|de` (for what the switch types).
/// macOS puts an absolute pointer on the main display only: with more than one screen the pointer
/// must be relative, smoothed or not ("Smooth pointer" in the menu). With one it is relative when
/// smoothed, else absolute. `smooth`: nil when the user never chose (see smoothOn). The same cases are checked for every helper in ../cases.txt.
func setupLines(screens: [ScreenFrame], side: String?, version: String? = nil,
                speed: Double? = nil, layout: String? = nil, smooth: Bool? = nil) -> [String] {
    var lines: [String] = []
    if let version = version, !version.isEmpty {
        lines.append("helper \(version)")
    }
    lines.append("os mac")
    if let speed = speed {
        lines.append("speed " + String(format: "%g", speed))
    }
    if !screens.isEmpty {
        let size = desktopSize(screens)
        lines.append("screen \(size.w)x\(size.h)")
        let on = smoothOn(screenCount: screens.count, saved: smooth)
        if screens.count > 1 || on {
            lines.append("pointer rel")
            lines.append(on ? "smooth on" : "smooth off")
        } else {
            lines.append("pointer abs")
        }
    }
    if let side = side, side == "left" || side == "right" {
        lines.append("other \(side)")
    }
    if let layout = layout, layout == "us" || layout == "de" {
        lines.append("layout \(layout)")
    }
    return lines
}

/// "Smooth pointer" in the menu: the user's choice (`saved`); until they make one, on with more than
/// one screen and off with one.
func smoothOn(screenCount: Int, saved: Bool?) -> Bool {
    return saved ?? (screenCount > 1)
}

/// Where that choice is saved: one for a single screen, one for several. Off means something else in
/// each (absolute, or relative and unsmoothed), so a Mac that gets docked keeps both choices.
func smoothKey(screenCount: Int) -> String {
    return screenCount > 1 ? "smoothPointerScreens" : "smoothPointer"
}

/// The keyboard input source in use, as a layout the switch can type with: US (and ABC, Apple's
/// default US-like one) or German; anything else none (the switch then types as US).
func layoutFromInputSource(_ id: String?) -> String? {
    switch id {
    case "com.apple.keylayout.US", "com.apple.keylayout.ABC": return "us"
    case "com.apple.keylayout.German": return "de"
    default: return nil
    }
}

/// The mouse tracking speed (`com.apple.mouse.scaling`, 0..3) as the defaults system hands it over
/// (a number, sometimes a string); none when unset or negative (acceleration turned off).
func speedSetting(_ value: Any?) -> Double? {
    var v: Double?
    if let n = value as? NSNumber {
        v = n.doubleValue
    } else if let s = value as? String {
        v = Double(s)
    }
    guard let speed = v, speed >= 0 else { return nil }
    return speed
}

// MARK: updates (the same cases as the Linux helper: ../update-cases.txt)

/// The version a release page names ("…/releases/tag/helper-v0.2.1" → "0.2.1"), or nil. The app asks
/// for releases/latest; GitHub redirects to the latest release's page.
func releaseVersion(fromURL url: String?) -> String? {
    guard let url = url, let r = url.range(of: "/releases/tag/helper-v", options: .backwards) else { return nil }
    let v = String(url[r.upperBound...])
    return versionParts(v) == nil ? nil : v
}

/// "0.10.2" → [0, 10, 2]; nil for anything but numbers and dots ("dev", "0.3.0-beta").
func versionParts(_ v: String?) -> [Int]? {
    guard let v = v, !v.isEmpty else { return nil }
    var parts: [Int] = []
    for p in v.split(separator: ".", omittingEmptySubsequences: false) {
        guard !p.isEmpty, p.allSatisfy({ $0.isASCII && $0.isNumber }), let n = Int(p) else { return nil }
        parts.append(n)
    }
    return parts
}

/// True when `latest` is newer than the running version (0.2 counts as 0.2.0). A "dev" build never updates.
func shouldUpdate(latest: String?, current: String) -> Bool {
    guard let a = versionParts(latest), let b = versionParts(current) else { return false }
    for i in 0..<max(a.count, b.count) {
        let x = i < a.count ? a[i] : 0
        let y = i < b.count ? b[i] : 0
        if x != y { return x > y }
    }
    return false
}
