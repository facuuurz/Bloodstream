# A window with constant motion for capture tests.
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$f = New-Object System.Windows.Forms.Form -Property @{ Text = "Bloodstream test motion"; Width = 700; Height = 420; StartPosition = "Manual"; Left = 60; Top = 60; TopMost = $true; BackColor = "Black" }
$b = New-Object System.Windows.Forms.Panel -Property @{ Width = 90; Height = 90; BackColor = "Crimson"; Top = 140 }
$l = New-Object System.Windows.Forms.Label -Property @{ ForeColor = "White"; AutoSize = $true; Font = (New-Object System.Drawing.Font "Consolas", 28); Top = 20; Left = 20 }
$f.Controls.AddRange(@($b, $l)); $n = 0
$t = New-Object System.Windows.Forms.Timer -Property @{ Interval = 15 }
$t.Add_Tick({ $script:n++; $b.Left = ($script:n * 7) % 600; $l.Text = "{0:HH:mm:ss.fff}  {1}" -f (Get-Date), $script:n })
$t.Start(); [System.Windows.Forms.Application]::Run($f)
