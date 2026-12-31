import AppKit

let app = NSApplication.shared
let alert = NSAlert()
alert.messageText = "Fruity Wavetable Bundle"
alert.informativeText = "Download the latest installer for FL Studio 2026 from GitHub?\n\nClose FL Studio first. Made by Soffizlly, independently of Image-Line."
alert.addButton(withTitle: "Download")
alert.addButton(withTitle: "Cancel")
app.setActivationPolicy(.regular)
if #available(macOS 14, *) { app.activate() } else { app.activate(ignoringOtherApps: true) }
if alert.runModal() == .alertFirstButtonReturn {
    let folder = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
    let file = folder.appendingPathComponent("Fruity Wavetable Bundle.pkg")
    do {
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let process = Process()
        process.executableURL = URL(fileURLWithPath: "/bin/bash")
        process.arguments = [Bundle.main.path(forResource: "install_mac", ofType: "sh")!, "--download", file.path]
        let errors = Pipe()
        process.standardError = errors
        try process.run()
        process.waitUntilExit()
        if process.terminationStatus == 0 && NSWorkspace.shared.open(file) {
            exit(0)
        }
        let message = String(decoding: errors.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self)
        alert.messageText = "Could not open the installer"
        alert.informativeText = message.isEmpty ? "Check the connection and try again." : message
    } catch {
        alert.messageText = "Could not open the installer"
        alert.informativeText = error.localizedDescription
    }
    alert.runModal()
}
