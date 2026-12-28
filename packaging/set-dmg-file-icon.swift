// SPDX-License-Identifier: LGPL-3.0-only
import AppKit
import Foundation

guard CommandLine.arguments.count == 3 else {
    fputs("Usage: set-dmg-file-icon.swift DMG ICON.icns\n", stderr)
    exit(2)
}
let file = URL(fileURLWithPath: CommandLine.arguments[1]).standardizedFileURL.path
let icon = URL(fileURLWithPath: CommandLine.arguments[2]).standardizedFileURL.path
guard FileManager.default.fileExists(atPath: file),
      let image = NSImage(contentsOfFile: icon),
      image.isValid,
      NSWorkspace.shared.setIcon(image, forFile: file, options: []) else {
    fputs("Could not attach the Finder icon to the DMG.\n", stderr)
    exit(1)
}
print("Finder DMG file icon attached.")
