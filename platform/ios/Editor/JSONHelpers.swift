import Foundation
// Tiny helpers to talk JSON with the C++ editor core. The editor core owns all data; Swift only displays it and forwards intent.
typealias JSONObject = [String: Any]
func parseJSON(_ s: String) -> JSONObject { (try? JSONSerialization.jsonObject(with: Data(s.utf8))) as? JSONObject ?? [:] }
func toJSON(_ o: Any) -> String {
  guard JSONSerialization.isValidJSONObject(o), let d = try? JSONSerialization.data(withJSONObject: o) else { return "{}" }
  return String(data: d, encoding: .utf8) ?? "{}"
}
extension Dictionary where Key == String, Value == Any {
  func str(_ k: String) -> String { self[k] as? String ?? "" }
  func num(_ k: String) -> Double { (self[k] as? NSNumber)?.doubleValue ?? 0 }
  func bool(_ k: String) -> Bool { (self[k] as? NSNumber)?.boolValue ?? false }
  func arr(_ k: String) -> [JSONObject] { self[k] as? [JSONObject] ?? [] }
  func obj(_ k: String) -> JSONObject { self[k] as? JSONObject ?? [:] }
}
