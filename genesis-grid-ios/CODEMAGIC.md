# Build This As An IPA Without A Mac

This project can be built into a signed `.ipa` using Codemagic's macOS runners.

## What I Already Added

- Root [codemagic.yaml](</C:/Users/Carl/OneDrive/Документы/New project/codemagic.yaml>) pointing at `genesis-grid-ios`
- XcodeGen project spec in [project.yml](</C:/Users/Carl/OneDrive/Документы/New project/genesis-grid-ios/project.yml>)
- SwiftUI iPhone app shell and shared C++ simulation bridge

## What You Still Need

1. A Git repository pushed to GitHub, GitLab, Bitbucket, or another repo Codemagic can access.
2. An Apple Developer Program membership.
3. An App Store Connect API key.
4. In Codemagic:
   - add the repository
   - add the App Store Connect API key under Team integrations -> Developer Portal
   - upload or generate the signing certificate and provisioning profile
   - update `YOUR_APP_STORE_CONNECT_KEY_NAME` in `codemagic.yaml` to the exact key name you created in Codemagic

## Bundle ID

This scaffold currently uses:

- `com.carl.genesisgridmobile`

If that bundle identifier is not available in your Apple account, change it in:

- [project.yml](</C:/Users/Carl/OneDrive/Документы/New project/genesis-grid-ios/project.yml>)
- [codemagic.yaml](</C:/Users/Carl/OneDrive/Документы/New project/codemagic.yaml>)

## Build Flow

Once the repo is connected and signing is configured, Codemagic will:

1. start a macOS build machine
2. install `xcodegen`
3. generate `GenesisGridMobile.xcodeproj`
4. apply signing profiles
5. archive and export a signed `.ipa`

The resulting artifact will be available in the Codemagic build artifacts page.
