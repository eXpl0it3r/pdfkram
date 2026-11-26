# Takes the screenshots on the website: starts PDFKram with the test documents, drives it into each
# state through UI Automation and captures its window from the screen, over a white backdrop.
# Windows open on the screen for about two minutes, so leave the mouse and keyboard alone.
#
#   pwsh -File tools/screenshots/Shots.ps1                 all shots
#   pwsh -File tools/screenshots/Shots.ps1 -Only home      only some
#   pwsh -File tools/screenshots/Shots.ps1 -Language de    the German site's, as <name>-de-light.png
#
# Needs a Release build and the documents the corpus tests download (ctest --preset msvc-release).
param(
    [string]$Exe    = "$PSScriptRoot\..\..\out\build\msvc\bin\Release\pdfkram.exe",
    [string]$Corpus = "$PSScriptRoot\..\..\out\build\msvc\corpus",
    [string]$Out    = "$PSScriptRoot\..\..\docs\assets\screenshots",
    [string[]]$Only = @(),
    [ValidateSet("en", "de")][string]$Language = "en")
. "$PSScriptRoot\Uia.ps1"
New-Item -ItemType Directory -Force $Out | Out-Null

# The steps find buttons and menu items by the name they show, which depends on the language. The
# German labels are longer and need a wider window, or Scans moves into the command bar's … menu.
$Suffix       = if ($Language -eq "de") { "-de" } else { "" }
$DefaultWidth = if ($Language -eq "de") { 1400 } else { 1280 }
$Text = if ($Language -eq "de") {
    @{ Compress = "Komprimieren"; Save = "Speichern"; Scans = "Scans"
       Split = "In einzelne Dateien aufteilen…"; Straighten = "Gerade richten und zuschneiden" }
} else {
    @{ Compress = "Compress"; Save = "Save"; Scans = "Scans"
       Split = "Split into separate files…"; Straighten = "Straighten and crop" }
}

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

# Captures over white as <name>-light.png and over black as <name>-dark.png, one per site theme
function Shot([string]$Name, [string[]]$Files, [scriptblock]$Steps, [int]$Width = $DefaultWidth, [int]$Height = 820, [int]$Settle = 4) {
    if ($Only.Count -gt 0 -and $Only -notcontains $Name) { return }
    New-Item -ItemType Directory -Force (Split-Path $Settings) | Out-Null
    Set-Content $Settings "language=$Language" # everything else at its default
    $backdrop = Show-Backdrop
    # The pointer goes to the screen's right edge, away from the window, or a page under it shows hovered
    $screen = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    [System.Windows.Forms.Cursor]::Position = New-Object System.Drawing.Point(($screen.Right - 1), ($screen.Top + $screen.Height / 2))
    $p = Start-PdfKram $Exe $Files
    $script:CurrentProcess = $p
    try {
        Set-WindowSize $p $Width $Height
        Start-Sleep -Seconds $Settle
        $w = Get-Window $p
        if ($Steps) { & $Steps $w }
        Start-Sleep -Seconds 2
        Save-Shot $p $backdrop (Join-Path $Out "$Name$Suffix-light.png")
        Set-BackdropColor $backdrop ([System.Drawing.Color]::Black)
        Save-Shot $p $backdrop (Join-Path $Out "$Name$Suffix-dark.png")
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

Shot "compress-dialog" @($S1993) { param($w)
    Select-Pages $w "spinoff-1993" @(12)
    Invoke-Named $w $Text.Compress
    Start-Sleep -Seconds 5
}

Shot "save-menu" @($S1999) { param($w) Invoke-Named $w $Text.Save }

Shot "split-dialog" @($S1999) { param($w)
    Invoke-Named $w $Text.Save
    Invoke-MenuItem $script:CurrentProcess $Text.Split
}

Shot "scans-menu" @($Apollo) { param($w) Invoke-Named $w $Text.Scans }

Shot "straightened" @($Apollo) { param($w)
    Invoke-Named $w $Text.Scans
    Invoke-MenuItem $script:CurrentProcess $Text.Straighten
    Start-Sleep -Seconds 20
}

Restore-Settings
