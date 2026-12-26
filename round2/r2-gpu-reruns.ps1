$ErrorActionPreference = 'Continue'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$env:VULKAN_SDK = 'C:\VulkanSDK\1.4.363.1'
$env:PATH = $env:PATH + ';C:\VulkanSDK\1.4.363.1\Bin;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja'
$env:KAGAMI_REQUIRE_GPU = '1'
Set-Location 'E:\kagami'
$rep = 'E:\kagami\reports'
$suites = @(
  @('rhi.gpu.sync',240), @('rhi.gpu.gpuav',240),
  @('render_graph.gpu.sync',240), @('render_graph.gpu.sync.transfer_queue',240),
  @('render_graph.gpu.gpuav',240), @('render_graph.gpu.gpuav.transfer_queue',240),
  @('renderer.gpu.smoke.sync',240), @('renderer.gpu.smoke.gpuav',960),
  @('renderer.gpu.quality.sync',240),
  @('runtime.gpu.smoke.sync',240), @('runtime.gpu.smoke.gpuav',240), @('runtime.gpu.quality.sync',240),
  @('agent_mcp.gpu.smoke.sync',240), @('agent_mcp.gpu.smoke.gpuav',240), @('agent_mcp.gpu.quality.sync',240)
)
$summary = @()
foreach ($s in $suites) {
  $name = $s[0]; $cap = [int]$s[1]
  $short = $name -replace '\.','-'
  $log = Join-Path $rep ("gpu-rerun-$short.log")
  $err = Join-Path $rep ("gpu-rerun-$short.err")
  $pat = '^' + ($name -replace '\.','\.') + '$'
  $args = @('--test-dir','build/msvc-dev','-R',$pat,'-V')
  $p = Start-Process ctest -ArgumentList $args -RedirectStandardOutput $log -RedirectStandardError $err -PassThru -NoNewWindow
  $done = $p.WaitForExit($cap * 1000)
  if (-not $done) {
    Get-CimInstance Win32_Process | Where-Object { $_.Name -match '^kagami_.*tests(\.exe)?$' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
    try { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue } catch {}
    Start-Sleep -Seconds 2
    Add-Content $log "`n[rerun driver] TIMEOUT after $cap s: suite did not finish; test process killed by rerun driver."
    $summary += "$name : RERUN_TIMEOUT_${cap}s"
  } else {
    $summary += "$name : exit=$($p.ExitCode)"
  }
  if (Test-Path $err) { Add-Content $log (Get-Content $err -Raw -ErrorAction SilentlyContinue) }
  Write-Output ("done " + $name)
}
$summary | Set-Content (Join-Path $rep 'r2-gpu-reruns-summary.txt')
Write-Output 'RERUNS_DONE'
