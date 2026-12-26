param(
    [string]$Port = "",
    [string]$LogFile = ""
)

$StateNames = @("Finding nodes", "Step back", "Learning", "Clear", "Human", "Elephant", "No signal")
$StateDetected = 4
$StateLarge = 5
$RepeatSeconds = 4.0
$SoundFile = Join-Path $PSScriptRoot "alarm.mp3"

if (-not $Port) {
    $ports = [System.IO.Ports.SerialPort]::GetPortNames()
    if ($ports.Count -ne 1) {
        Write-Host "Found ports: $($ports -join ', '). Run again with the remote's port, for example: run_alert.bat COM9" -ForegroundColor Yellow
        exit 1
    }
    $Port = $ports[0]
}

Add-Type -Namespace Native -Name Sound -MemberDefinition '[DllImport("winmm.dll", CharSet = CharSet.Unicode)] public static extern int mciSendString(string command, System.Text.StringBuilder result, int length, System.IntPtr callback);'

function Send-Sound([string]$Command) {
    $result = New-Object System.Text.StringBuilder 128
    $code = [Native.Sound]::mciSendString($Command, $result, $result.Capacity, [IntPtr]::Zero)
    return @{ Ok = ($code -eq 0); Text = $result.ToString() }
}

$soundReady = (Send-Sound "open `"$SoundFile`" type mpegvideo alias siren").Ok
if (-not $soundReady) { Write-Host "Could not load alarm.mp3, using beeps instead." -ForegroundColor Yellow }

function Start-Siren {
    if (-not $soundReady) {
        [Console]::Beep(1800, 200)
        [Console]::Beep(1200, 200)
    } elseif ((Send-Sound "status siren mode").Text -ne "playing") {
        [void](Send-Sound "play siren from 0")
    }
}

function Stop-Siren {
    if ($soundReady) { [void](Send-Sound "stop siren") }
}

$serial = New-Object System.IO.Ports.SerialPort $Port, 115200, None, 8, One
$serial.ReadTimeout = 1000
$serial.DtrEnable = $false
$serial.RtsEnable = $false

try {
    $serial.Open()
} catch {
    Write-Host "Could not open $Port. Close the Arduino Serial Monitor and check the port in Device Manager." -ForegroundColor Red
    exit 1
}

Write-Host "Connected to $Port. The siren plays only for an elephant." -ForegroundColor Green
$previousState = -1
$sirenOn = $false
$lastStart = [DateTime]::MinValue

try {
    while ($true) {
        try { $line = $serial.ReadLine().Trim() } catch [TimeoutException] { continue }
        if ($LogFile) { Add-Content -Path $LogFile -Value $line }
        if ($line.StartsWith("T,")) { Write-Host $line -ForegroundColor Cyan }
        if (-not $line.StartsWith("S,")) { continue }

        $fields = $line.Split(",")
        $state = 0
        if ($fields.Length -lt 5 -or -not [int]::TryParse($fields[2], [ref]$state)) { continue }
        $silenced = $fields[4] -eq "1"

        if ($state -ne $previousState -and $state -ge 0 -and $state -lt $StateNames.Length) {
            $color = if ($state -eq $StateLarge) { "Red" } elseif ($state -eq $StateDetected) { "Yellow" } else { "Gray" }
            Write-Host ("{0:HH:mm:ss}  {1}" -f [DateTime]::Now, $StateNames[$state]) -ForegroundColor $color
            $previousState = $state
        }

        if ($state -eq $StateLarge -and -not $silenced) {
            if (-not $sirenOn -or ([DateTime]::Now - $lastStart).TotalSeconds -ge $RepeatSeconds) {
                Start-Siren
                $lastStart = [DateTime]::Now
                $sirenOn = $true
            }
        } elseif ($sirenOn) {
            Stop-Siren
            $sirenOn = $false
        }
    }
} finally {
    Stop-Siren
    $serial.Close()
}
