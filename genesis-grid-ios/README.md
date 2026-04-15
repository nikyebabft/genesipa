# GenesisGridMobile

This is a separate iPhone-only project for Genesis Grid.

It keeps the simulation engine in C++ and replaces the desktop shell with a compact SwiftUI mobile interface:

- touch painting on the world
- play and pause controls
- quick scenario switching
- mobile-friendly species picker
- live stats without the desktop side panels

## Important Limitation

An actual `.ipa` export still has to happen on macOS with Xcode. This folder gives you the separate iOS project source so that final archive/export step is straightforward on a Mac.

## Project Layout

- `project.yml`: XcodeGen spec for the iOS app
- `GenesisGridMobile/`: SwiftUI app shell
- `Shared/`: Objective-C++ bridge plus copied simulation engine files

## Build On A Mac

1. Install Xcode 15 or newer.
2. Install XcodeGen:

   ```bash
   brew install xcodegen
   ```

3. Generate the Xcode project:

   ```bash
   cd genesis-grid-ios
   xcodegen generate
   ```

4. Open the generated project:

   ```bash
   open GenesisGridMobile.xcodeproj
   ```

5. In Xcode:
   - choose your Apple Development team
   - update the bundle identifier if needed
   - run on an iPhone simulator or real device
6. To create the `.ipa`:
   - Product -> Archive
   - Distribute App
   - choose your export method

## Current Scope

This mobile project is intentionally slimmer than the desktop build. It reuses the simulation logic, but it does not yet carry over every desktop editor panel, file-management screen, or tutorial flow.
