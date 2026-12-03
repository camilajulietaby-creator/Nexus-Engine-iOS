import UIKit
// UNVERIFIED: never compiled (no macOS/Xcode in the development sandbox). Entry point of the NexusEditor app target.
@main
class EditorAppDelegate: UIResponder, UIApplicationDelegate {
  var window: UIWindow?
  func application(_ application: UIApplication, didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]?) -> Bool {
    window = UIWindow(frame: UIScreen.main.bounds)
    window?.rootViewController = EditorViewController()
    window?.makeKeyAndVisible()
    return true
  }
}
