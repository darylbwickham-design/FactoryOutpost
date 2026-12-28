# Run from the module directory with PowerShell 7. No game or SDK required.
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
foreach ($token in 'Asset->RequestActivation','Asset->Campaign!=UFactoryWorldPlan::StartupSelection()','Sources.Contains(Asset)','!Base->Grants.ContainsByPredicate','OutpostRules::Select','Saved.Matches(State)','OnProfileReady.Broadcast(State)') {
    if (!$registry.Contains($token)) { throw "Missing provider invariant $token" }
}
if (!$legacy.Contains('Registry->StageClaim(') -or !$registry.Contains('return Prepare(Plan,Error) && Arm(Pending,State,Error);')) {
    throw 'Combined site bypasses profile resolution'
}
foreach ($token in 'Registry->Bind(*this,ProviderState,Error)','ProviderState.Matches(Registry->State)','ProfileFingerprint!=Registry->State.Fingerprint','ClientReturnToMainMenuWithTextReason') {
    if (!$world.Contains($token)) { throw "Missing world identity check $token" }
}
Write-Output 'Passed source contract checks. These do not execute the game.'
