# Run from the checkout root. The packager requests the same validated inventory
# without writing anything, even when its --build points to a different folder.
param([switch]$ListOnly)
$ErrorActionPreference = 'Stop'

function Get-PortraitFiles {
    foreach ($key in 'brin','chen','ross','brook','weller','vale','rojas','venn','okoro','kade') {
        $folder = "commanders/$key"
        $catalog = "assets/$folder/clips.txt"
        if (-not (Test-Path -LiteralPath $catalog -PathType Leaf)) {
            if ($key -eq 'vale' -or (Test-Path -LiteralPath "assets/$folder/clips")) {
                throw "Missing portrait catalog $catalog"
            }
            if (-not $ListOnly -and (Test-Path -LiteralPath "build/$folder/clips.txt")) {
                Write-Warning "Keeping local build/$folder; this portrait will not be packaged."
            }
            continue
        }

        $stems = @()
        $number = 0
        # Preserve any byte-order mark so an invalid first stem is not silently accepted.
        $text = [Text.Encoding]::UTF8.GetString([IO.File]::ReadAllBytes($catalog))
        foreach ($line in $text -split '\r?\n') {
            $number++
            $location = "$catalog line $number"
            if ($line -match '[^\x20-\x7e\t]') { throw "$location must contain only ASCII text" }
            if (-not $line.Trim()) { continue }
            $fields = $line.Trim() -split '\s+'
            if ($fields.Count -ne 5) { throw "$location expected stem frames fpsNumerator fpsDenominator event" }
            $stem = $fields[0]
            if ($stem -cnotin 'selection','idle','full') { throw "$location unknown clip '$stem'" }
            if ($stem -in $stems) { throw "$location duplicate clip '$stem'" }
            foreach ($index in 1..3) {
                [uint32]$value = 0
                if ($fields[$index] -notmatch '^[0-9]+$' -or
                    -not [uint32]::TryParse($fields[$index], [ref]$value) -or
                    $value -eq 0 -or ($index -eq 1 -and $value -ge 10000)) {
                    throw "$location invalid frame count or frame rate for '$stem'"
                }
            }
            $stems += $stem
        }
        foreach ($stem in 'selection','idle','full') {
            if ($stem -notin $stems) {
                if ($stem -eq 'full' -and $key -ne 'vale') { continue }
                throw "$catalog missing required clip '$stem'"
            }
            $relative = "$folder/clips/$stem.mp4"
            if (-not (Test-Path -LiteralPath "assets/$relative" -PathType Leaf) -or
                (Get-Item -LiteralPath "assets/$relative").Length -eq 0) {
                throw "Missing or empty portrait clip assets/$relative"
            }
            $relative
        }
        "$folder/clips.txt"
    }
}

try {
    # Validate the whole roster before changing any staged files.
    $files = Get-PortraitFiles
    if ($ListOnly) {
        $files
    } else {
        foreach ($relative in $files) {
            $target = "build/$relative"
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
            [IO.File]::Copy("assets/$relative", $target, $true)
        }
    }
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1
}
