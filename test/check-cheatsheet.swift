// AI-authored macOS PDF smoke test. Run with `make test-cheatsheet`.
import AppKit
import PDFKit

func check(_ condition: Bool, _ message: String) {
    if !condition {
        FileHandle.standardError.write(Data((message + "\n").utf8))
        exit(1)
    }
}

guard CommandLine.arguments.count == 2,
      let pdf = PDFDocument(url: URL(fileURLWithPath: CommandLine.arguments[1])),
      let firstPage = pdf.page(at: 0)?.attributedString else {
    check(false, "Could not read the generated cheat sheet")
    exit(1)
}

check(pdf.pageCount == 2, "Expected a two-page cheat sheet, got \(pdf.pageCount) pages")
var colors = Set<NSColor>()
firstPage.enumerateAttribute(.foregroundColor, in: NSRange(location: 0, length: firstPage.length)) {
    value, _, _ in
    if let color = (value as? NSColor)?.usingColorSpace(.deviceRGB) {
        colors.insert(color)
    }
}
check(colors.count >= 10, "Expected colored tokens on the language page, found \(colors.count) colors")
print("Printable cheat sheet: two pages, \(colors.count) text colors on the language page")
