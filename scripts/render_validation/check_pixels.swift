//
//  check_pixels.swift
//  Markline
//
//  Created by tsuijunxi on 11/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import Foundation
import CoreGraphics
import ImageIO

guard CommandLine.arguments.count == 2 else { fatalError("Usage: swift check_pixels.swift RESULTS_DIR") }
let root = URL(fileURLWithPath: CommandLine.arguments[1], isDirectory: true)
let files = FileManager.default.enumerator(at: root, includingPropertiesForKeys: nil)!
var results: [[String: Any]] = []
var failures = 0
for case let file as URL in files {
    let name = file.lastPathComponent
    guard file.pathExtension == "png", name.hasPrefix("native-") || name.hasPrefix("web-") else { continue }
    var record: [String: Any] = ["path": String(file.path.dropFirst(root.path.count + 1))]
    guard let source = CGImageSourceCreateWithURL(file as CFURL, nil),
          let image = CGImageSourceCreateImageAtIndex(source, 0, nil) else {
        record["error"] = "Image cannot be decoded"
        results.append(record)
        failures += 1
        continue
    }
    record["width"] = image.width
    record["height"] = image.height
    let width = min(360, image.width)
    let height = max(1, Int(Double(image.height) * Double(width) / Double(image.width)))
    var bytes = [UInt8](repeating: 255, count: width * height * 4)
    let ink: Int = bytes.withUnsafeMutableBytes { buffer in
        guard let context = CGContext(data: buffer.baseAddress, width: width, height: height,
                                      bitsPerComponent: 8, bytesPerRow: width * 4,
                                      space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return 0 }
        context.setFillColor(CGColor(gray: 1, alpha: 1))
        context.fill(CGRect(x: 0, y: 0, width: width, height: height))
        context.draw(image, in: CGRect(x: 0, y: 0, width: width, height: height))
        let pixels = buffer.bindMemory(to: UInt8.self)
        var count = 0
        for offset in stride(from: 0, to: pixels.count, by: 4) {
            if min(pixels[offset], pixels[offset+1], pixels[offset+2]) < 240 { count += 1 }
        }
        return count
    }
    let fraction = Double(ink) / Double(width * height)
    record["inkFraction"] = fraction
    if image.width < 100 || image.height < 100 || fraction < 0.0001 {
        record["error"] = "Blank or invalid viewport"
        failures += 1
    }
    results.append(record)
}
let report: [String: Any] = ["images": results, "failures": failures]
let data = try JSONSerialization.data(withJSONObject: report, options: [.prettyPrinted, .sortedKeys])
try data.write(to: root.appendingPathComponent("pixels.json"))
print("Decoded \(results.count) viewports; \(failures) blank/invalid images")
exit(failures == 0 && results.count >= 240 ? 0 : 1)
