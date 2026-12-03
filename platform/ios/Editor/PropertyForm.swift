import UIKit
// Generic form generated from property descriptors {key,label,type,value,min,max,options} produced by the C++ schema registry
// (inspector components, material parameters and scene settings all use the same descriptor shape).
final class PropertyForm: UIStackView {
  var onChange: ((_ key: String, _ value: Any) -> Void)?
  private var handlers: [UIControl: (Any) -> Void] = [:]
  override init(frame: CGRect) { super.init(frame: frame); axis = .vertical; spacing = 6 }
  required init(coder: NSCoder) { fatalError() }

  func header(_ text: String) { let l = UILabel(); l.text = text; l.font = .boldSystemFont(ofSize: 14); addArrangedSubview(l) }
  func button(_ title: String, _ action: @escaping () -> Void) -> UIButton {
    let b = BoxButton(type: .system); b.style(onDark: false, corner: 10); b.setTitle(title, for: .normal); b.contentHorizontalAlignment = .leading
    b.contentEdgeInsets = UIEdgeInsets(top: 0, left: 12, bottom: 0, right: 12); b.heightAnchor.constraint(greaterThanOrEqualToConstant: 38).isActive = true
    b.isOn = title.hasPrefix("● ")   // "● name" rows are the active item of a list
    b.addAction(UIAction { _ in action() }, for: .touchUpInside); addArrangedSubview(b); return b
  }
  func note(_ text: String, color: UIColor = .secondaryLabel) {
    let l = UILabel(); l.text = text; l.font = .systemFont(ofSize: 12); l.textColor = color; l.numberOfLines = 0; addArrangedSubview(l)
  }
  func clear() { arrangedSubviews.forEach { $0.removeFromSuperview() }; handlers.removeAll() }

  func addProperty(_ p: JSONObject) {
    let key = p.str("key"), type = p.str("type"), label = p.str("label").isEmpty ? key : p.str("label")
    let row = UIStackView(); row.axis = .horizontal; row.spacing = 8
    let l = UILabel(); l.text = label; l.font = .systemFont(ofSize: 13); l.setContentHuggingPriority(.required, for: .horizontal)
    l.widthAnchor.constraint(equalToConstant: 100).isActive = true; row.addArrangedSubview(l)
    let emit: (Any) -> Void = { [weak self] v in self?.onChange?(key, v) }
    switch type {
    case "bool":
      let s = UISwitch(); s.isOn = p.bool("value"); s.addAction(UIAction { _ in emit(s.isOn) }, for: .valueChanged); row.addArrangedSubview(s)
    case "float" where p["max"] != nil:
      let s = UISlider(); s.minimumValue = Float(p.num("min")); s.maximumValue = Float(p.num("max")); s.value = Float(p.num("value"))
      let v = UILabel(); v.font = .monospacedDigitSystemFont(ofSize: 12, weight: .regular); v.text = String(format: "%.3g", s.value); v.widthAnchor.constraint(equalToConstant: 52).isActive = true
      s.addAction(UIAction { _ in v.text = String(format: "%.3g", s.value) }, for: .valueChanged)
      s.addAction(UIAction { _ in emit(Double(s.value)) }, for: [.touchUpInside, .touchUpOutside])   // one undo step per drag (core also groups)
      row.addArrangedSubview(s); row.addArrangedSubview(v)
    case "float", "int":
      let t = field(String(p.num("value")), keyboard: .numbersAndPunctuation) { s in if let d = Double(s) { emit(type == "int" ? Int(d) : d) } }; row.addArrangedSubview(t)
    case "vec3", "color3":
      let vals = (p["value"] as? [NSNumber])?.map { $0.doubleValue } ?? [0, 0, 0]
      var fields: [UITextField] = []
      for i in 0..<3 { fields.append(field(String(format: "%.4g", vals.count > i ? vals[i] : 0), keyboard: .numbersAndPunctuation) { _ in
        emit(fields.map { Double($0.text ?? "") ?? 0 }) }) }
      fields.forEach { row.addArrangedSubview($0) }
    case "enum":
      let b = UIButton(type: .system); b.setTitle(p.str("value"), for: .normal)
      let opts = p["options"] as? [String] ?? []
      b.menu = UIMenu(children: opts.map { o in UIAction(title: o) { _ in b.setTitle(o, for: .normal); emit(o) } }); b.showsMenuAsPrimaryAction = true; row.addArrangedSubview(b)
    default:   // string, path, raw
      let t = field(p["value"] is String ? p.str("value") : toJSON(p["value"] ?? ""), keyboard: .default) { emit($0) }; row.addArrangedSubview(t)
    }
    addArrangedSubview(row)
  }
  private func field(_ text: String, keyboard: UIKeyboardType, commit: @escaping (String) -> Void) -> UITextField {
    let t = UITextField(); t.text = text; t.borderStyle = .roundedRect; t.keyboardType = keyboard; t.font = .systemFont(ofSize: 13)
    t.autocapitalizationType = .none; t.autocorrectionType = .no
    t.addAction(UIAction { _ in commit(t.text ?? "") }, for: .editingDidEnd); t.addAction(UIAction { _ in t.resignFirstResponder() }, for: .editingDidEndOnExit); return t
  }
}
