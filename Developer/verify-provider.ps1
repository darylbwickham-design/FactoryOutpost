# Run from the module directory with PowerShell 7. No game or SDK required.
param(
    [string]$Package,
    [string]$ProfileId = 'FoundryLab.Profile.Service',
    [ValidateRange(1,2147483647)][int]$Revision = 1
)
$ErrorActionPreference = 'Stop'
$schema = (Resolve-Path -LiteralPath Developer/outpost-settings.schema.json).Path
$example = Get-Content -LiteralPath Developer/FoundryLab.Profile.Service.json -Raw
$cases = @(
  @('service extension', $example, $true),
  @('bad schema', $example.Replace('"schema": 1','"schema": 2'), $false),
  @('bad operation', $example.Replace('"replace"','"append"'), $false),
  @('invalid input', $example.Replace('"value": 0','"value": 2'), $false),
  @('field injection', $example.Replace('"Input"','"CollisionProfile"'), $false),
  @('negative range', $example.Replace('4200','-1'), $false),
  @('unknown key', $example.Replace('"edits":','"foreign": 1, "edits":'), $false),
  @('bad id', $example.Replace('FoundryLab.Profile.Service','../Other'), $false),
  @('missing class', $example.Replace('"Input"','"OrderAmount"'), $false)
)
foreach ($case in $cases) {
    $valid = Test-Json -Json $case[1] -SchemaFile $schema -ErrorAction SilentlyContinue
    if ($valid -ne $case[2]) { throw "JSON case failed $($case[0])" }
}
Write-Output "Passed $($cases.Count) JSON Schema cases."
$private = 'Source/FactoryOutpost/Private'
$registry = Get-Content -LiteralPath "$private/OutpostProviderRegistry.cpp" -Raw
$world = Get-Content -LiteralPath "$private/OutpostWorldState.cpp" -Raw
$legacy = Get-Content -LiteralPath "$private/OutpostCarrierComponent.cpp" -Raw
if ($registry -match 'Highwater|Overtime') { throw 'Named consumer in the generic registry' }
foreach ($token in 'Asset->RequestActivation','Asset->Campaign!=UOutpostPlan::StartupSelection()','Sources.Contains(Asset)','!Base->Grants.ContainsByPredicate','OutpostRules::Select','Saved.Matches(State)','OnProfileReady.Broadcast(State)') {
    if (!$registry.Contains($token)) { throw "Missing provider invariant $token" }
}
if (!$legacy.Contains('Registry->StageClaim(') -or !$registry.Contains('return Prepare(Plan,Error) && Arm(Pending,State,Error);')) {
    throw 'Combined site bypasses profile resolution'
}
foreach ($token in 'Registry->Bind(*this,ProviderState,Error)','ProviderState.Matches(Registry->State)','ProfileFingerprint!=Registry->State.Fingerprint','ClientReturnToMainMenuWithTextReason') {
    if (!$world.Contains($token)) { throw "Missing world identity check $token" }
}
Write-Output 'Passed source contract checks. These do not execute the game.'

# Inspect a Windows provider ZIP in place. Never extract it or load its DLL.
if (!$Package) { return }
if ($ProfileId.Length -gt 128 -or $ProfileId -cnotmatch '^[a-zA-Z0-9_-]+([.][a-zA-Z0-9_-]+)+$') {
    throw 'Supply a plugin-qualified profile ID.'
}
$owner = $ProfileId.Split('.')[0]
$settings = "$owner/Content/Outpost/Profiles/$ProfileId.json"
$zip = [IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $Package).Path)
try {
    $files = @{}
    foreach ($entry in $zip.Entries) {
        $name = $entry.FullName.Replace('\','/')
        if ($files.ContainsKey($name)) { throw "Duplicate package entry $name" }
        $files[$name] = $entry
    }
    if (!$files["$owner/$owner.uplugin"].Length) { throw "Missing $owner/$owner.uplugin" }
    $paks = @($files.Keys | Where-Object { $_ -like "$owner/Content/Paks/Windows/*.pak" })
    foreach ($pak in $paks) {
        $stem = $pak.Substring(0,$pak.Length-4)
        if (!$files[$pak].Length -or !$files["$stem.utoc"].Length -or !$files.ContainsKey("$stem.ucas")) {
            throw "Incomplete Windows IoStore set for $pak. Include the matching .utoc and .ucas."
        }
    }
    if ($files.ContainsKey($settings)) {
        $entry = $files[$settings]
        if ($entry.Length -lt 1 -or $entry.Length -gt 65536) { throw "Invalid settings size for $settings" }
        $reader = [IO.StreamReader]::new($entry.Open(),[Text.UTF8Encoding]::new($false,$true),$false)
        try { $json = $reader.ReadToEnd().TrimStart([char]0xfeff) } finally { $reader.Dispose() }
        if (!(Test-Json -Json $json -SchemaFile $schema -ErrorAction SilentlyContinue)) {
            throw "Schema mismatch for $settings"
        }
        $identity = ConvertFrom-Json -InputObject $json
        if ($identity.profile -ne $ProfileId -or $identity.revision -ne $Revision) {
            throw "Expected $ProfileId revision $Revision in $settings"
        }
        Write-Output "Verified loose $settings revision $Revision. Check for shadowing files in any mounted paks."
    } elseif ($paks.Count) {
        Write-Warning "IoStore filenames checked only. Verify the mount point and $settings revision $Revision inside the pak before testing."
    } else {
        throw "No $settings or Windows pak to supply it."
    }
} finally { $zip.Dispose() }
