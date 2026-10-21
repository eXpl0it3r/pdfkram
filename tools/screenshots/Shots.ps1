# Takes the screenshots on the website: starts PDFKram with the test documents, drives it into each
# state through UI Automation and captures its window from the screen, over a white backdrop.
# Windows open on the screen for about two minutes, so leave the mouse and keyboard alone.
#
#   pwsh -File tools/screenshots/Shots.ps1                 all shots
#   pwsh -File tools/screenshots/Shots.ps1 -Only home      only some
#
# Needs a Release build and the documents the corpus tests download (ctest --preset msvc-release).
param(
    [string]$Exe    = "$PSScriptRoot\..\..\out\build\msvc\bin\Release\pdfkram.exe",
    [string]$Corpus = "$PSScriptRoot\..\..\out\build\msvc\corpus",
    [string]$Out    = "$PSScriptRoot\..\..\docs\assets\screenshots",
    [string[]]$Only = @())
. "$PSScriptRoot\Uia.ps1"
New-Item -ItemType Directory -Force $Out | Out-Null

# PDFKram asks Windows for %APPDATA% (SHGetKnownFolderPath), so to show the defaults, the user's
# settings move aside for the run and come back afterwards. A copy stays in %TEMP%.
$Settings = Join-Path ([Environment]::GetFolderPath("ApplicationData")) "PDFKram\settings.ini"
$Aside    = "$Settings.shots"
if (Test-Path $Settings) {
    Copy-Item $Settings (Join-Path ([System.IO.Path]::GetTempPath()) "pdfkram-settings.ini.backup") -Force
    Move-Item $Settings $Aside -Force
}
function Restore-Settings {
    Remove-Item $Settings -ErrorAction SilentlyContinue
    if (Test-Path $Aside) { Move-Item $Aside $Settings -Force }
}
trap { Restore-Settings; break }

$Apollo = Join-Path $Corpus "apollo-11-press-kit.pdf"
$S1999  = Join-Path $Corpus "spinoff-1999.pdf"
$S1993  = Join-Path $Corpus "spinoff-1993.pdf"

function Select-Pages($Window, [string]$Stem, [int[]]$Numbers) {
    foreach ($n in $Numbers) {
        $item = Find-Named $Window "$Stem · $n"
        if (-not $item) { throw "No page '$Stem · $n'" }
        $item.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).AddToSelection()
    }
}

# Runs one shot: starts PDFKram with the files, lets it render, does the steps and captures it
# twice, over white as <name>-light.png and over black as <name>-dark.png, for the website's light
# and dark theme. PDFKram itself follows the system's theme.
function Shot([string]$Name, [string[]]$Files, [scriptblock]$Steps, [int]$Width = 1280, [int]$Height = 820, [int]$Settle = 4) {
    if ($Only.Count -gt 0 -and $Only -notcontains $Name) { return }
    $backdrop = Show-Backdrop
    $p = Start-PdfKram $Exe $Files
    $script:CurrentProcess = $p
    try {
        Set-WindowSize $p $Width $Height
        Start-Sleep -Seconds $Settle
        $w = Get-Window $p
        if ($Steps) { & $Steps $w }
        Start-Sleep -Seconds 2
        Save-Shot $p (Join-Path $Out "$Name-light.png")
        Set-BackdropColor $backdrop ([System.Drawing.Color]::Black)
        Save-Shot $p (Join-Path $Out "$Name-dark.png")
        "shot $Name"
    } finally {
        Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
        $backdrop.Close()
        Start-Sleep -Milliseconds 500
        Remove-Item $Settings -ErrorAction SilentlyContinue # what this run wrote, if anything
    }
}

Shot "home" @($S1999) { param($w) Select-Pages $w "spinoff-1999" @(8, 9, 10) }

Shot "window" @($S1999, $Apollo) $null

Shot "page-view" @($S1999) { param($w)
    (Find-Named $w "spinoff-1999 · 9").GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
}

# A menu item, which may be in a popup window of its own
function Invoke-MenuItem($Process, [string]$Name) {
    $root  = [System.Windows.Automation.AutomationElement]::RootElement
    $owner = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $Process.Id)
    for ($i = 0; $i -lt 30; $i++) {
        foreach ($top in $root.FindAll([System.Windows.Automation.TreeScope]::Children, $owner)) {
            $item = Find-Named $top $Name
            if ($item) {
                $pattern = $null
                if ($item.TryGetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern, [ref]$pattern)) { $pattern.Invoke(); return }
            }
        }
        Start-Sleep -Milliseconds 200
    }
    throw "No menu item '$Name'"
}

# The compress dialog, a color scan as it is and as it would be
Shot "compress-dialog" @($S1993) { param($w)
    Select-Pages $w "spinoff-1993" @(12)
    Invoke-Named $w "Compress"
    Start-Sleep -Seconds 5
}

# The Save menu
Shot "save-menu" @($S1999) { param($w) Invoke-Named $w "Save" }

# Split, at the bookmarks of a typeset document
Shot "split-dialog" @($S1999) { param($w)
    Invoke-Named $w "Save"
    Invoke-MenuItem $script:CurrentProcess "Split into separate files…"
}

# The Scans menu
Shot "scans-menu" @($Apollo) { param($w) Invoke-Named $w "Scans" }

# Straighten and crop, done on the press kit
Shot "straightened" @($Apollo) { param($w)
    Invoke-Named $w "Scans"
    Invoke-MenuItem $script:CurrentProcess "Straighten and crop"
    Start-Sleep -Seconds 20
}

Restore-Settings
