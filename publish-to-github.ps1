param(
    [Parameter(Mandatory = $true)]
    [string]$RemoteUrl,

    [string]$Branch = "main"
)

$ErrorActionPreference = "Stop"

function Require-Tool {
    param([string]$Name)

    if (-not (Get-Command $Name -ErrorAction SilentlyContinue)) {
        throw "Required tool '$Name' was not found in PATH."
    }
}

Require-Tool git

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Push-Location $root

try {
    if (-not (Test-Path ".git")) {
        git init
    }

    $currentRemote = git remote
    if ($LASTEXITCODE -ne 0) {
        throw "Failed to inspect git remotes."
    }

    if ($currentRemote -match "^origin$") {
        git remote set-url origin $RemoteUrl
    } else {
        git remote add origin $RemoteUrl
    }

    $userName = git config user.name
    if (-not $userName) {
        git config user.name "Genesis Grid Builder"
    }

    $userEmail = git config user.email
    if (-not $userEmail) {
        git config user.email "genesis-grid-builder@local.invalid"
    }

    git add .
    git commit -m "Initial iPhone IPA bundle" 2>$null
    if ($LASTEXITCODE -ne 0) {
        Write-Host "No new commit created. Continuing in case the files were already committed."
    }

    git branch -M $Branch
    git push -u origin $Branch
}
finally {
    Pop-Location
}
