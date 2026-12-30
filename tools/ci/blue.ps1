# A plain blue window for the window capture test.
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$f = New-Object System.Windows.Forms.Form -Property @{ Text = "Bloodstream blue"; FormBorderStyle = "None"; Width = 500; Height = 300; StartPosition = "Manual"; Left = 900; Top = 500; BackColor = [System.Drawing.Color]::FromArgb(0, 0, 255) }
[System.Windows.Forms.Application]::Run($f)
