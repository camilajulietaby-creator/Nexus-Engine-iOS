import UIKit
// Madero Express (game mode) shared look + haptics. UNVERIFIED: compiled in CI only.

enum MX {
  static let gold = UIColor(red: 1.0, green: 0.84, blue: 0.04, alpha: 1)
  static let orange = UIColor(red: 1.0, green: 0.62, blue: 0.04, alpha: 1)
  static let green = UIColor(red: 0.20, green: 0.78, blue: 0.35, alpha: 1)
  static let cyan = UIColor(red: 0.39, green: 0.82, blue: 1.0, alpha: 1)
  static let red = UIColor(red: 1.0, green: 0.27, blue: 0.23, alpha: 1)
  static let panel = UIColor(red: 0.04, green: 0.06, blue: 0.12, alpha: 0.62)

  /// Dark rounded translucent card (never intercepts touches).
  static func card() -> UIView {
    let v = UIView(); v.backgroundColor = MX.panel; v.layer.cornerRadius = 12; v.layer.cornerCurve = .continuous; v.isUserInteractionEnabled = false
    return v
  }
  static func label(_ size: CGFloat, _ weight: UIFont.Weight, _ color: UIColor) -> UILabel {
    let l = UILabel(); l.font = UIFont.systemFont(ofSize: size, weight: weight); l.textColor = color; return l
  }
}

enum MaderoHaptics {
  static func impact(_ style: UIImpactFeedbackGenerator.FeedbackStyle) { UIImpactFeedbackGenerator(style: style).impactOccurred() }
  static func notify(_ type: UINotificationFeedbackGenerator.FeedbackType) { UINotificationFeedbackGenerator().notificationOccurred(type) }
  /// Maps the event kinds of `madero.events` to a haptic (pickup, delivery, ...).
  static func handle(_ kind: String) {
    switch kind {
    case "pickup": impact(.medium)
    case "delivered", "shift.end", "purchase", "postcards.complete", "stickers.complete": notify(.success)
    case "accept", "mate", "mate.thermos", "postcard", "sticker": impact(.light)
    case "bump": impact(.heavy)
    case "expired", "cancel", "pickup.late", "stamina.empty", "gull.theft": notify(.warning)
    default: break
    }
  }
}
