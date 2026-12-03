# Installed-app check. Run manually after installing the Windows package:
#   packaging/windows/smoke.ps1 -InstallDirectory 'C:\Path\To\Alt-Trans'
# The CI workflow builds and hashes the installer but does not run this, so a
# hung engine cannot stall a release build.
param([Parameter(Mandatory)][string]$InstallDirectory)
$ErrorActionPreference = 'Stop'
[Console]::InputEncoding = [Console]::OutputEncoding = $OutputEncoding = [System.Text.UTF8Encoding]::new($false)
# Don't allow the development Qt or vcpkg installations to mask missing DLLs.
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
$env:QT_PLUGIN_PATH = ''
$env:QML_IMPORT_PATH = ''
$engine = Join-Path $InstallDirectory 'alt-trans-engine.exe'
$models = Join-Path $env:RUNNER_TEMP 'alt-trans-test-models'
for ($attempt = 1; $attempt -le 3; $attempt++) {
    & $engine --download --models $models
    if ($LASTEXITCODE -eq 0) { break }
    if ($attempt -eq 3) { throw 'Model download or verification failed' }
    Start-Sleep -Seconds 3
}

function Invoke-Engine($Kind, [byte[]]$Data, $Target) {
    $request = @{ kind = $Kind; target = $Target; data = [Convert]::ToBase64String($Data) } | ConvertTo-Json -Compress
    $answer = $request | & $engine --worker --models $models | ConvertFrom-Json
    if ($LASTEXITCODE -ne 0 -or $answer.error) { throw "Engine failed: $($answer.error)" }
    return $answer
}

$english = 'The library is closed on Sunday.'
$chinese = -join (0x6211, 0x4eca, 0x5929, 0x8981, 0x53bb, 0x56fe, 0x4e66, 0x9986, 0x3002 | ForEach-Object { [char]$_ })
$library = -join (0x56fe, 0x4e66, 0x9986 | ForEach-Object { [char]$_ })
$answer = Invoke-Engine text ([Text.Encoding]::UTF8.GetBytes($english)) 'zh-Hans'
if ($answer.text -ne $english -or !$answer.translation.Contains($library)) { throw 'English to Chinese smoke test failed' }
$answer = Invoke-Engine text ([Text.Encoding]::UTF8.GetBytes($chinese)) 'en'
if ($answer.text -ne $chinese -or $answer.translation -notmatch 'library') { throw 'Chinese to English smoke test failed' }

Add-Type -AssemblyName System.Drawing.Common
$image = [Drawing.Bitmap]::new(750, 150)
$canvas = [Drawing.Graphics]::FromImage($image)
$font = [Drawing.Font]::new('Segoe UI', 28)
$png = [IO.MemoryStream]::new()
try {
    $canvas.Clear([Drawing.Color]::White)
    $canvas.DrawString($english, $font, [Drawing.Brushes]::Black, 20, 24)
    $image.Save($png, [Drawing.Imaging.ImageFormat]::Png)
    $answer = Invoke-Engine png ($png.ToArray()) 'zh-Hans'
    if ($answer.text -ne $english -or !$answer.translation.Contains($library) -or $answer.blocks.Count -lt 1) {
        throw 'PNG OCR and positioned translation smoke test failed'
    }
} finally {
    $font.Dispose()
    $canvas.Dispose()
    $image.Dispose()
    $png.Dispose()
}
Write-Host 'Installed Windows engine passed OCR, English/Chinese translation, and model installation.'

$app = Start-Process (Join-Path $InstallDirectory 'alt-trans.exe') -PassThru
try {
    Start-Sleep -Seconds 3
    $app.Refresh()
    if ($app.HasExited) { throw "Desktop app did not start (exit code $($app.ExitCode))" }
} finally {
    if (!$app.HasExited) { Stop-Process -Id $app.Id }
}
