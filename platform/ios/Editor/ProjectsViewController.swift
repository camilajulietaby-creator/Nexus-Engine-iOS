import UIKit
// Project menu: one row per project (most recently opened first), "+" / "New project" to create, tap to continue where you left off,
// swipe a row for Rename / Delete. Opening a project presents EditorViewController full screen; closing it returns here.
final class ProjectsViewController: UIViewController, UITableViewDataSource, UITableViewDelegate {
  private let table = UITableView(frame: .zero, style: .plain)
  private let emptyLabel = UILabel()
  private var items: [ProjectInfo] = []
  private let df: DateFormatter = { let d = DateFormatter(); d.dateStyle = .medium; d.timeStyle = .short; return d }()
  override var preferredStatusBarStyle: UIStatusBarStyle { .lightContent }

  override func viewDidLoad() {
    super.viewDidLoad(); view.backgroundColor = SplashViewController.background; overrideUserInterfaceStyle = .dark
    let logo = UIImageView(image: UIImage(named: "Logo")); logo.contentMode = .scaleAspectFit
    logo.widthAnchor.constraint(equalToConstant: 44).isActive = true; logo.heightAnchor.constraint(equalToConstant: 44).isActive = true
    let title = UILabel(); title.text = "Projects"; title.textColor = .white; title.font = .systemFont(ofSize: 28, weight: .bold)
    let plus = UIButton(type: .system); plus.setImage(UIImage(systemName: "plus.circle.fill", withConfiguration: UIImage.SymbolConfiguration(pointSize: 30)), for: .normal)
    plus.accessibilityLabel = "New project"; plus.addAction(UIAction { [weak self] _ in self?.newProject() }, for: .touchUpInside)
    let header = UIStackView(arrangedSubviews: [logo, title, UIView(), plus]); header.axis = .horizontal; header.spacing = 10; header.alignment = .center
    var cfg = UIButton.Configuration.filled(); cfg.title = "New project"; cfg.image = UIImage(systemName: "plus"); cfg.imagePadding = 8; cfg.cornerStyle = .large
    let big = UIButton(configuration: cfg); big.addAction(UIAction { [weak self] _ in self?.newProject() }, for: .touchUpInside)
    table.backgroundColor = .clear; table.dataSource = self; table.delegate = self; table.separatorStyle = .none; table.rowHeight = 72
    table.register(UITableViewCell.self, forCellReuseIdentifier: "p")
    emptyLabel.text = "No projects yet.\nTap + or “New project” to create your first one."; emptyLabel.numberOfLines = 0; emptyLabel.textAlignment = .center
    emptyLabel.textColor = UIColor(white: 0.6, alpha: 1); emptyLabel.font = .systemFont(ofSize: 15)
    for v in [header, big, table, emptyLabel] as [UIView] { v.translatesAutoresizingMaskIntoConstraints = false; view.addSubview(v) }
    let g = view.safeAreaLayoutGuide
    NSLayoutConstraint.activate([
      header.topAnchor.constraint(equalTo: g.topAnchor, constant: 10), header.leadingAnchor.constraint(equalTo: g.leadingAnchor, constant: 20), header.trailingAnchor.constraint(equalTo: g.trailingAnchor, constant: -20),
      big.topAnchor.constraint(equalTo: header.bottomAnchor, constant: 12), big.leadingAnchor.constraint(equalTo: g.leadingAnchor, constant: 20), big.trailingAnchor.constraint(equalTo: g.trailingAnchor, constant: -20),
      table.topAnchor.constraint(equalTo: big.bottomAnchor, constant: 12), table.leadingAnchor.constraint(equalTo: g.leadingAnchor, constant: 12),
      table.trailingAnchor.constraint(equalTo: g.trailingAnchor, constant: -12), table.bottomAnchor.constraint(equalTo: g.bottomAnchor),
      emptyLabel.centerXAnchor.constraint(equalTo: table.centerXAnchor), emptyLabel.centerYAnchor.constraint(equalTo: table.centerYAnchor), emptyLabel.leadingAnchor.constraint(greaterThanOrEqualTo: table.leadingAnchor, constant: 20)])
    reload()
  }
  func reload() { items = ProjectStore.list(); table.reloadData(); emptyLabel.isHidden = !items.isEmpty }

  func tableView(_ t: UITableView, numberOfRowsInSection s: Int) -> Int { items.count }
  func tableView(_ t: UITableView, cellForRowAt ip: IndexPath) -> UITableViewCell {
    let cell = t.dequeueReusableCell(withIdentifier: "p", for: ip); let p = items[ip.row]
    var c = cell.defaultContentConfiguration()
    c.text = p.name; c.textProperties.color = .white; c.textProperties.font = .systemFont(ofSize: 17, weight: .semibold)
    c.secondaryText = "\(df.string(from: p.modified)) · \(p.scenes) scene\(p.scenes == 1 ? "" : "s")"; c.secondaryTextProperties.color = UIColor(white: 0.65, alpha: 1)
    c.image = UIImage(systemName: ProjectStore.isMaderoGame(p.url) ? "gamecontroller.fill" : "cube.transparent.fill"); c.imageProperties.tintColor = UIColor(red: 0.2, green: 0.7, blue: 1, alpha: 1)
    cell.contentConfiguration = c; cell.accessoryType = .disclosureIndicator
    var bg = UIBackgroundConfiguration.listPlainCell(); bg.backgroundColor = UIColor(white: 1, alpha: 0.07); bg.cornerRadius = 12
    bg.backgroundInsets = NSDirectionalEdgeInsets(top: 4, leading: 0, bottom: 4, trailing: 0); cell.backgroundConfiguration = bg
    return cell
  }
  func tableView(_ t: UITableView, didSelectRowAt ip: IndexPath) { t.deselectRow(at: ip, animated: true); open(items[ip.row]) }
  func tableView(_ t: UITableView, trailingSwipeActionsConfigurationForRowAt ip: IndexPath) -> UISwipeActionsConfiguration? {
    let p = items[ip.row]
    let del = UIContextualAction(style: .destructive, title: "Delete") { [weak self] _, _, done in self?.confirmDelete(p); done(true) }
    let ren = UIContextualAction(style: .normal, title: "Rename") { [weak self] _, _, done in self?.rename(p); done(true) }; ren.backgroundColor = .systemBlue
    var acts = [del, ren]
    if ProjectStore.isMaderoGame(p.url) {   // game projects open in game mode; this row action opens the editor instead
      let ed = UIContextualAction(style: .normal, title: "Editor") { [weak self] _, _, done in self?.openEditor(p); done(true) }; ed.backgroundColor = .systemIndigo; acts.append(ed)
    }
    return UISwipeActionsConfiguration(actions: acts)
  }

  private func prompt(_ title: String, _ text: String, ok: String, _ done: @escaping (String) -> Void) {
    let a = UIAlertController(title: title, message: nil, preferredStyle: .alert); a.addTextField { $0.text = text; $0.autocapitalizationType = .words; $0.clearButtonMode = .whileEditing }
    a.addAction(UIAlertAction(title: "Cancel", style: .cancel)); a.addAction(UIAlertAction(title: ok, style: .default) { _ in done(a.textFields?.first?.text ?? "") }); present(a, animated: true)
  }
  private func fail(_ e: Error) { let a = UIAlertController(title: "Projects", message: e.localizedDescription, preferredStyle: .alert); a.addAction(UIAlertAction(title: "OK", style: .default)); present(a, animated: true) }
  private func newProject() {
    let a = UIAlertController(title: "New project", message: nil, preferredStyle: .actionSheet)
    a.addAction(UIAlertAction(title: "Empty project", style: .default) { [weak self] _ in self?.newEmptyProject() })
    a.addAction(UIAlertAction(title: "Ghoul Ward (starter: city + hero)", style: .default) { [weak self] _ in
      do { let u = try ProjectStore.create("Ghoul Ward"); ProjectStore.updateMeta(u, ["template": "ghoulward"]); self?.reload(); self?.open(ProjectInfo(name: u.lastPathComponent, url: u, modified: Date(), scenes: 0)) } catch { self?.fail(error) }
    })
    a.addAction(UIAlertAction(title: "Madero Express (juego: Puerto Madero, Buenos Aires)", style: .default) { [weak self] _ in
      do { let u = try ProjectStore.create("Madero Express"); ProjectStore.updateMeta(u, ["template": "madero", "kind": "madero"]); self?.reload(); self?.open(ProjectInfo(name: u.lastPathComponent, url: u, modified: Date(), scenes: 0)) } catch { self?.fail(error) }
    })
    a.addAction(UIAlertAction(title: "Madero Express (abrir en el editor)", style: .default) { [weak self] _ in
      do { let u = try ProjectStore.create("Madero Express"); ProjectStore.updateMeta(u, ["template": "madero", "kind": "editor"]); self?.reload(); self?.open(ProjectInfo(name: u.lastPathComponent, url: u, modified: Date(), scenes: 0)) } catch { self?.fail(error) }
    })
    a.addAction(UIAlertAction(title: "Cancel", style: .cancel))
    a.popoverPresentationController?.sourceView = view; a.popoverPresentationController?.sourceRect = CGRect(x: view.bounds.midX, y: view.bounds.midY, width: 1, height: 1)
    present(a, animated: true)
  }
  private func newEmptyProject() {
    prompt("New project", "Project \(items.count + 1)", ok: "Create") { [weak self] name in
      do { let u = try ProjectStore.create(name); self?.reload(); self?.open(ProjectInfo(name: u.lastPathComponent, url: u, modified: Date(), scenes: 0)) } catch { self?.fail(error) }
    }
  }
  private func rename(_ p: ProjectInfo) {
    prompt("Rename project", p.name, ok: "Rename") { [weak self] name in
      do { try ProjectStore.rename(p.url, to: name); self?.reload() } catch { self?.fail(error) }
    }
  }
  private func confirmDelete(_ p: ProjectInfo) {
    let a = UIAlertController(title: "Delete “\(p.name)”?", message: "The project folder with its scenes, models and materials will be removed from this iPhone. This cannot be undone.", preferredStyle: .alert)
    a.addAction(UIAlertAction(title: "Cancel", style: .cancel))
    a.addAction(UIAlertAction(title: "Delete", style: .destructive) { [weak self] _ in do { try ProjectStore.delete(p.url); self?.reload() } catch { self?.fail(error) } })
    present(a, animated: true)
  }
  private func open(_ p: ProjectInfo) {
    ProjectStore.updateMeta(p.url, ["opened": Date().timeIntervalSince1970])
    if ProjectStore.isMaderoGame(p.url) { openGame(p) } else { openEditor(p) }
  }
  private func openGame(_ p: ProjectInfo) {
    let vc = MaderoGameViewController(projectURL: p.url); vc.modalPresentationStyle = .fullScreen
    vc.onClose = { [weak self] in self?.reload() }
    vc.onOpenEditor = { [weak self] in self?.openEditor(p) }
    present(vc, animated: true)
  }
  private func openEditor(_ p: ProjectInfo) {
    let vc = EditorViewController(projectURL: p.url); vc.modalPresentationStyle = .fullScreen
    vc.onClose = { [weak self] in self?.reload() }
    present(vc, animated: true)
  }
}
