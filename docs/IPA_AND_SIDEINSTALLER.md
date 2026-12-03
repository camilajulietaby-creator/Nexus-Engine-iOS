# Generating NexusEngine.ipa and installing it with SideInstaller

## State (honest)
* The workflow `.github/workflows/ios-ipa.yml` and the scripts `tools/ios/*.sh` are written and syntax-checked on Linux. **They have only been proven if a run on GitHub (macOS runner) is green**; check the Actions tab. Nothing here was compiled with Xcode by the author of this change (no Mac available).
* The IPA is **unsigned** by design. Nothing in the repository or the CI signs it unless you configure your own certificate (optional path below).
* No installation on an iPhone was performed. Whether SideInstaller accepts this exact IPA on your device is **untested**.

## What SideInstaller needs (from its public pages, checked 3 Dec 2026)
Sources: [sideinstaller.net](https://sideinstaller.net/) and a third-party description at [silzee.com](https://silzee.com/sideloading-tools/sideinstaller). The two disagree on small details (version numbers, supported iOS ranges), so **read the official site / its GitHub before installing and do not take a copy from any other domain** (its own page warns about sideinstaller.com).
* It signs apps **on the device with your Apple Account** and offers a **"Custom .ipa"** option: any `.ipa` picked from Files or pasted as a link. Therefore the right input is the **unsigned** `NexusEngine.ipa` from CI. A signed IPA is not required (a signature from another certificate would be replaced when it re-signs).
* iOS support reported: iOS 27+ works on its own; iOS 17.4 to 26.x needs a pairing file created once on a computer; below 17.4 unsupported. NEXUS ENGINE itself targets iOS 16.0+, so the **limit is SideInstaller's, not the app's**.
* It uses a local VPN (LocalDevVPN or similar) during install, according to the third-party page.
* Apple's free-account rules still apply (typically a few apps at a time and a short validity that has to be refreshed; the exact numbers are not stated by the sources, so check Apple's current rules).
* SideInstaller is a setup tool that can also install other sideloading apps. This project uses it **only for the Custom .ipa path** and does not use or recommend SideStore.

## Download the IPA
1. GitHub repository -> **Actions** -> workflow **iOS IPA** -> latest green run -> **Artifacts** -> `NexusEngine-unsigned-ipa` (a zip containing `NexusEngine.ipa` and its `.sha256`). Runs happen on every push to `main`, on manual **Run workflow** (you can set bundle id and version) and on tags `v*`.
2. For a tagged version (`git tag v1.0.1 && git push origin v1.0.1`) the IPA is attached to the **Releases** page (that is the easiest place to download from the iPhone).
3. Optionally verify: `shasum -a 256 NexusEngine.ipa` equals the `.sha256` file.

## Install with SideInstaller
1. Put `NexusEngine.ipa` in the Files app (or copy its Release download link).
2. Open SideInstaller, sign in with your Apple Account, choose **Custom .ipa**, pick the file / paste the link, follow its prompts (certificate selection, VPN).
3. Open NEXUS ENGINE from the home screen. If iOS says the developer is untrusted: Settings -> General -> VPN & Device Management -> trust your Apple ID.
4. **Renewing:** free-account signatures expire; open SideInstaller again and re-install/refresh the same IPA before it expires (its own docs describe the schedule). Download a newer IPA from GitHub to update the app.

## Bundle identifier
Default `com.nexus.engine`. A free Apple ID often cannot use an id someone else took; SideInstaller may rewrite the id itself. To pick your own: **Run workflow** -> `bundle_id`, or locally `NEXUS_BUNDLE_ID=com.yourname.nexus tools/ios/build_unsigned_ipa.sh`.

## Optional: sign in CI with your own certificate
Only for people with a development/ad-hoc certificate and a provisioning profile that contains the iPhone UDID. Repository -> Settings -> Secrets and variables -> Actions:
| Secret | Content |
|---|---|
| `IOS_CERT_P12_BASE64` | `base64 -i cert.p12` |
| `IOS_CERT_PASSWORD` | the .p12 password |
| `IOS_PROVISION_PROFILE_BASE64` | `base64 -i profile.mobileprovision` |
| `IOS_TEAM_ID` | 10-character Team ID |
| `IOS_BUNDLE_ID` | bundle id of the profile |
If any is missing the job `sign-own-cert` is skipped with a notice and only the unsigned IPA exists. Secrets are never stored in the repository, and the script deletes the temporary keychain and key files. Not tested with real credentials.

## Local build (Mac)
`brew install xcodegen && tools/ios/build_unsigned_ipa.sh` -> `build-ipa/NexusEngine.ipa`. The script refuses to run on Linux/Windows and checks that the binary is arm64.
