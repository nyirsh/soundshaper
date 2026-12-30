/*
 * Draws every picture of the apps from logo.svg and the PS4 app's font, on a Mac, from the repository's folder:
 *   swift -O shared/art/draw.swift
 * The opener (logo and name) is also the screen SoundShaper adds to the game: its background is the one of the game's Santa Monica
 * screen, which it is shown with.
 */
import AppKit

let logo = NSImage(contentsOfFile: "shared/art/logo.svg")!
let fontURL = URL(fileURLWithPath: "ps4/pkg/font.ttf") as CFURL
CTFontManagerRegisterFontsForURL(fontURL, .process, nil)
let descriptor = (CTFontManagerCreateFontDescriptorsFromURL(fontURL) as! [CTFontDescriptor])[0]
let srgb = CGColorSpace(name: CGColorSpace.sRGB)!

func rgb(_ v: Int) -> NSColor {
    NSColor(srgbRed: Double(v >> 16) / 255, green: Double(v >> 8 & 255) / 255, blue: Double(v & 255) / 255, alpha: 1)
}

func canvas(_ w: Int, _ h: Int, alpha: Bool = false, _ draw: () -> Void) -> CGImage {
    let info = alpha ? CGImageAlphaInfo.premultipliedLast : .noneSkipLast
    let c = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4, space: srgb, bitmapInfo: info.rawValue)!
    c.interpolationQuality = .high
    NSGraphicsContext.current = NSGraphicsContext(cgContext: c, flipped: false)
    draw()
    return c.makeImage()!
}

func save(_ image: CGImage, _ path: String) {
    let to = CGImageDestinationCreateWithURL(URL(fileURLWithPath: path) as CFURL, "public.png" as CFString, 1, nil)!
    CGImageDestinationAddImage(to, image, nil)
    guard CGImageDestinationFinalize(to) else { fatalError(path) }
}

func scale(_ k: Double) {
    let t = NSAffineTransform()
    t.scale(by: k)
    t.concat()
}

func drawLogo(_ box: NSRect) {
    NSGraphicsContext.saveGraphicsState()
    NSBezierPath(roundedRect: box, xRadius: box.width * 0.16, yRadius: box.width * 0.16).addClip()
    logo.draw(in: box)
    NSGraphicsContext.restoreGraphicsState()
}

/* The name, its letters `size` high in points, from x on, or around x */
func drawName(_ size: Double, x: Double, y: Double, centered: Bool = false) {
    let brown = rgb(0x4c3a33), kern = size * 14 / 150
    let name = NSAttributedString(string: "SOUND SHAPER", attributes: [
        .font: CTFontCreateWithFontDescriptor(descriptor, size, nil) as NSFont, .foregroundColor: brown, .strokeColor: brown,
        .strokeWidth: -3.5, .kern: kern])
    let width = name.size().width - kern
    name.draw(at: NSPoint(x: centered ? x - width / 2 : x, y: y))
}

/* The logo and the name, laid out 1920 wide */
func opener(_ w: Int, _ h: Int) -> CGImage {
    canvas(w, h) {
        let k = Double(w) / 1920, height = Double(h) / k, lift = (height - 1080) / 2
        scale(k)
        let stops: [(Double, Int)] = [(0, 0xf0e3dd), (0.5, 0xf0e3dd), (0.6, 0xefe2dc), (0.7, 0xece0da), (0.8, 0xe7dbd5), (0.9, 0xe1d5cf), (1, 0xdacfcb)]
        let middle = NSPoint(x: 960, y: height / 2)
        NSGradient(colors: stops.map { rgb($0.1) }, atLocations: stops.map { CGFloat($0.0) }, colorSpace: .sRGB)!
            .draw(fromCenter: middle, radius: 0, toCenter: middle, radius: (960 * 960 + height * height / 4).squareRoot(), options: [.drawsAfterEndingLocation])
        drawLogo(NSRect(x: 700, y: 390 + lift, width: 520, height: 520))
        drawName(150, x: 960, y: 140 + lift, centered: true)
    }
}

/* What goes behind or in a console's own menus: one colour, and something on it */
func plain(_ w: Int, _ h: Int, _ draw: () -> Void) -> CGImage {
    canvas(w, h) {
        rgb(0xf0e3dd).setFill()
        NSRect(x: 0, y: 0, width: w, height: h).fill()
        draw()
    }
}

/* With a palette of 256 colours, the only PNGs the Vita takes for its bubble: median cut, then k-means, and the error spread over the next pixels */
func palette(_ image: CGImage) -> CGImage {
    let w = image.width, h = image.height
    let data = image.dataProvider!.data! as Data, row = image.bytesPerRow
    var px = [Float](repeating: 0, count: w * h * 3), counts = [Int: Int]()
    for y in 0..<h { for x in 0..<w {
        let at = y * row + x * 4, r = Int(data[at]), g = Int(data[at + 1]), b = Int(data[at + 2])
        px[(y * w + x) * 3] = Float(r); px[(y * w + x) * 3 + 1] = Float(g); px[(y * w + x) * 3 + 2] = Float(b)
        counts[r << 16 | g << 8 | b, default: 0] += 1
    } }
    typealias Entry = (c: [Int], n: Int)
    func spread(_ box: [Entry]) -> (Int, Int) {
        (0..<3).map { i in (box.map { $0.c[i] }.max()! - box.map { $0.c[i] }.min()!, i) }.max { $0.0 < $1.0 }!
    }
    var boxes: [[Entry]] = [counts.map { ([$0.key >> 16, $0.key >> 8 & 255, $0.key & 255], $0.value) }.sorted { $0.c.lexicographicallyPrecedes($1.c) }]
    var spreads = [spread(boxes[0])]
    while boxes.count < 256 {
        let i = spreads.indices.max { spreads[$0].0 < spreads[$1].0 }!
        if spreads[i].0 == 0 { break }
        let axis = spreads[i].1, sorted = boxes[i].sorted { $0.c[axis] < $1.c[axis] }
        let cut = (sorted.first!.c[axis] + sorted.last!.c[axis]) / 2
        let low = sorted.filter { $0.c[axis] <= cut }, high = sorted.filter { $0.c[axis] > cut }
        boxes[i] = low; boxes.append(high)
        spreads[i] = spread(low); spreads.append(spread(high))
    }
    var colours = boxes.map { box -> [Float] in
        let n = Float(box.reduce(0) { $0 + $1.n })
        return (0..<3).map { i in (box.reduce(Float(0)) { $0 + Float($1.c[i] * $1.n) } / n).rounded() }
    }
    /* Rare colours, the edges of the letters, count for more than their number */
    let all = boxes[0...].flatMap { $0 }
    for _ in 0..<12 {
        var sums = [[Float]](repeating: [0, 0, 0, 0], count: colours.count)
        for e in all {
            let r = Float(e.c[0]), g = Float(e.c[1]), b = Float(e.c[2]), weight = Float(e.n).squareRoot()
            var best = 0, least = Float.infinity
            for (i, c) in colours.enumerated() {
                let d = (c[0] - r) * (c[0] - r) + (c[1] - g) * (c[1] - g) + (c[2] - b) * (c[2] - b)
                if d < least { least = d; best = i }
            }
            sums[best][0] += r * weight; sums[best][1] += g * weight; sums[best][2] += b * weight; sums[best][3] += weight
        }
        for i in colours.indices where sums[i][3] > 0 { colours[i] = (0..<3).map { (sums[i][$0] / sums[i][3]).rounded() } }
    }
    var out = [UInt8](repeating: 0, count: w * h)
    for y in 0..<h { for x in 0..<w {
        let at = (y * w + x) * 3, r = px[at], g = px[at + 1], b = px[at + 2]
        var best = 0, least = Float.infinity
        for (i, c) in colours.enumerated() {
            let d = (c[0] - r) * (c[0] - r) + (c[1] - g) * (c[1] - g) + (c[2] - b) * (c[2] - b)
            if d < least { least = d; best = i }
        }
        out[y * w + x] = UInt8(best)
        for i in 0..<3 {
            let e = (px[at + i] - colours[best][i]) * 0.75
            for (dx, dy, k) in [(1, 0, 7), (-1, 1, 3), (0, 1, 5), (1, 1, 1)] as [(Int, Int, Float)] where x + dx >= 0 && x + dx < w && y + dy < h {
                px[((y + dy) * w + x + dx) * 3 + i] += e * k / 16
            }
        }
    } }
    let table = colours.flatMap { $0.map { UInt8($0) } }
    let space = CGColorSpace(indexedBaseSpace: srgb, last: colours.count - 1, colorTable: table)!
    return CGImage(width: w, height: h, bitsPerComponent: 8, bitsPerPixel: 8, bytesPerRow: w, space: space, bitmapInfo: [],
                   provider: CGDataProvider(data: Data(out) as CFData)!, decode: nil, shouldInterpolate: false, intent: .defaultIntent)!
}

func icon(_ size: Int) -> CGImage { canvas(size, size) { logo.draw(in: NSRect(x: 0, y: 0, width: size, height: size)) } }

/* The game's start screen on the PS3 and the PS4, and the PS4 app's opener */
save(opener(1920, 1080), "shared/art/start-screen.png")
/* In the app, beside its name, on its background: twice the size it has on the Vita */
save(canvas(80, 80) {
    rgb(0xf0e3dd).setFill()
    NSRect(x: 0, y: 0, width: 80, height: 80).fill()
    drawLogo(NSRect(x: 0, y: 0, width: 80, height: 80))
}, "shared/art/header-logo.png")
/* The PS4 */
save(icon(512), "ps4/pkg/icon0.png")
/* The PS5, whose build makes it a .dds; its icon is the PS4's */
save(opener(3840, 2160), "ps5/pkg/opener.png")
/* The PS3: behind the XMB, only the colour; over it, in place of the app's name, ours: PIC0 on a 16:9 screen, PIC2 on a 4:3 one */
save(plain(1920, 1080) {}, "ps3/pkg/files/PIC1.PNG")
save(canvas(1000, 560, alpha: true) { drawName(80, x: 20, y: 236) }, "ps3/pkg/files/PIC0.PNG")
save(canvas(310, 250, alpha: true) { drawName(31, x: 8, y: 107) }, "ps3/pkg/files/PIC2.PNG")
save(canvas(320, 176, alpha: true) { logo.draw(in: NSRect(x: 72, y: 0, width: 176, height: 176)) }, "ps3/pkg/ICON0.PNG")
/* The Vita: its game's start screen, the opener, the bubble, and the LiveArea, with the picture that starts the app in its middle */
save(opener(960, 544), "psv/start-screen.png")
save(palette(opener(960, 544)), "psv/sce_sys/pic0.png")
save(palette(icon(128)), "psv/sce_sys/icon0.png")
save(palette(plain(840, 500) { drawName(56, x: 420, y: 36, centered: true) }), "psv/sce_sys/livearea/contents/bg.png")
save(palette(plain(280, 158) { drawLogo(NSRect(x: 76, y: 15, width: 128, height: 128)) }), "psv/sce_sys/livearea/contents/startup.png")
