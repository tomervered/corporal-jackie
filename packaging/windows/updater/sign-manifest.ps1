# Signs a build for the updater with RSA (SHA-256, PKCS #1 v1.5), written
# base64 next to build.txt and manifest.txt:
#
#   manifest.sig2  over the text "corporal-jackie update v2", then one line
#                  each for build.txt and manifest.txt with the file's
#                  SHA-256. This is what the updater checks since 0.4.3.
#   manifest.sig   over the bytes of build.txt followed by manifest.txt, for
#                  updaters from 0.4.2 and before. That form has no boundary
#                  between the two files; the v2 lines do.
#
#   sign-manifest.ps1 -Folder <dist> -KeyXml <private key, as RSA XML>
#
# CI passes the key from the UPDATE_SIGNING_KEY secret; tests pass a key
# they made. See docs/RELEASE_SIGNING.md.
param(
    [Parameter(Mandatory = $true)][string]$Folder,
    [Parameter(Mandatory = $true)][string]$KeyXml
)
$ErrorActionPreference = 'Stop'
# The bytes manifest.sig2 covers. apply-update.ps1 has the same function:
# keep the two the same (tests/updater/Test-Updater.ps1 checks they agree).
function Get-SignedDataV2([byte[]]$build, [byte[]]$manifest) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $b = ([BitConverter]::ToString($sha.ComputeHash($build)) -replace '-', '').ToLowerInvariant()
        $m = ([BitConverter]::ToString($sha.ComputeHash($manifest)) -replace '-', '').ToLowerInvariant()
    } finally {
        $sha.Dispose()
    }
    # The comma keeps the byte array whole (PowerShell would unroll it).
    return ,([Text.Encoding]::UTF8.GetBytes("corporal-jackie update v2`nbuild.txt $b`nmanifest.txt $m`n"))
}

$build = [IO.File]::ReadAllBytes((Join-Path $Folder 'build.txt'))
$manifest = [IO.File]::ReadAllBytes((Join-Path $Folder 'manifest.txt'))
$rsa = [Security.Cryptography.RSA]::Create()
try {
    $rsa.FromXmlString($KeyXml)
    $sha256 = [Security.Cryptography.HashAlgorithmName]::SHA256
    $pkcs1 = [Security.Cryptography.RSASignaturePadding]::Pkcs1
    $v1 = $rsa.SignData([byte[]]($build + $manifest), $sha256, $pkcs1)
    $v2 = $rsa.SignData([byte[]](Get-SignedDataV2 $build $manifest), $sha256, $pkcs1)
    [IO.File]::WriteAllText((Join-Path $Folder 'manifest.sig'), [Convert]::ToBase64String($v1))
    [IO.File]::WriteAllText((Join-Path $Folder 'manifest.sig2'), [Convert]::ToBase64String($v2))
} finally {
    $rsa.Dispose()
}
