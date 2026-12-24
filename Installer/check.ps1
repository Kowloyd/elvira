# Installs quietly, checks the installed plugin and application, and removes everything again.
param([string]$Setup, [string]$HostCheck, [string]$Pluginval, [string]$Validator)
$ErrorActionPreference = 'Stop'; $name = 'Queen Elmyra Expanded'
$vst3 = "$env:CommonProgramFiles\VST3\$name.vst3"; $app = "$env:ProgramFiles\$name"; $exe = "$app\$name.exe"
function Check($ok, $what) { if ($ok) { Write-Host "  ok    $what" } else { throw "FAIL  $what" } }

$mine = Join-Path ([Environment]::GetFolderPath('MyDocuments')) "$name\Presets\My presets"; New-Item -ItemType Directory -Force $mine | Out-Null; Set-Content "$mine\keep.txt" 'mine'
$p = Start-Process $Setup '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -Wait -PassThru; Check ($p.ExitCode -eq 0) 'installer finished'
Check (Test-Path "$vst3\Contents\x86_64-win\$name.vst3") 'VST3 is in the common folder'; Check (Test-Path $exe) 'application installed'; Check (Test-Path "$app\Uputstvo.pdf") 'manual installed'
& $HostCheck $vst3; Check ($LASTEXITCODE -eq 0) 'installed plugin passes the host check'
& $Validator $vst3 | Tee-Object validator.txt | Select-Object -Last 6; Check ($LASTEXITCODE -eq 0) 'Steinberg VST3 validator'
$v = Start-Process $Pluginval "--strictness-level 10 --timeout-ms 600000 --output-dir pluginval-log --validate `"$vst3`"" -Wait -PassThru -NoNewWindow; Check ($v.ExitCode -eq 0) 'pluginval, strictness 10'
$a = Start-Process $exe -PassThru; Start-Sleep 12; $a.Refresh(); Check (-not $a.HasExited) 'application runs'; $title = $a.MainWindowTitle; Write-Host "        window: $title"; $a.CloseMainWindow() | Out-Null; if (-not $a.WaitForExit(10000)) { $a.Kill(); $a.WaitForExit() }
$p = Start-Process $Setup '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -Wait -PassThru; Check ($p.ExitCode -eq 0) 'installing over itself'
Start-Process "$app\unins000.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -Wait; Start-Sleep 4
Check (-not (Test-Path $vst3)) 'plugin removed'; Check (-not (Test-Path $exe)) 'application removed'; Check (Test-Path "$mine\keep.txt") 'own presets stay'
