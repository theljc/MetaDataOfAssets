# Copyright 2026 ljc. All rights reserved.

# 运行示例：
# powershell -ExecutionPolicy Bypass -File .\Tests\RunTests.ps1 -EngineRoot "引擎安装路径" -TestFilter "MetaDataOfAssets.Unit"

# [CmdletBinding()] 启用 PowerShell 通用参数和更严格的脚本绑定行为
[CmdletBinding()]
param(
	# 引擎根目录，用于拼接 UnrealEditor-Cmd.exe 的路径
	[string]$EngineRoot = "E:\UE_5.1",

	# 项目 .uproject 路径；为空时自动在项目根目录查找唯一的 uproject
	[string]$ProjectPath = "",

	# Automation Test 名称前缀，默认运行全部 MetaDataOfAssets.Unit 测试
	[string]$TestFilter = "MetaDataOfAssets.Unit",

	# 默认使用 -nullrhi 执行无界面逻辑测试；需要 Slate 控件测试时传入该开关
	[switch]$UseRHI,

	# 编辑器进程最长等待秒数，超时强制结束，防止测试跑完后进程挂起导致无限等待
	[int]$TimeoutSeconds = 300
)

# 任何未处理的 PowerShell 错误都立即终止脚本
$ErrorActionPreference = "Stop"

# $MyInvocation.MyCommand.Path 是当前脚本路径
# Split-Path -Parent 依次从 Tests 目录反推出插件根目录和项目根目录
$TestsDirectory = Split-Path -Parent $MyInvocation.MyCommand.Path
$PluginRoot = Split-Path -Parent $TestsDirectory
$ProjectRoot = Split-Path -Parent (Split-Path -Parent $PluginRoot)

# 未显式传 ProjectPath 时，只允许自动发现一个 .uproject
if ([string]::IsNullOrWhiteSpace($ProjectPath))
{
	$ProjectCandidates = @(
		Get-ChildItem -LiteralPath $ProjectRoot -Filter "*.uproject" -File
	)
	if ($ProjectCandidates.Count -ne 1)
	{
		throw "Expected exactly one .uproject in '$ProjectRoot'. Pass -ProjectPath explicitly."
	}

	$ProjectPath = $ProjectCandidates[0].FullName
}

# Join-Path 用于安全拼接路径: Test-Path -PathType Leaf 用于确认目标是文件
$EditorCommand = Join-Path $EngineRoot "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
if (-not (Test-Path -LiteralPath $EditorCommand -PathType Leaf))
{
	throw "UnrealEditor-Cmd.exe was not found at '$EditorCommand'."
}

if (-not (Test-Path -LiteralPath $ProjectPath -PathType Leaf))
{
	throw "The project file was not found at '$ProjectPath'."
}

# 报告写入插件自己的 Saved 目录
# New-Item -Force 在目录已存在时不会报错，并会补齐缺少的父目录
$ReportDirectory = Join-Path $PluginRoot "Saved\Automation\MetaDataOfAssets"
New-Item -ItemType Directory -Path $ReportDirectory -Force | Out-Null
$ReportFile = Join-Path $ReportDirectory "index.json"

# 记录旧报告时间，稍后要求本次执行必须刷新 index.json，避免把旧结果误认为成功
$PreviousReportWriteTime = [DateTime]::MinValue
if (Test-Path -LiteralPath $ReportFile -PathType Leaf)
{
	$PreviousReportWriteTime = (Get-Item -LiteralPath $ReportFile).LastWriteTimeUtc
}

# 数组中每个元素都会作为 UnrealEditor-Cmd.exe 的一个独立命令行参数
$EditorArguments = @(
	$ProjectPath,
"-ExecCmds=Automation RunTests $TestFilter",
"-TestExit=Automation Test Queue Empty",
	"-unattended",
	"-nop4",
	"-nosplash",
	"-NoSound",
	"-log",
	"-ReportExportPath=$ReportDirectory"
)

# 默认关闭 RHI
if (-not $UseRHI)
{
	$EditorArguments += "-nullrhi"
}

Write-Host "Running automation tests: $TestFilter"
Write-Host "Project: $ProjectPath"
Write-Host "Reports: $ReportDirectory"

# 按 Windows CommandLineToArgvW 规则转义单个参数：含空格或引号时用双引号包裹，
# 并对结尾的反斜杠加倍，确保 "-ExecCmds=..." 作为单个参数传入。
function Quote-ProcessArgument([string]$Argument)
{
	if ($Argument -notmatch '[\s"]') { return $Argument }
	$escaped = $Argument -replace '(\\*)"', '$1$1\"'
	$escaped = $escaped -replace '(\\*)$', '$1$1'
	return '"' + $escaped + '"'
}

$ArgumentString = (@($EditorArguments | ForEach-Object { Quote-ProcessArgument $_ })) -join ' '

Write-Host "Command: $EditorCommand $ArgumentString"

$ProcessInfo = New-Object System.Diagnostics.ProcessStartInfo
$ProcessInfo.FileName = $EditorCommand
$ProcessInfo.Arguments = $ArgumentString
$ProcessInfo.UseShellExecute = $false

$Process = New-Object System.Diagnostics.Process
$Process.StartInfo = $ProcessInfo
$null = $Process.Start()

# ---------------------------------------------------------------------------
# 为什么不用引擎自带的 -TestExit / Automation Quit 退出：
# UE5.1 在完成所有测试并写出报告后，automation 状态机有时不会输出退出短语，
# 也不会执行 Automation Quit，进程因此永久挂起（已知版本缺陷，5.5 已修）。
# 可靠信号是"报告文件被本次运行刷新"——一旦刷新即说明测试已跑完，主动结束进程，
# 结果判定完全交给报告内容，不依赖引擎退出码。
# ---------------------------------------------------------------------------
$PollIntervalMs = 500
$ElapsedMs = 0
$ReportRefreshed = $false

while (-not $Process.HasExited -and $ElapsedMs -lt ($TimeoutSeconds * 1000))
{
	Start-Sleep -Milliseconds $PollIntervalMs
	$ElapsedMs += $PollIntervalMs

	if (Test-Path -LiteralPath $ReportFile -PathType Leaf)
	{
		$CurrentWriteTime = (Get-Item -LiteralPath $ReportFile).LastWriteTimeUtc
		if ($CurrentWriteTime -gt $PreviousReportWriteTime)
		{
			# 报告已刷新；再宽限 1 秒，让引擎完成报告收尾写出
			Start-Sleep -Milliseconds 1000
			$ReportRefreshed = $true
			break
		}
	}
}

if ($Process.HasExited)
{
	# 引擎自行退出（理想情况）：沿用其退出码
	$ExitCode = $Process.ExitCode
}
elseif ($ReportRefreshed)
{
	# 报告已生成但引擎挂起：主动终止进程。测试结果以报告为准，不因强杀判失败。
	Write-Host "Automation report was generated but the editor did not exit on its own; terminating editor process."
	$Process.Kill()
	$Process.WaitForExit()
}
else
{
	# 超时且报告始终未刷新： genuinely stuck，视为失败
	Write-Warning "Editor did not produce a refreshed report within $TimeoutSeconds seconds; killing process tree."
	$Process.Kill()
	$Process.WaitForExit()
	throw "Automation tests timed out after $TimeoutSeconds seconds (no report produced; possible editor hang)."
}

if (-not (Test-Path -LiteralPath $ReportFile -PathType Leaf))
{
	throw "The automation report was not created at '$ReportFile'."
}

# 检查报告时间，确保脚本读取的是本次运行生成的报告
$ReportItem = Get-Item -LiteralPath $ReportFile
if ($ReportItem.LastWriteTimeUtc -le $PreviousReportWriteTime)
{
	throw "The automation report was not refreshed for this run."
}

# Get-Content -Raw 一次读取整个 JSON；ConvertFrom-Json 将 JSON 转成 PowerShell 对象
$Report = Get-Content -LiteralPath $ReportFile -Raw | ConvertFrom-Json
$TotalTests = [int]$Report.succeeded +
	[int]$Report.succeededWithWarnings +
	[int]$Report.failed +
	[int]$Report.notRun

Write-Host "Passed: $($Report.succeeded)"
Write-Host "Passed with warnings: $($Report.succeededWithWarnings)"
Write-Host "Failed: $($Report.failed)"
Write-Host "Not run: $($Report.notRun)"

if ($TotalTests -eq 0)
{
	throw "The test filter '$TestFilter' did not match any automation tests."
}

# 管道符 | 将测试对象依次传给 Where-Object 和 ForEach-Object
# $_ 表示当前管道对象，fullTestPath 是测试的完整 Automation 名称
if ([int]$Report.failed -ne 0 -or [int]$Report.notRun -ne 0)
{
	$FailedTests = @(
		$Report.tests |
			Where-Object { $_.state -eq "Fail" -or $_.state -eq "NotRun" } |
			ForEach-Object { $_.fullTestPath }
	)
	throw "Automation tests failed: $($FailedTests -join ', ')"
}

Write-Host "Automation tests completed successfully."

# exit 0 向调用方明确报告成功
exit 0
