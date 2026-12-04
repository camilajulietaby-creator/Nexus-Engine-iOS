import UIKit

/// Live frame-time graph for the Performance / Profiler tabs: last ~120 frames in ms, with 60 fps / 30 fps reference lines.
/// The line is green under the 60 fps budget, orange under 30 fps and red above it.
final class PerfGraph: UIView {
  private let line = CAShapeLayer(), fill = CAShapeLayer(), grid = CAShapeLayer(), gpuLine = CAShapeLayer()
  private let l60 = UILabel(), l30 = UILabel(), lMax = UILabel()
  private var samples: [Double] = [], gpuSamples: [Double] = []
  private let maxY: Double = 50

  override init(frame: CGRect) {
    super.init(frame: frame)
    backgroundColor = UIColor.label.withAlphaComponent(0.05); layer.cornerRadius = 10; clipsToBounds = true
    grid.strokeColor = UIColor.secondaryLabel.withAlphaComponent(0.45).cgColor; grid.lineDashPattern = [4, 3]; grid.fillColor = nil; grid.lineWidth = 1
    fill.strokeColor = nil; line.fillColor = nil; line.lineWidth = 1.6; line.lineJoin = .round
    gpuLine.fillColor = nil; gpuLine.lineWidth = 1.4; gpuLine.strokeColor = UIColor.systemBlue.cgColor; gpuLine.lineJoin = .round
    [fill, line, gpuLine, grid].forEach { layer.addSublayer($0) }
    for (l, t) in [(l60, "16.7 ms · 60 fps"), (l30, "33.3 ms · 30 fps"), (lMax, "")] {
      l.text = t; l.font = .monospacedDigitSystemFont(ofSize: 9, weight: .regular); l.textColor = .secondaryLabel; addSubview(l)
    }
    heightAnchor.constraint(equalToConstant: 110).isActive = true
  }
  required init?(coder: NSCoder) { fatalError() }

  /// `s`: frame time per frame (coloured line); `gpu`: GPU time of the same frames (blue line, 0 = unknown).
  func set(_ s: [Double], gpu: [Double] = []) { samples = s; gpuSamples = gpu; setNeedsLayout(); layoutIfNeeded() }
  private func y(_ ms: Double) -> CGFloat { bounds.height - 4 - CGFloat(min(ms, maxY) / maxY) * (bounds.height - 8) }

  override func layoutSubviews() {
    super.layoutSubviews()
    let w = bounds.width; guard w > 0, bounds.height > 0 else { return }
    let g = UIBezierPath(); for ms in [16.7, 33.3] { g.move(to: CGPoint(x: 0, y: y(ms))); g.addLine(to: CGPoint(x: w, y: y(ms))) }; grid.path = g.cgPath
    l60.frame = CGRect(x: 6, y: y(16.7) - 12, width: 110, height: 11); l30.frame = CGRect(x: 6, y: y(33.3) - 12, width: 110, height: 11)
    lMax.frame = CGRect(x: w - 116, y: 3, width: 110, height: 11); lMax.textAlignment = .right
    guard samples.count > 1 else { line.path = nil; fill.path = nil; lMax.text = "no data yet"; return }
    let step = w / CGFloat(max(1, 119)); let x0 = w - step * CGFloat(samples.count - 1)
    let p = UIBezierPath(); for (i, v) in samples.enumerated() { let pt = CGPoint(x: x0 + step * CGFloat(i), y: y(v)); i == 0 ? p.move(to: pt) : p.addLine(to: pt) }
    let area = UIBezierPath(cgPath: p.cgPath); area.addLine(to: CGPoint(x: w, y: bounds.height)); area.addLine(to: CGPoint(x: x0, y: bounds.height)); area.close()
    let recent = samples.suffix(30); let avg = recent.reduce(0, +) / Double(recent.count)
    let c: UIColor = avg <= 17.5 ? .systemGreen : (avg <= 34 ? .systemOrange : .systemRed)
    line.strokeColor = c.cgColor; fill.fillColor = c.withAlphaComponent(0.18).cgColor; line.path = p.cgPath; fill.path = area.cgPath
    if gpuSamples.contains(where: { $0 > 0 }) {
      let gp = UIBezierPath(); let off = samples.count - gpuSamples.count
      for (i, v) in gpuSamples.enumerated() { let pt = CGPoint(x: x0 + step * CGFloat(i + max(0, off)), y: y(v)); i == 0 ? gp.move(to: pt) : gp.addLine(to: pt) }
      gpuLine.path = gp.cgPath
    } else { gpuLine.path = nil }
    lMax.text = String(format: "now %.1f ms · %.0f fps · blue = GPU", samples.last ?? 0, 1000 / max(0.1, samples.last ?? 1))
  }
}
