# Bounded, CPU-only cross-process Windows accessibility regression.
# Does not change the OS theme, install tools, or send global keyboard input.
param(
    [Parameter(Mandatory=$true)][string]$Executable,
    [switch]$RequireHighContrast
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
$exe = (Resolve-Path -LiteralPath $Executable).Path
$process = Start-Process -FilePath $exe -ArgumentList '--editor-audit' -PassThru
function Require([bool]$condition,[string]$message) {
    if (!$condition) { throw $message }
}
try {
    for ($i=0; $i -lt 50; $i++) {
        $process.Refresh()
        if ($process.MainWindowHandle -ne 0) { break }
        Start-Sleep -Milliseconds 100
    }
    Require ($process.MainWindowHandle -ne 0) 'Editor audit dialog did not open'
    $root=[System.Windows.Automation.AutomationElement]::FromHandle($process.MainWindowHandle)
    Require ($root.Current.Name -eq 'Black Engine - Scene Editor') 'Unexpected editor title'
    $all=$root.FindAll([System.Windows.Automation.TreeScope]::Descendants,[System.Windows.Automation.Condition]::TrueCondition)
    $focusable=@($all|Where-Object {$_.Current.IsKeyboardFocusable})
    Require ($focusable.Count -eq 26) 'Unexpected count of focusable editor controls'
    $ids=@{}
    foreach ($control in $focusable) {
        Require (![string]::IsNullOrWhiteSpace($control.Current.Name)) 'Missing accessible name'
        $ids[$control.Current.AutomationId]=$control
    }
    Require ($ids.Count -eq 26) 'Duplicate control IDs'
    $status=@($all|Where-Object {$_.Current.AutomationId -eq '225'})
    Require ($status.Count -eq 1) 'Live status control not exposed'
    $status=$status[0]
    Require ($status.Current.ControlType -eq [System.Windows.Automation.ControlType]::Text) 'Wrong status role'
    $edit=$ids['212'].GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern)
    $apply=$ids['220'].GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)
    $toggle=$ids['221'].GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern)
    $list=$ids['210'].GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern)
    Require ($list.Current.IsReadOnly -and ![string]::IsNullOrWhiteSpace($list.Current.Value)) 'Selected scene entity inaccessible'
    $before=$toggle.Current.ToggleState
    $toggle.Toggle()
    Start-Sleep -Milliseconds 200
    Require ($toggle.Current.ToggleState -ne $before) 'Toggle did not change'
    $edit.SetValue('0.75')
    $apply.Invoke()
    Start-Sleep -Milliseconds 300
    Require ($status.Current.Name -match 'Applied') 'Successful edit not exposed as accessible feedback'
    $edit.SetValue('bad value')
    $apply.Invoke()
    Start-Sleep -Milliseconds 300
    Require ($status.Current.Name -match 'finite numeric') 'Invalid edit not exposed as accessible feedback'
    $reload=$ids['227'].GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)
    $reload.Invoke()
    Start-Sleep -Milliseconds 200
    Require ($edit.Current.Value -match '^0\.75') 'Invalid edit changed the underlying scene'
    $log=Join-Path $env:LOCALAPPDATA ("Black Engine\Logs\project_horizon_boot-{0}.log" -f $process.Id)
    $evidence=Get-Content -LiteralPath $log -Raw
    Require ($evidence -match 'EDITOR_ACCESSIBILITY PASS MSAA named/role/focus controls=26') 'MSAA audit failed'
    Require ($evidence -match 'EDITOR_KEYBOARD PASS forward=26 reverse=26') 'Keyboard audit failed'
    if ($RequireHighContrast) {
        Require ($evidence -match 'system_high_contrast=on') 'Windows high contrast is not active'
    }
    Write-Output $evidence
    Write-Output 'EDITOR UIA PASS: 26/26 focusable names, list value, edit/invoke/toggle, valid and invalid feedback, preservation'
} finally {
    if (!$process.HasExited) { [void]$process.CloseMainWindow(); [void]$process.WaitForExit(3000) }
}
