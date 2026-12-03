import UIKit

/// Boxed button used across the editor: every button is a visible rounded square, it springs when pressed, and `isOn` gives toggles a
/// blue fill + border (animated, with a small "pop") so the active tool / panel / mode reads at a glance.
/// Create it with `BoxButton(type: .system)` and call `style(onDark:)` once.
final class BoxButton: UIButton {
  private var onDark = false
  var haptics = true
  var isOn = false {
    didSet { guard isOn != oldValue else { return }; applyStyle(animated: true); if isOn { pop() } }
  }

  func style(onDark: Bool, corner: CGFloat = 9) {
    self.onDark = onDark
    layer.cornerRadius = corner; layer.cornerCurve = .continuous; layer.borderWidth = 1
    applyStyle(animated: false)
  }

  private func colors() -> (fill: UIColor, border: UIColor, tint: UIColor) {
    if isOn { return (UIColor.systemBlue.withAlphaComponent(0.38), UIColor.systemBlue, onDark ? .white : .systemBlue) }
    if onDark { return (UIColor.white.withAlphaComponent(0.10), UIColor.white.withAlphaComponent(0.20), .white) }
    return (UIColor.label.withAlphaComponent(0.07), UIColor.label.withAlphaComponent(0.16), .label)
  }
  private func applyStyle(animated: Bool) {
    let c = colors(); let border = c.border.resolvedColor(with: traitCollection).cgColor
    if animated {
      let a = CABasicAnimation(keyPath: "borderColor"); a.fromValue = layer.borderColor; a.toValue = border; a.duration = 0.18; layer.add(a, forKey: "border")
      UIView.animate(withDuration: 0.18, delay: 0, options: [.allowUserInteraction, .beginFromCurrentState]) { self.backgroundColor = c.fill; self.tintColor = c.tint }
    } else { backgroundColor = c.fill; tintColor = c.tint }
    layer.borderColor = border
    setTitleColor(c.tint, for: .normal)
  }
  override func traitCollectionDidChange(_ previous: UITraitCollection?) { super.traitCollectionDidChange(previous); applyStyle(animated: false) }

  override var isHighlighted: Bool {
    didSet {
      guard isHighlighted != oldValue else { return }
      UIView.animate(withDuration: 0.22, delay: 0, usingSpringWithDamping: 0.6, initialSpringVelocity: 0, options: [.allowUserInteraction, .beginFromCurrentState]) {
        self.transform = self.isHighlighted ? CGAffineTransform(scaleX: 0.88, y: 0.88) : .identity
        self.alpha = self.isHighlighted ? 0.82 : 1
      }
      if isHighlighted && haptics { UIImpactFeedbackGenerator(style: .light).impactOccurred() }
    }
  }
  private func pop() {
    UIView.animate(withDuration: 0.10, animations: { self.transform = CGAffineTransform(scaleX: 1.14, y: 1.14) }) { _ in
      UIView.animate(withDuration: 0.30, delay: 0, usingSpringWithDamping: 0.5, initialSpringVelocity: 0, options: [.allowUserInteraction]) { self.transform = .identity }
    }
  }
}
