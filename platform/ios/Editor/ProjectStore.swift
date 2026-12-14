import Foundation
// Projects live in Documents/Projects/<Name>/ (Assets/, Scenes/, project.json). Visible in the Files app (UIFileSharingEnabled).
// project.json keeps the "where I left off" info: lastScene (relative path) and opened (unix time). UNVERIFIED on device: compiled in CI only.
struct ProjectInfo { let name: String; let url: URL; let modified: Date; let scenes: Int }

enum ProjectStore {
  private static let fm = FileManager.default
  static var documents: URL { fm.urls(for: .documentDirectory, in: .userDomainMask)[0] }
  static var root: URL { documents.appendingPathComponent("Projects", isDirectory: true) }

  /// Creates Documents/Projects and adopts the single project of older builds (Documents/NexusProject) as a normal project.
  static func prepare() {
    try? fm.createDirectory(at: root, withIntermediateDirectories: true)
    let legacy = documents.appendingPathComponent("NexusProject", isDirectory: true)
    var isDir: ObjCBool = false
    if fm.fileExists(atPath: legacy.path, isDirectory: &isDir), isDir.boolValue {
      let dest = root.appendingPathComponent("NexusProject", isDirectory: true)
      if !fm.fileExists(atPath: dest.path) { try? fm.moveItem(at: legacy, to: dest) }
    }
  }
  static func sanitize(_ s: String) -> String {
    let bad = CharacterSet(charactersIn: "/\\:*?\"<>|\n\r\t")
    return String(s.components(separatedBy: bad).joined(separator: "_").trimmingCharacters(in: .whitespaces).prefix(60))
  }
  private static func uniqueURL(_ name: String) -> URL {
    var n = sanitize(name); if n.isEmpty { n = "Project" }
    var u = root.appendingPathComponent(n, isDirectory: true); var i = 2
    while fm.fileExists(atPath: u.path) { u = root.appendingPathComponent("\(n) \(i)", isDirectory: true); i += 1 }
    return u
  }
  static func create(_ name: String) throws -> URL {
    let u = uniqueURL(name)
    try fm.createDirectory(at: u.appendingPathComponent("Scenes"), withIntermediateDirectories: true)
    try fm.createDirectory(at: u.appendingPathComponent("Assets"), withIntermediateDirectories: true)
    updateMeta(u, ["created": Date().timeIntervalSince1970, "opened": Date().timeIntervalSince1970])
    return u
  }
  static func rename(_ u: URL, to name: String) throws {
    let dest = uniqueURL(name); try fm.moveItem(at: u, to: dest)
  }
  static func delete(_ u: URL) throws { try fm.removeItem(at: u) }

  private static func metaURL(_ u: URL) -> URL { u.appendingPathComponent("project.json") }
  static func meta(_ u: URL) -> JSONObject {
    guard let d = try? Data(contentsOf: metaURL(u)), let o = try? JSONSerialization.jsonObject(with: d) as? JSONObject else { return [:] }
    return o
  }
  static func updateMeta(_ u: URL, _ kv: JSONObject) {
    var m = meta(u); for (k, v) in kv { m[k] = v }
    if let d = try? JSONSerialization.data(withJSONObject: m, options: [.prettyPrinted]) { try? d.write(to: metaURL(u), options: .atomic) }
  }
  /// True when the project opens in the Madero Express game mode (MaderoGameViewController) instead of the editor.
  /// project.json "kind": "madero" = game, "editor" = always the editor; without a kind, the Madero template (or a project named "Madero Express…") is a game.
  static func isMaderoGame(_ u: URL) -> Bool {
    let m = meta(u); let kind = m["kind"] as? String ?? ""
    if kind == "madero" { return true }
    if kind == "editor" { return false }
    if m["template"] as? String == "madero" { return true }
    return u.lastPathComponent.hasPrefix("Madero Express")
  }
  private static func sceneFiles(_ u: URL) -> [String] {
    ((try? fm.contentsOfDirectory(atPath: u.appendingPathComponent("Scenes").path)) ?? []).filter { $0.hasSuffix(".nxscene") }
  }
  /// The scene to reopen: the one recorded in project.json, else the most recently modified file in Scenes/. nil for an empty project.
  static func sceneToResume(_ u: URL) -> String? {
    if let rel = meta(u)["lastScene"] as? String, fm.fileExists(atPath: u.appendingPathComponent(rel).path) { return rel }
    let files = sceneFiles(u).map { u.appendingPathComponent("Scenes").appendingPathComponent($0) }
    func mod(_ f: URL) -> Date { (try? f.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast }
    guard let newest = files.max(by: { mod($0) < mod($1) }) else { return nil }
    return "Scenes/" + newest.lastPathComponent
  }
  static func list() -> [ProjectInfo] {
    let items = (try? fm.contentsOfDirectory(at: root, includingPropertiesForKeys: [.isDirectoryKey, .contentModificationDateKey])) ?? []
    var out: [ProjectInfo] = []
    for u in items {
      guard (try? u.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true else { continue }
      let opened = (meta(u)["opened"] as? Double).map { Date(timeIntervalSince1970: $0) }
      let mod = opened ?? (try? u.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? Date.distantPast
      out.append(ProjectInfo(name: u.lastPathComponent, url: u, modified: mod, scenes: sceneFiles(u).count))
    }
    return out.sorted { $0.modified > $1.modified }
  }
}
