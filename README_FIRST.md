# Genesis Grid iPhone IPA Bundle

This folder is the clean package to upload to GitHub and connect to Codemagic.

## What You Need To Do

1. Create an empty GitHub repository.
2. Run:

   ```powershell
   .\publish-to-github.ps1 -RemoteUrl https://github.com/YOURNAME/YOURREPO.git
   ```

3. In Codemagic:
   - add that repository
   - add your App Store Connect API key
   - replace `YOUR_APP_STORE_CONNECT_KEY_NAME` in `codemagic.yaml`
   - start the `genesis-grid-ios-ipa` workflow

## If The Bundle ID Is Taken

Change `com.carl.genesisgridmobile` in:

- `codemagic.yaml`
- `genesis-grid-ios/project.yml`

## What This Bundle Contains

- `codemagic.yaml`: cloud macOS build for a signed `.ipa`
- `genesis-grid-ios/`: separate iPhone app project
- `publish-to-github.ps1`: one-command repo bootstrap and push
