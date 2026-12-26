[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Exe,
    [Parameter(Mandatory)][string]$OutputDir,
    [Parameter(Mandatory)][ValidateSet('hardware','warp')][string]$Driver,
    [Parameter(Mandatory)][string]$Config
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Add-Type -AssemblyName System.Drawing

function Assert-Condition($Condition, [string]$Message) {
    if (!$Condition) { throw $Message }
}

function Test-Release([string]$File) {
    $log = Get-Content -Raw -Encoding UTF8 -LiteralPath $File
    if ($log.Contains('debug_layer=on')) {
        Assert-Condition ($log.Contains('D3D11 validation clean live_resources=0')) "Unclean shutdown in $File"
    }
}

function Test-Frames {
    $started = [DateTime]::UtcNow
    & $Exe --cube --driver $Driver --frames 81 --fixed-dt 0.05 --size 960 600 --log frames.log --capture 1 first.png --capture 81 last.png
    Assert-Condition ($LASTEXITCODE -eq 0) 'Fixed run failed'
    $log = Get-Content -Raw -Encoding UTF8 -LiteralPath frames.log
    foreach ($expected in @("build=$Config x64", "driver=$Driver ", 'adapter=', 'depth=D24S8',
            'capture frame=1 seconds=0.000000000', 'capture frame=81 seconds=4.000000000',
            'stop reason=limit frames=81', 'exit code=0')) {
        Assert-Condition ($log.Contains($expected)) "Missing '$expected' in frames.log"
    }
    Test-Release 'frames.log'

    $first = [Drawing.Bitmap]::new((Resolve-Path first.png).Path)
    $last = [Drawing.Bitmap]::new((Resolve-Path last.png).Path)
    try {
        foreach ($frame in @($first, $last)) {
            Assert-Condition ($frame.RawFormat.Guid -eq [Drawing.Imaging.ImageFormat]::Png.Guid) 'Invalid PNG'
            Assert-Condition ($frame.Width -eq 960 -and $frame.Height -eq 600) 'Incorrect capture dimensions'
        }
        # Probe the three visible surfaces and a corner, including the BGRA to PNG channel order.
        $left = $first.GetPixel(390, 300)
        $right = $first.GetPixel(580, 300)
        $top = $first.GetPixel(480, 140)
        Assert-Condition ($left.B -gt $left.R + 75) 'Expected blue left side'
        Assert-Condition ($right.R -gt $right.B + 75) 'Expected orange right side'
        Assert-Condition ($top.G -gt $top.R + 75 -and $top.B -gt $top.R + 75) 'Expected teal top'
        Assert-Condition ($first.GetPixel(4, 4).GetBrightness() -lt 0.2) 'Expected dark background'
        $aCount = $bCount = $changed = $total = 0
        for ($y = 0; $y -lt 600; $y += 5) {
            for ($x = 0; $x -lt 960; $x += 5) {
                $a = $first.GetPixel($x, $y)
                $b = $last.GetPixel($x, $y)
                if ($a.GetBrightness() -gt 0.23) { ++$aCount }
                if ($b.GetBrightness() -gt 0.23) { ++$bCount }
                $delta = [Math]::Abs($a.R - $b.R) + [Math]::Abs($a.G - $b.G) + [Math]::Abs($a.B - $b.B)
                if ($delta -gt 80) { ++$changed }
                ++$total
            }
        }
        $stats = "samples=$total foreground_first=$aCount foreground_last=$bCount changed=$changed"
        Write-Host $stats
        Set-Content -Encoding UTF8 -LiteralPath pixels.log -Value $stats
        foreach ($count in @($aCount, $bCount)) {
            Assert-Condition ($count -gt 0.10 * $total -and $count -lt 0.4 * $total) 'Invalid foreground coverage'
        }
        Assert-Condition ($changed -gt 0.08 * $total) 'Too few pixels changed during rotation'
    } finally {
        $first.Dispose()
        $last.Dispose()
    }

    # Use a different step and a Unicode output directory. Both runs should reach t=4.
    $repeat = ([char]0x5947).ToString() + [char]0x70B9 + ' replay/frame.png'
    & $Exe --cube --driver $Driver --frames 5 --fixed-dt 1 --log repeat.log --capture 5 $repeat
    Assert-Condition ($LASTEXITCODE -eq 0) 'Repeated capture failed'
    foreach ($name in @('first.png', 'last.png', $repeat)) {
        Assert-Condition ((Get-Item -LiteralPath $name).LastWriteTimeUtc -ge $started) "Stale file $name"
    }
    # Different GPU runs can differ by a rounding unit on the antialiased contour.
    $original = [Drawing.Bitmap]::new((Resolve-Path last.png).Path)
    $replayed = [Drawing.Bitmap]::new((Resolve-Path -LiteralPath $repeat).Path)
    try {
        Assert-Condition ($original.Size -eq $replayed.Size) 'Replay dimensions changed'
        $different = $maxError = 0
        for ($y = 0; $y -lt $original.Height; ++$y) {
            for ($x = 0; $x -lt $original.Width; ++$x) {
                $a = $original.GetPixel($x, $y)
                $b = $replayed.GetPixel($x, $y)
                if ($a.ToArgb() -ne $b.ToArgb()) {
                    ++$different
                    foreach ($channel in @('R', 'G', 'B', 'A')) {
                        $maxError = [Math]::Max($maxError, [Math]::Abs($a.$channel - $b.$channel))
                    }
                }
            }
        }
        $stats = "replay_different=$different max_channel_error=$maxError"
        Write-Host $stats
        Add-Content -Encoding UTF8 -LiteralPath pixels.log -Value $stats
        Assert-Condition ($different -le 0.001 * $original.Width * $original.Height -and $maxError -le 2) 'Fixed time mismatch'
    } finally {
        $original.Dispose()
        $replayed.Dispose()
    }

    & $Exe --driver $Driver --frames 1 --log minimum.log --size 64 64 --capture 1 minimum.png
    Assert-Condition ($LASTEXITCODE -eq 0) 'Minimum window size failed'
    $minimum = [Drawing.Bitmap]::new((Resolve-Path minimum.png).Path)
    try {
        Assert-Condition ($minimum.Width -eq 64 -and $minimum.Height -eq 64) 'Minimum size was clamped'
    } finally {
        $minimum.Dispose()
    }
    & $Exe --driver $Driver --frames 1 --log failure.log --capture 1 failure.log/invalid.png
    Assert-Condition ($LASTEXITCODE -eq 1) 'Expected screenshot I/O failure'
    Assert-Condition ((Get-Content failure.log -Raw) -match 'error=Create PNG directory') 'Missing PNG error details'
    Test-Release 'failure.log'
}

Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class SandboxWindow {
    [StructLayout(LayoutKind.Sequential)]
    struct Rect { public int left, top, right, bottom; }
    [DllImport("user32")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr value);
    [DllImport("user32")] public static extern bool IsIconic(IntPtr window);
    [DllImport("user32")] public static extern bool PostMessageW(IntPtr window, uint message, UIntPtr key, IntPtr data);
    [DllImport("user32")] public static extern bool ShowWindowAsync(IntPtr window, int command);
    [DllImport("user32")] static extern bool GetWindowRect(IntPtr window, out Rect bounds);
    [DllImport("user32")] static extern bool GetClientRect(IntPtr window, out Rect bounds);
    [DllImport("user32")] static extern bool SetWindowPos(IntPtr window, IntPtr after,
        int x, int y, int width, int height, uint flags);
    public static bool Resize(IntPtr window, int width, int height) {
        Rect outer, client;
        if (!GetWindowRect(window, out outer) || !GetClientRect(window, out client)) return false;
        return SetWindowPos(window, IntPtr.Zero, 0, 0,
            width + outer.right - outer.left - client.right,
            height + outer.bottom - outer.top - client.bottom, 0x16);
    }
}
'@

function Wait-ForEvent($Process, [string]$Pattern) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($timer.Elapsed.TotalSeconds -lt 10) {
        if ($Process.HasExited) { throw "Exit $($Process.ExitCode) while waiting for $Pattern" }
        $content = Get-Content -LiteralPath lifecycle.log -Raw -Encoding UTF8
        if ($content -and $content -match $Pattern) { return $Matches }
        Start-Sleep -Milliseconds 25
    }
    throw "Timeout waiting for $Pattern"
}

function Send-ViewerKey($Handle, [uint32]$Code) {
    Assert-Condition ([SandboxWindow]::PostMessageW($Handle, 0x100, [UIntPtr]::new($Code), [IntPtr]1)) "Key $Code failed"
}

function Test-Window {
    $previous = [SandboxWindow]::SetThreadDpiAwarenessContext([IntPtr](-4))
    Set-Content -LiteralPath lifecycle.log -Value '' -NoNewline
    $source = Join-Path (Split-Path $Exe) 'assets/orbit.glb'
    Copy-Item -LiteralPath $source -Destination reload.glb
    $start = [Diagnostics.ProcessStartInfo]::new($Exe, "--driver $Driver --log lifecycle.log --size 640 400 --model reload.glb")
    $start.WorkingDirectory = $OutputDir
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $process = [Diagnostics.Process]::Start($start)
    try {
        $null = Wait-ForEvent $process 'presented frame=1 pixels=640x400'
        $process.Refresh()
        $hwnd = $process.MainWindowHandle
        Assert-Condition ($hwnd -ne [IntPtr]::Zero) 'Missing sandbox window'
        Send-ViewerKey $hwnd 32 # Space
        $null = Wait-ForEvent $process 'view key=32 spin=false'
        foreach ($code in 39, 87, 38, 66, 84) { Send-ViewerKey $hwnd $code } # Right, W, Up, B, T
        $null = Wait-ForEvent $process 'view key=84 spin=false .*pitch=0\.087 exposure=-0\.10 bloom=0 tonemap=off'
        Send-ViewerKey $hwnd 82 # R
        $null = Wait-ForEvent $process 'view key=82 spin=true yaw=0\.000 pitch=0\.000 exposure=-0\.35 bloom=0\.24 tonemap=aces'
        Set-Content -LiteralPath reload.glb -Encoding ASCII -Value 'broken'
        Send-ViewerKey $hwnd 116 # F5
        $null = Wait-ForEvent $process 'reload failed, kept previous model: GLB reload.glb: invalid GLB file size'
        Assert-Condition ([SandboxWindow]::Resize($hwnd, 411, 593)) 'Portrait resize failed'
        $null = Wait-ForEvent $process 'presented frame=\d+ pixels=411x593'
        Copy-Item -LiteralPath $source -Destination reload.glb
        Send-ViewerKey $hwnd 116
        $null = Wait-ForEvent $process 'reload succeeded'
        Remove-Item -LiteralPath reload.glb
        Assert-Condition ([SandboxWindow]::ShowWindowAsync($hwnd, 7)) 'Minimize failed'
        $pause = Wait-ForEvent $process 'paused frames=(\d+)'
        Start-Sleep -Milliseconds 350
        Assert-Condition ([SandboxWindow]::IsIconic($hwnd)) 'Window did not minimize'
        Assert-Condition ([SandboxWindow]::ShowWindowAsync($hwnd, 4)) 'Restore failed'
        $resume = Wait-ForEvent $process 'resumed frames=(\d+)\s+presented frame=(\d+) pixels=411x593'
        Assert-Condition ($pause[1] -eq $resume[1]) 'Frames advanced during minimize'
        Assert-Condition ([int]$resume[2] -eq 1 + [int]$resume[1]) 'Unexpected frame after restore'
        Assert-Condition (![SandboxWindow]::IsIconic($hwnd)) 'Window remained minimized'
        Assert-Condition ([SandboxWindow]::Resize($hwnd, 815, 463)) 'Landscape resize failed'
        $null = Wait-ForEvent $process 'presented frame=\d+ pixels=815x463'
        Assert-Condition ($process.CloseMainWindow()) 'WM_CLOSE failed'
        Assert-Condition ($process.WaitForExit(10000)) 'Close timed out'
        Assert-Condition ($process.ExitCode -eq 0) "Unexpected exit $($process.ExitCode)"
        Assert-Condition ((Get-Content lifecycle.log -Raw) -match 'stop reason=close frames=') 'Missing close event'
        Test-Release 'lifecycle.log'
    } finally {
        if (!$process.HasExited) { $process.Kill(); $process.WaitForExit() }
        $process.Dispose()
        $null = [SandboxWindow]::SetThreadDpiAwarenessContext($previous)
    }
}

New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
Set-Location -LiteralPath $OutputDir
Test-Frames
Test-Window
