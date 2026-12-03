import UIKit
// Start screen: logo (same image and colour as the system launch screen, so the hand-over is seamless) + real start-up work, then the project list.
final class SplashViewController: UIViewController {
  static let background = UIColor(red: 0.031, green: 0.059, blue: 0.137, alpha: 1)
  private let status = UILabel()
  override var preferredStatusBarStyle: UIStatusBarStyle { .lightContent }
  override func viewDidLoad() {
    super.viewDidLoad(); view.backgroundColor = SplashViewController.background
    let logo = UIImageView(image: UIImage(named: "Logo")); logo.contentMode = .scaleAspectFit
    let title = UILabel(); title.text = "NEXUS ENGINE"; title.textColor = .white; title.font = .systemFont(ofSize: 24, weight: .heavy); title.textAlignment = .center
    let sub = UILabel(); sub.text = "EDITOR"; sub.textColor = UIColor(red: 0.2, green: 0.7, blue: 1, alpha: 1); sub.font = .systemFont(ofSize: 13, weight: .semibold); sub.textAlignment = .center
    status.text = "Starting…"; status.textColor = UIColor(white: 0.6, alpha: 1); status.font = .monospacedSystemFont(ofSize: 12, weight: .regular); status.textAlignment = .center
    let spin = UIActivityIndicatorView(style: .medium); spin.color = .white; spin.startAnimating()
    let stack = UIStackView(arrangedSubviews: [logo, title, sub, spin, status]); stack.axis = .vertical; stack.spacing = 8; stack.alignment = .center
    stack.setCustomSpacing(18, after: sub); stack.translatesAutoresizingMaskIntoConstraints = false; view.addSubview(stack)
    NSLayoutConstraint.activate([
      stack.centerXAnchor.constraint(equalTo: view.centerXAnchor), stack.centerYAnchor.constraint(equalTo: view.centerYAnchor),
      logo.widthAnchor.constraint(equalToConstant: 200), logo.heightAnchor.constraint(equalToConstant: 200)])
  }
  override func viewDidAppear(_ animated: Bool) {
    super.viewDidAppear(animated)
    status.text = "Preparing projects…"; ProjectStore.prepare()
    let n = ProjectStore.list().count; status.text = n == 0 ? "No projects yet" : "\(n) project\(n == 1 ? "" : "s") found"
    DispatchQueue.main.asyncAfter(deadline: .now() + 1.2) { [weak self] in
      guard let w = self?.view.window else { return }
      UIView.transition(with: w, duration: 0.4, options: .transitionCrossDissolve) { w.rootViewController = ProjectsViewController() }
    }
  }
}
