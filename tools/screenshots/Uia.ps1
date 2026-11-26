# Helpers for driving PDFKram's window through UI Automation and capturing it from the screen.
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, System.Drawing, System.Windows.Forms
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class Native {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr value);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr hWnd, IntPtr after, int x, int y, int cx, int cy, uint flags);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int cmd);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
    public delegate bool EnumProc(IntPtr hWnd, IntPtr lParam);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc proc, IntPtr lParam);
    [DllImport("dwmapi.dll")] public static extern int DwmGetWindowAttribute(IntPtr hWnd, int attr, out RECT value, int size);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
}
"@
[void][Native]::SetProcessDpiAwarenessContext([IntPtr](-4)) # per monitor v2: real pixels

$script:Root = [System.Windows.Automation.AutomationElement]

# Sits behind PDFKram, so its rounded corners and shadow pick up a known color
function Show-Backdrop {
    $form = New-Object System.Windows.Forms.Form
    $form.FormBorderStyle = 'None'
    $form.BackColor       = [System.Drawing.Color]::White
    $form.StartPosition   = 'Manual'
    $form.ShowInTaskbar   = $false
    $form.TopMost         = $true
    $screen = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $form.Bounds = $screen
    $form.Show()
    [System.Windows.Forms.Application]::DoEvents()
    return $form
}

# Repaints the backdrop in another color, and waits for the screen to show it
function Set-BackdropColor($Form, [System.Drawing.Color]$Color) {
    $Form.BackColor = $Color
    $Form.Refresh()
    [System.Windows.Forms.Application]::DoEvents()
    Start-Sleep -Milliseconds 300
}

function Start-PdfKram([string]$Exe, [string[]]$Files) {
    $process = Start-Process -FilePath $Exe -ArgumentList ($Files | ForEach-Object { '"' + $_ + '"' }) -PassThru
    for ($i = 0; $i -lt 100 -and $process.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 100; $process.Refresh() }
    return $process
}

# Sizes the window in DIPs, so the shots come out the same at any display scale
function Set-WindowSize($Process, [int]$Width, [int]$Height) {
    $hwnd  = $Process.MainWindowHandle
    $scale = [Native]::GetDpiForWindow($hwnd) / 96.0
    [void][Native]::ShowWindow($hwnd, 1)
    # Topmost: a script may not bring a window to the front, and the shots grab the screen
    [void][Native]::SetWindowPos($hwnd, [IntPtr](-1), 40, 40, [int]($Width * $scale), [int]($Height * $scale), 0x0040)
    [void][Native]::SetForegroundWindow($hwnd)
}

function Get-Window($Process) {
    return [System.Windows.Automation.AutomationElement]::FromHandle($Process.MainWindowHandle)
}

function Find-Named($Element, [string]$Name) {
    $condition = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty, $Name)
    return $Element.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $condition)
}

function Invoke-Named($Element, [string]$Name) {
    $found = Find-Named $Element $Name
    if (-not $found) { throw "No element named '$Name'" }
    $pattern = $null
    if ($found.TryGetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern, [ref]$pattern)) { $pattern.Invoke(); return }
    if ($found.TryGetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern, [ref]$pattern)) { $pattern.Expand(); return }
    if ($found.TryGetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern, [ref]$pattern)) { $pattern.Toggle(); return }
    if ($found.TryGetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern, [ref]$pattern)) { $pattern.Select(); return }
    throw "'$Name' has no pattern to invoke"
}

function Dump-Tree($Element, [int]$Depth = 0, [int]$MaxDepth = 12) {
    if ($Depth -gt $MaxDepth) { return }
    $walker = [System.Windows.Automation.TreeWalker]::ControlViewWalker
    $child = $walker.GetFirstChild($Element)
    while ($child) {
        $c = $child.Current
        $patterns = ($child.GetSupportedPatterns() | ForEach-Object { $_.ProgrammaticName -replace 'PatternIdentifiers.Pattern','' }) -join ','
        "{0}{1} '{2}' [{3}] {4}" -f ('  ' * $Depth), $c.ControlType.ProgrammaticName.Replace('ControlType.', ''), $c.Name, $patterns, $c.BoundingRectangle
        Dump-Tree $child ($Depth + 1) $MaxDepth
        $child = $walker.GetNextSibling($child)
    }
}

# The window's outline without the invisible resize border, plus any popup of the process that
# sticks out of it
function Get-CaptureRect($Process) {
    $rect = New-Object Native+RECT
    [void][Native]::DwmGetWindowAttribute($Process.MainWindowHandle, 9, [ref]$rect, 16) # DWMWA_EXTENDED_FRAME_BOUNDS
    $bounds = @{ L = $rect.Left; T = $rect.Top; R = $rect.Right; B = $rect.Bottom }
    $id = [uint32]$Process.Id
    $callback = [Native+EnumProc]{ param($hwnd, $l)
        $owner = [uint32]0
        [void][Native]::GetWindowThreadProcessId($hwnd, [ref]$owner)
        if ($owner -eq $id -and [Native]::IsWindowVisible($hwnd) -and $hwnd -ne $Process.MainWindowHandle) {
            $r = New-Object Native+RECT
            if ([Native]::DwmGetWindowAttribute($hwnd, 9, [ref]$r, 16) -ne 0) { [void][Native]::GetWindowRect($hwnd, [ref]$r) }
            if ($r.Right - $r.Left -gt 4 -and $r.Bottom - $r.Top -gt 4) {
                $bounds.L = [Math]::Min($bounds.L, $r.Left); $bounds.T = [Math]::Min($bounds.T, $r.Top)
                $bounds.R = [Math]::Max($bounds.R, $r.Right); $bounds.B = [Math]::Max($bounds.B, $r.Bottom)
            }
        }
        return $true }
    [void][Native]::EnumWindows($callback, [IntPtr]::Zero)
    return $bounds
}

# A terminal set to stay on top can cover the backdrop, so both get raised again and a pixel
# beside the window has to show the backdrop's color
function Save-Shot($Process, $Backdrop, [string]$Path) {
    $flags = 0x0013 # SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE
    [void][Native]::SetWindowPos($Backdrop.Handle, [IntPtr](-1), 0, 0, 0, 0, $flags)
    [void][Native]::SetWindowPos($Process.MainWindowHandle, [IntPtr](-1), 0, 0, 0, 0, $flags)
    [void][Native]::SetForegroundWindow($Process.MainWindowHandle)
    $Backdrop.Refresh()
    [System.Windows.Forms.Application]::DoEvents()
    Start-Sleep -Milliseconds 400
    $b = Get-CaptureRect $Process
    # 30 pixels off the window's corner, past its shadow
    $probe = New-Object System.Drawing.Bitmap 1, 1
    $probeGraphics = [System.Drawing.Graphics]::FromImage($probe)
    $probeGraphics.CopyFromScreen([Math]::Max(0, $b.L - 30), [Math]::Max(0, $b.T - 30), 0, 0, $probe.Size)
    $seen = $probe.GetPixel(0, 0)
    $probeGraphics.Dispose(); $probe.Dispose()
    $want = $Backdrop.BackColor
    if ([Math]::Abs($seen.R - $want.R) + [Math]::Abs($seen.G - $want.G) + [Math]::Abs($seen.B - $want.B) -gt 6) {
        throw "Something covers the backdrop: $seen instead of $want beside the window, no shot taken for $Path"
    }
    $bitmap = New-Object System.Drawing.Bitmap ($b.R - $b.L), ($b.B - $b.T)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $graphics.CopyFromScreen($b.L, $b.T, 0, 0, $bitmap.Size)
    $bitmap.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
    $graphics.Dispose(); $bitmap.Dispose()
}
