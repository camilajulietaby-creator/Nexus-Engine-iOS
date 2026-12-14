import UIKit
// Unobtrusive pause menu of the Madero Express game mode: Reanudar, Taller, Colección, calidad gráfica, Editor, Salir. UNVERIFIED: compiled in CI only.

final class MaderoPauseMenu: UIView {
  var onResume: (() -> Void)?, onShop: (() -> Void)?, onCollection: (() -> Void)?, onEditor: (() -> Void)?, onExit: (() -> Void)?
  var onQuality: ((String) -> Void)?
  static let profiles = ["performance", "balanced", "quality"]      // values of the `performance.profile` action
  private let dim = UIView(); private let card = UIView(); private let scroll = UIScrollView(); private let stack = UIStackView()
  private let seg = UISegmentedControl(items: ["Ahorro", "Equilibrado", "Calidad"])

  override init(frame: CGRect) {
    super.init(frame: frame); overrideUserInterfaceStyle = .dark
    dim.backgroundColor = UIColor(white: 0, alpha: 0.5); addSubview(dim)
    card.backgroundColor = UIColor(red: 0.07, green: 0.09, blue: 0.16, alpha: 0.96); card.layer.cornerRadius = 18; card.layer.cornerCurve = .continuous; card.clipsToBounds = true
    addSubview(card); card.addSubview(scroll); scroll.addSubview(stack)
    stack.axis = .vertical; stack.spacing = 10
    let title = UILabel(); title.text = "Pausa"; title.font = UIFont.systemFont(ofSize: 20, weight: .heavy); title.textColor = .white; title.textAlignment = .center
    stack.addArrangedSubview(title)
    stack.addArrangedSubview(button("Reanudar", "play.fill", MX.green) { [weak self] in self?.onResume?() })
    stack.addArrangedSubview(pair(button("Taller", "wrench.and.screwdriver.fill", nil) { [weak self] in self?.onShop?() },
                                  button("Colección", "star.square.fill", nil) { [weak self] in self?.onCollection?() }))
    let q = UILabel(); q.text = "Calidad gráfica"; q.font = UIFont.systemFont(ofSize: 12, weight: .semibold); q.textColor = UIColor(white: 1, alpha: 0.7)
    stack.addArrangedSubview(q); stack.addArrangedSubview(seg); seg.selectedSegmentIndex = 1
    seg.addAction(UIAction { [weak self] _ in
      guard let self = self else { return }
      let i = self.seg.selectedSegmentIndex
      if i >= 0 && i < MaderoPauseMenu.profiles.count { self.onQuality?(MaderoPauseMenu.profiles[i]) }
    }, for: .valueChanged)
    stack.addArrangedSubview(pair(button("Abrir en el editor", "slider.horizontal.3", nil) { [weak self] in self?.onEditor?() },
                                  button("Salir", "rectangle.portrait.and.arrow.right", MX.red) { [weak self] in self?.onExit?() }))
  }
  required init?(coder: NSCoder) { fatalError("not used") }

  /// `profile`: "performance" | "balanced" | "quality"
  func setQuality(_ profile: String) { if let i = MaderoPauseMenu.profiles.firstIndex(of: profile) { seg.selectedSegmentIndex = i } }

  private func button(_ title: String, _ symbol: String, _ color: UIColor?, _ action: @escaping () -> Void) -> UIButton {
    var cfg = UIButton.Configuration.filled(); cfg.title = title; cfg.image = UIImage(systemName: symbol); cfg.imagePadding = 8; cfg.cornerStyle = .large
    cfg.baseBackgroundColor = color ?? UIColor(white: 1, alpha: 0.14); cfg.baseForegroundColor = .white
    let b = UIButton(configuration: cfg); b.heightAnchor.constraint(equalToConstant: 46).isActive = true
    b.titleLabel?.adjustsFontSizeToFitWidth = true; b.titleLabel?.minimumScaleFactor = 0.7
    b.addAction(UIAction { _ in action() }, for: .touchUpInside); return b
  }
  private func pair(_ a: UIView, _ b: UIView) -> UIStackView {
    let h = UIStackView(arrangedSubviews: [a, b]); h.axis = .horizontal; h.distribution = .fillEqually; h.spacing = 10; return h
  }

  override func layoutSubviews() {
    super.layoutSubviews()
    let W = bounds.width, H = bounds.height, g = safeAreaInsets
    dim.frame = bounds
    let cw = min(360, W - g.left - g.right - 32), iw = cw - 32
    let contentH: CGFloat = 262      // title 24 + 3 rows of 46 + caption 16 + segmented 32 + 5 gaps of 10
    let ch = min(contentH + 32, H - g.top - g.bottom - 16)
    card.frame = CGRect(x: (W - cw) / 2, y: g.top + (H - g.top - g.bottom - ch) / 2, width: cw, height: ch)
    scroll.frame = card.bounds; stack.frame = CGRect(x: 16, y: 16, width: iw, height: contentH); scroll.contentSize = CGSize(width: cw, height: contentH + 32)
  }
  override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {   // a tap on the dimmed area resumes
    if let t = touches.first, !card.frame.contains(t.location(in: self)) { onResume?() }
  }
}
