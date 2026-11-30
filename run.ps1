$ErrorActionPreference = 'Stop'
$config = Join-Path $PSScriptRoot '.env'
if (-not (Test-Path -LiteralPath $config)) {
    throw 'Create .env from .env.example and configure both Supabase projects first.'
}
$names = 'SUPABASE_URL', 'SUPABASE_SECRET_KEY', 'IAM_SUPABASE_URL', 'IAM_SUPABASE_PUBLISHABLE_KEY'
foreach ($line in Get-Content -LiteralPath $config) {
    if ($line -match '^([A-Z_]+)=(.+)$' -and $names -contains $Matches[1]) {
        [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2].Trim(), 'Process')
    }
}
# Optional: the look generator needs them (CF_*); without them a look fails with PROVIDER_NOT_CONFIGURED.
$optional = 'CF_ACCOUNT_ID', 'CF_API_TOKEN', 'STORE_CLOSET_IMPORT_KEY', 'CATALOG_IMAGE_ORIGIN', 'STORE_CATALOG_STORAGE_URL'
foreach ($line in Get-Content -LiteralPath $config) {
    if ($line -match '^([A-Z_]+)=(.+)$' -and $optional -contains $Matches[1]) {
        [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2].Trim(), 'Process')
    }
}
$missing = $names | Where-Object { -not [Environment]::GetEnvironmentVariable($_, 'Process') }
if ($missing) { throw "Missing in .env: $($missing -join ', ')" }
$executable = Join-Path $PSScriptRoot 'out\build\x64-debug-vcpkg\digital-closet-service.exe'
if (-not (Test-Path -LiteralPath $executable)) {
    throw 'Build x64 Debug first. See README.md.'
}
& $executable
exit $LASTEXITCODE
