// Draws one dictionary entry from Steinert's API natively, to see what a panel
// without a web view would look like. Not product code.
//
//   swiftc -O -import-objc-header ../../crates/ttime-ffi/include/ttime.h \
//       render.swift ../../target/release/libttime_ffi.a -o render
//   ./render "byang chub sems dpa'" out.png [width]
//
// Headword and {wylie} passages inside definitions are converted to Tibetan with
// T-Time's own converter (ttime_convert); the rest is the API's plain text.

import Cocoa

let api = "https://dictionary.christian-steinert.de/backend/api"
let args = CommandLine.arguments
guard args.count >= 3 else {
    FileHandle.standardError.write("usage: render EWTS out.png [width]\n".data(using: .utf8)!)
    exit(2)
}
let term = args[1]
let outPath = args[2]
let width = CGFloat(args.count > 3 ? Double(args[3]) ?? 440 : 440)

// The bundled font, as the app registers it.
let fontURL = URL(fileURLWithPath: #filePath).deletingLastPathComponent()
    .appendingPathComponent("../../macos/Resources/NotoSerifTibetan.ttf")
CTFontManagerRegisterFontsForURL(fontURL as CFURL, .process, nil)
func tibetan(_ size: CGFloat) -> NSFont {
    NSFont(name: "NotoSerifTibetan-Regular", size: size) ?? .systemFont(ofSize: size)
}
func serif(_ size: CGFloat, italic: Bool = false, bold: Bool = false) -> NSFont {
    let name = bold ? "Georgia-Bold" : (italic ? "Georgia-Italic" : "Georgia")
    return NSFont(name: name, size: size) ?? .systemFont(ofSize: size)
}

func toTibetan(_ ewts: String) -> String {
    guard let p = ewts.withCString({ ttime_convert($0, false) }) else { return ewts }
    defer { ttime_string_free(p) }
    return String(cString: p)
}

// MARK: Fetch

func fetch(_ path: String) -> (Data?, TimeInterval) {
    var req = URLRequest(url: URL(string: api + path)!)
    req.setValue("dictionary-api-spike/0.1", forHTTPHeaderField: "User-Agent")
    let done = DispatchSemaphore(value: 0)
    var out: Data?
    let start = Date()
    URLSession.shared.dataTask(with: req) { d, _, _ in
        out = d
        done.signal()
    }.resume()
    done.wait()
    return (out, Date().timeIntervalSince(start))
}

let enc = term.addingPercentEncoding(withAllowedCharacters: .urlPathAllowed.subtracting(CharacterSet(charactersIn: "/?#&=+%")))!
let (data, elapsed) = fetch("/term/bo/" + enc)
guard let data = data, let entry = try? JSONSerialization.jsonObject(with: data) as? [String: String] else {
    FileHandle.standardError.write("no answer\n".data(using: .utf8)!)
    exit(1)
}
FileHandle.standardError.write(String(format: "%.0f ms, %d bytes, %d dictionaries\n", elapsed * 1000, data.count, entry.count).data(using: .utf8)!)

// English glosses first, in a fixed order; Tibetan-language dictionaries after.
let preferred = [
    "RangjungYeshe", "Hopkins2015", "Berzin", "IvesWaldo", "JimValby", "84000Dict", "DanMartin",
    "RichardBarron", "TsepakRigdzin", "ThomasDoctor", "Berzin-Def", "84000Definitions",
]
let names = entry.keys.sorted { a, b in
    let ia = preferred.firstIndex(of: a) ?? Int.max, ib = preferred.firstIndex(of: b) ?? Int.max
    return ia != ib ? ia < ib : a < b
}

// MARK: Build the text

let ink = NSColor(calibratedWhite: 0.12, alpha: 1)
let muted = NSColor(calibratedWhite: 0.45, alpha: 1)
let accent = NSColor(calibratedRed: 0.55, green: 0.18, blue: 0.12, alpha: 1)
let doc = NSMutableAttributedString()

func para(_ before: CGFloat, _ after: CGFloat = 0, indent: CGFloat = 0) -> NSParagraphStyle {
    let p = NSMutableParagraphStyle()
    p.paragraphSpacingBefore = before
    p.paragraphSpacing = after
    p.headIndent = indent
    p.firstLineHeadIndent = indent
    p.lineSpacing = 1.5
    return p
}

doc.append(NSAttributedString(string: toTibetan(term) + "\n", attributes: [.font: tibetan(30), .foregroundColor: ink, .paragraphStyle: para(0)]))
doc.append(NSAttributedString(string: term + "\n", attributes: [.font: serif(13, italic: true), .foregroundColor: muted, .paragraphStyle: para(0, 6)]))

/// A definition's plain text: `{wylie}` becomes Tibetan, `<term>` and friends become
/// a small label, `[sound:…]` is dropped, literal `\n` is a line break.
func body(_ raw: String) -> NSAttributedString {
    let text = raw.replacingOccurrences(of: "\\n", with: "\n")
        .replacingOccurrences(of: #"\[sound:[^\]]*\]"#, with: "", options: .regularExpression)
    let out = NSMutableAttributedString()
    let base: [NSAttributedString.Key: Any] = [.font: serif(13), .foregroundColor: ink]
    let pattern = try! NSRegularExpression(pattern: #"\{([^}]+)\}|<([a-z]+)>\s*"#)
    var last = text.startIndex
    for m in pattern.matches(in: text, range: NSRange(text.startIndex..., in: text)) {
        let r = Range(m.range, in: text)!
        out.append(NSAttributedString(string: String(text[last..<r.lowerBound]), attributes: base))
        if let w = Range(m.range(at: 1), in: text) {
            out.append(NSAttributedString(string: toTibetan(String(text[w])), attributes: [.font: tibetan(14), .foregroundColor: accent]))
        } else if let t = Range(m.range(at: 2), in: text) {
            out.append(NSAttributedString(string: text[t].uppercased() + "  ", attributes: [.font: NSFont.systemFont(ofSize: 9, weight: .semibold), .foregroundColor: muted, .kern: 0.6]))
        }
        last = r.upperBound
    }
    out.append(NSAttributedString(string: String(text[last...]), attributes: base))
    return out
}

for name in names {
    doc.append(NSAttributedString(string: name.uppercased() + "\n", attributes: [.font: NSFont.systemFont(ofSize: 9.5, weight: .semibold), .foregroundColor: muted, .kern: 0.8, .paragraphStyle: para(12, 3)]))
    let senses = entry[name]!.components(separatedBy: "\n-----\n")
    for (i, s) in senses.enumerated() {
        let line = NSMutableAttributedString()
        if senses.count > 1 {
            line.append(NSAttributedString(string: "\(i + 1). ", attributes: [.font: serif(13, bold: true), .foregroundColor: muted]))
        }
        line.append(body(s.trimmingCharacters(in: .whitespacesAndNewlines)))
        line.append(NSAttributedString(string: "\n"))
        line.addAttribute(.paragraphStyle, value: para(i == 0 ? 0 : 3, 0, indent: 0), range: NSRange(location: 0, length: line.length))
        doc.append(line)
    }
}
doc.append(NSAttributedString(string: "\nFrom Christian Steinert’s Tibetan–English dictionary. Each dictionary’s text belongs to its author.", attributes: [.font: NSFont.systemFont(ofSize: 9.5), .foregroundColor: muted, .paragraphStyle: para(8)]))

// MARK: Draw

let inset: CGFloat = 18
let storage = NSTextStorage(attributedString: doc)
let layout = NSLayoutManager()
let container = NSTextContainer(size: NSSize(width: width - inset * 2, height: .greatestFiniteMagnitude))
container.lineFragmentPadding = 0
layout.addTextContainer(container)
storage.addLayoutManager(layout)
layout.ensureLayout(for: container)
let used = layout.usedRect(for: container)
let height = min(ceil(used.height) + inset * 2, 1400)

let scale: CGFloat = 2
let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: Int(width * scale), pixelsHigh: Int(height * scale), bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
rep.size = NSSize(width: width, height: height)
NSGraphicsContext.saveGraphicsState()
let cg = NSGraphicsContext(bitmapImageRep: rep)!.cgContext
cg.translateBy(x: 0, y: height)
cg.scaleBy(x: 1, y: -1)
NSGraphicsContext.current = NSGraphicsContext(cgContext: cg, flipped: true)
NSColor(calibratedRed: 0.985, green: 0.975, blue: 0.955, alpha: 1).setFill()
NSRect(x: 0, y: 0, width: width, height: height).fill()
let glyphs = layout.glyphRange(for: container)
layout.drawBackground(forGlyphRange: glyphs, at: NSPoint(x: inset, y: inset))
layout.drawGlyphs(forGlyphRange: glyphs, at: NSPoint(x: inset, y: inset))
NSGraphicsContext.restoreGraphicsState()
try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: outPath))
