<#
.SYNOPSIS
	Builds RSMods.dll (upstream RSMods, External/RSMods) with this repo's Mod folder compiled in as the external mod
	"RocksmithAudioBridge", and writes the build's own mods.manifest.json.

.DESCRIPTION
	Upstream compiles every .cpp under DLL/ExternalMods/<folder>/. This repo is the product (driver, VST host, GUI,
	installer), so only Mod/ goes in: the script links External/RSMods/DLL/ExternalMods/RocksmithAudioBridge to Mod/
	with a directory junction and builds upstream's DLL project.

	External/RSMods is upstream's framework as published. The framework changes this mod still needs from upstream are
	the patches in External/patches: the script applies them before the build and takes them out again afterwards, so the
	checkout stays as upstream has it. A patch upstream has since taken is reported and skipped (delete it then); a patch
	that no longer applies stops the build, which is the sign that upstream changed code the mod depends on.

	The output goes to build/mod/ and is never copied into the game. Upstream's post-build event copies straight
	over the game's xinput1_3.dll, which would replace whatever build the game has, so it is switched off.

.PARAMETER Configuration
	Release (default) or Debug.

.PARAMETER SkipManifest
	Build only; don't dump mods.manifest.json.

.PARAMETER KeepPatches
	Leave the patches applied after the build, for running upstream's framework tests against them.

.PARAMETER PatchOnly
	Apply the patches and stop, without building (CI runs upstream's framework tests against them this way).
#>
param(
	[ValidateSet('Release', 'Debug')]
	[string]$Configuration = 'Release',
	[switch]$SkipManifest,
	[switch]$KeepPatches,
	[switch]$PatchOnly
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$modSource = Join-Path $repoRoot 'Mod'
$upstream = Join-Path $repoRoot 'External\RSMods'
$upstreamDll = Join-Path $upstream 'DLL'
$modLink = Join-Path $upstreamDll 'ExternalMods\RocksmithAudioBridge'
$patchFolder = Join-Path $repoRoot 'External\patches'
$outDir = Join-Path $repoRoot 'build\mod\'
$intDir = Join-Path $repoRoot "build\mod-obj\$Configuration\"

# git apply in the framework checkout; true when it succeeded. git writes refusals to stderr, which PowerShell 5 would
# turn into a terminating error under Stop.
function Test-GitApply([string[]]$arguments) {
	$ErrorActionPreference = 'Continue'
	& git -C $upstream apply @arguments 2>&1 | Out-Null
	return $LASTEXITCODE -eq 0
}

# A patch upstream already has reverses cleanly against the committed framework (the index, which matches HEAD).
function Test-InUpstream($patch) {
	return Test-GitApply @('--cached', '--reverse', '--check', $patch.FullName)
}

# Puts patches back that were taken out, in the order they first went in.
function Restore-Patches($removed) {
	for ($index = $removed.Count - 1; $index -ge 0; $index--) {
		Test-GitApply @($removed[$index].FullName) | Out-Null
	}
}

# A -KeepPatches or -PatchOnly run leaves our patches applied as uncommitted changes. They come out first, last first,
# so each patch below is judged against upstream's own code; a patch upstream already has is never reversed. git apply
# checks several patches each against the files as they are, not one after another, so they come out one at a time. If
# one won't, the checkout holds something else: what came out goes back and the checks below report it.
function Remove-LeftoverPatches($patches) {
	if ($patches.Count -eq 0) { return }

	& git -C $upstream diff --quiet HEAD
	if ($LASTEXITCODE -eq 0) { return }

	$removed = @()
	foreach ($patch in @($patches | Sort-Object Name -Descending)) {
		if (Test-InUpstream $patch) { continue }
		if (-not (Test-GitApply @('--reverse', $patch.FullName))) {
			Restore-Patches $removed
			return
		}
		$removed += $patch
	}
	if ($removed.Count -gt 0) { Write-Host "Took out $($removed.Count) patch(es) an earlier run left in External/RSMods" }
}

# Applies each patch the checkout doesn't have yet, in name order. Returns the ones it applied.
function Add-FrameworkPatches {
	$patches = @(Get-ChildItem $patchFolder -Filter *.patch -ErrorAction SilentlyContinue | Sort-Object Name)
	Remove-LeftoverPatches $patches

	$applied = @()
	foreach ($patch in $patches) {
		if (Test-GitApply @('--check', $patch.FullName)) {
			if (-not (Test-GitApply @($patch.FullName))) {
				Remove-FrameworkPatches $applied
				throw "Applying $($patch.Name) failed after its check passed."
			}
			$applied += $patch
			continue
		}

		if (Test-InUpstream $patch) {
			Write-Host "Already in External/RSMods, skipped: $($patch.Name) (delete it once upstream has it)"
			continue
		}

		Remove-FrameworkPatches $applied
		throw "$($patch.Name) no longer applies to External/RSMods: upstream changed code it touches, or took part of it. Update or delete the patch."
	}
	return $applied
}

# Takes the given patches out again, last first. Fails the build if one won't come out, so a patched checkout is never
# mistaken for upstream's.
function Remove-FrameworkPatches($applied) {
	$stuck = @()
	for ($index = $applied.Count - 1; $index -ge 0; $index--) {
		if (-not (Test-GitApply @('--reverse', $applied[$index].FullName))) { $stuck += $applied[$index].Name }
	}
	if ($stuck.Count -gt 0) { throw "Could not take $($stuck -join ', ') back out of External/RSMods; check it with git status there." }
}

if (-not (Test-Path (Join-Path $upstreamDll 'DLL.vcxproj'))) {
	throw "External/RSMods is missing. Run: git submodule update --init External/RSMods"
}

# Before the mod is linked in, so upstream's framework tests see only the framework.
if ($PatchOnly) {
	$patched = @(Add-FrameworkPatches)
	Write-Host "Left $($patched.Count) patch(es) applied in External/RSMods; the next run takes them out first"
	return
}

if (Test-Path $modLink) {
	$existing = Get-Item $modLink -Force
	if ($existing.LinkType -ne 'Junction' -or ($existing.Target | Select-Object -First 1) -ne $modSource) {
		throw "$modLink exists and is not a junction to $modSource. Remove it by hand; this script never deletes it."
	}
}
else {
	New-Item -ItemType Junction -Path $modLink -Target $modSource | Out-Null
	Write-Host "Linked $modLink -> $modSource"
}

$msbuild = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild not found (vswhere).' }

$appliedPatches = @(Add-FrameworkPatches)
if ($appliedPatches.Count -gt 0) { Write-Host "Applied $($appliedPatches.Count) framework patch(es) from External/patches" }

try {
	& $msbuild (Join-Path $upstreamDll 'DLL.vcxproj') -nologo -m -v:m `
		"-p:Configuration=$Configuration" `
		'-p:Platform=Win32' `
		"-p:SolutionDir=$upstream\" `
		"-p:OutDir=$outDir" `
		"-p:IntDir=$intDir" `
		'-p:PostBuildEventUseInBuild=false'
	if ($LASTEXITCODE -ne 0) { throw "MSBuild failed ($LASTEXITCODE)." }

	$dll = Join-Path $outDir 'xinput1_3.dll'
	$special = (Get-Item $dll).VersionInfo.SpecialBuild
	Write-Host "Built $dll ($special)"

	if (-not $SkipManifest) {
		$manifest = Join-Path $outDir 'mods.manifest.json'
		# BuildAndRun.ps1 -DumpManifest only looks in upstream's own output folders, so call the export directly.
		if (Test-Path $manifest) { Remove-Item $manifest }
		# The framework logs mod registration to stderr while it dumps; under ErrorActionPreference Stop, PowerShell 5
		# turns the first line into a terminating error. The manifest file checked below is the real result.
		& {
			$ErrorActionPreference = 'Continue'
			& "$env:WINDIR\SysWOW64\rundll32.exe" "$dll,DumpManifest" $manifest 2>&1 | Out-Null
		}
		$deadline = (Get-Date).AddSeconds(30)
		while (-not (Test-Path $manifest) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 200 }
		if (-not (Test-Path $manifest)) { throw "DumpManifest wrote nothing to $manifest." }

		# The GUI silently falls back to its built-in manifest when this one doesn't parse.
		$parsed = Get-Content $manifest -Raw | ConvertFrom-Json
		Write-Host "Manifest: $manifest ($(@($parsed).Count) settings)"
	}
}
finally {
	if (-not $KeepPatches) { Remove-FrameworkPatches $appliedPatches }
}
