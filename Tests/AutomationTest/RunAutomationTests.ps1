<#
.SYNOPSIS
    运行 MetaDataOfAssets 插件的 Unreal Automation Tests

.DESCRIPTION
    脚本位于 <插件>\Tests\AutomationTest
    项目路径和插件路径从脚本当前位置向上推导
    引擎路径由 .uproject 的 EngineAssociation、注册表或环境变量定位
    每次运行的测试报告写入 <插件>\Saved\Automation\MetaDataOfAssets\Runs
#>

[CmdletBinding()]
param(
	 # 可选：手动指定 UE 引擎根目录；不传时自动从注册表和环境变量查找
    [string]$EngineRoot = "",

    # 可选：手动指定 .uproject；不传时从插件目录向上推导项目根目录
    [string]$ProjectPath = "",

    # Automation Test 名称前缀，默认运行全部 MetaDataOfAssets.Unit 测试
    [string]$TestFilter = "MetaDataOfAssets.Unit",

	# 编辑器进程最长等待秒数，超时强制结束，防止测试跑完后进程挂起导致无限等待
	[int]$TimeoutSeconds = 120
)

# 任何未处理错误都立即终止
$ErrorActionPreference = "Stop"


function Find-PluginDirectory {
    <#
    .SYNOPSIS
        从脚本目录向上查找包含唯一 .uplugin 文件的插件根目录

    .PARAMETER StartDirectory
        开始向上查找的目录，通常是 AutomationTest 目录
    #>

    param(
        [string]$StartDirectory
    )

    # 从脚本目录开始逐级向上检查，兼容多层 Tests 子目录
    $currentDirectory = [System.IO.Path]::GetFullPath($StartDirectory)
    while ($true) {
        # 当前目录中存在唯一 .uplugin 文件时即认为是插件根目录
        $pluginFiles = @(
            Get-ChildItem `
                -LiteralPath $currentDirectory `
                -Filter "*.uplugin" `
                -File `
                -ErrorAction SilentlyContinue
        )
        if ($pluginFiles.Count -eq 1) {
            return $currentDirectory
        }

        # 到达磁盘根目录仍未找到时停止
        $parentDirectory = Split-Path -Parent $currentDirectory
        if ([string]::IsNullOrWhiteSpace($parentDirectory)) {
            break
        }
        $currentDirectory = $parentDirectory
    }

    # 无法定位插件根目录时终止，避免报告写入错误位置
    throw "无法从 $StartDirectory 向上找到唯一的 .uplugin 文件"
}


function Find-ProjectRoot {
    <#
    .SYNOPSIS
        从插件目录向上查找包含唯一 .uproject 的项目根目录

    .PARAMETER StartDirectory
        开始向上查找的目录，通常是插件根目录
    #>

    param(
        [string]$StartDirectory
    )

    # 从插件目录开始逐级向上查找项目文件
    $currentDirectory = [System.IO.Path]::GetFullPath($StartDirectory)
    while ($true) {
        # 当前目录中存在唯一 .uproject 文件时即认为是项目根目录
        $projectFiles = @(
            Get-ChildItem `
                -LiteralPath $currentDirectory `
                -Filter "*.uproject" `
                -File `
                -ErrorAction SilentlyContinue
        )
        if ($projectFiles.Count -eq 1) {
            return $currentDirectory
        }

        # 到达磁盘根目录仍未找到时停止
        $parentDirectory = Split-Path -Parent $currentDirectory
        if ([string]::IsNullOrWhiteSpace($parentDirectory)) {
            break
        }
        $currentDirectory = $parentDirectory
    }

    # 未找到项目时返回空字符串，由后续参数解析给出明确错误
    return ""
}


function Resolve-ProjectPath {
    <#
    .SYNOPSIS
        确定当前插件所属的 Unreal 项目 .uproject 文件

    .PARAMETER RequestedPath
        调用者通过 -ProjectPath 显式传入的项目文件

    .PARAMETER DetectedRoot
        从插件目录向上推导得到的项目根目录
    #>

    param(
        [string]$RequestedPath,
        [string]$DetectedRoot
    )

    # 显式传入项目路径时，只需要验证文件存在
    if (-not [string]::IsNullOrWhiteSpace($RequestedPath)) {
        # 转为绝对路径，避免相对路径受当前终端目录影响
        $resolved = [System.IO.Path]::GetFullPath($RequestedPath)
        if (-not (Test-Path -LiteralPath $resolved -PathType Leaf)) {
            throw "项目文件不存在: $resolved"
        }
        return $resolved
    }

    # 未找到项目根目录时给出明确错误，避免使用空路径
    if ([string]::IsNullOrWhiteSpace($DetectedRoot)) {
        throw "无法从插件目录向上找到项目，请传入 -ProjectPath"
    }

    # 在推导出的项目根目录中查找 .uproject
    $candidates = @(
        Get-ChildItem `
            -LiteralPath $DetectedRoot `
            -Filter "*.uproject" `
            -File `
            -ErrorAction Stop
    )

    # 只有唯一一个 .uproject 时才能可靠确定项目
    if ($candidates.Count -ne 1) {
        throw (
            "无法从 $DetectedRoot 确定唯一项目，共找到 " +
            "$($candidates.Count) 个 .uproject。请传入 -ProjectPath。"
        )
    }

    # 返回找到的唯一项目文件完整路径
    return $candidates[0].FullName
}


function Resolve-EngineRoot {
    <#
    .SYNOPSIS
        根据 .uproject 的 EngineAssociation 自动查找 UE 引擎根目录

    .PARAMETER RequestedRoot
        调用者通过 -EngineRoot 显式传入的引擎目录

    .PARAMETER Association
        项目 .uproject 中的 EngineAssociation，例如 5.5 或源码构建 GUID
    #>

    param(
        [string]$RequestedRoot,
        [string]$Association
    )

    # 收集所有可能的引擎根目录候选值，逐个验证
    $candidates = @()

    # 第一优先级：调用者显式传入的 -EngineRoot
    if (-not [string]::IsNullOrWhiteSpace($RequestedRoot)) {
        $candidates += $RequestedRoot
    }

    # 第二优先级：通用 UE_ROOT 环境变量
    if (-not [string]::IsNullOrWhiteSpace($env:UE_ROOT)) {
        $candidates += $env:UE_ROOT
    }

    # 为当前版本构造类似 UE_5_5_ROOT 的专用环境变量名
    $versionEnvName = (
        "UE_" +
        ($Association -replace "[^A-Za-z0-9_]", "_") +
        "_ROOT"
    )
    $versionRoot = [Environment]::GetEnvironmentVariable(
        $versionEnvName
    )
    if (-not [string]::IsNullOrWhiteSpace($versionRoot)) {
        $candidates += $versionRoot
    }

    # 第三优先级：当前用户 UE Builds 注册表，支持自定义源码引擎
    $buildRegistry = "HKCU:\Software\Epic Games\Unreal Engine\Builds"
    if (Test-Path -LiteralPath $buildRegistry) {
        # 读取注册表中的全部版本名到路径映射
        $builds = Get-ItemProperty -LiteralPath $buildRegistry

        # 只有存在与 EngineAssociation 同名的属性时才采用
        if ($builds.PSObject.Properties.Name -contains $Association) {
            $candidates += [string]$builds.$Association
        }
    }

    # 第四优先级：Epic Launcher 安装引擎可能写入的注册表位置
    $installedRegistryPaths = @(
        "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association",
        "HKLM:\SOFTWARE\WOW6432Node\EpicGames\Unreal Engine\$Association",
        "HKCU:\Software\Epic Games\Unreal Engine\$Association"
    )
    foreach ($registryPath in $installedRegistryPaths) {
        # 跳过当前机器上不存在的注册表节点
        if (-not (Test-Path -LiteralPath $registryPath)) {
            continue
        }

        # 读取该节点的安装信息
        $value = Get-ItemProperty -LiteralPath $registryPath

        # InstalledDirectory 是部分安装器写入的引擎根目录
        if ($value.PSObject.Properties.Name -contains "InstalledDirectory") {
            $candidates += [string]$value.InstalledDirectory
        }

        # Location 是其他安装器可能使用的字段
        if ($value.PSObject.Properties.Name -contains "Location") {
            $candidates += [string]$value.Location
        }
    }

    # 第五优先级：如果 UnrealEditor-Cmd.exe 已在 PATH 中则反推引擎根目录
    $pathCommand = Get-Command "UnrealEditor-Cmd.exe" -ErrorAction SilentlyContinue
    if ($pathCommand) {
        # PATH 中通常是 <Engine>\Engine\Binaries\Win64\UnrealEditor-Cmd.exe
        # 因此连续向上四级得到 <Engine>
        $candidates += (
            Split-Path -Parent (
                Split-Path -Parent (
                    Split-Path -Parent (
                        Split-Path -Parent $pathCommand.Source
                    )
                )
            )
        )
    }

    # 逐个验证候选目录下是否存在 UnrealEditor-Cmd.exe
    foreach ($candidate in $candidates) {
        # 跳过空候选值，避免 GetFullPath 报错
        if ([string]::IsNullOrWhiteSpace($candidate)) {
            continue
        }

        # 规范化为绝对路径后拼出命令行编辑器路径
        $resolved = [System.IO.Path]::GetFullPath($candidate)
        $editorCmd = Join-Path $resolved "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"

        # 找到有效安装时立即返回
        if (Test-Path -LiteralPath $editorCmd -PathType Leaf) {
            return $resolved
        }
    }

    # 所有来源都无法定位引擎时给出可执行的修复建议
    throw (
        "无法自动找到 UE $Association。请设置 UE_ROOT / " +
        "$versionEnvName，或传入 -EngineRoot <引擎目录>。"
    )
}


# AutomationTest 目录就是当前脚本所在目录
$automationTestDirectory = $PSScriptRoot

# 从 AutomationTest 向上查找插件根目录
$pluginRoot = Find-PluginDirectory -StartDirectory $automationTestDirectory

# 未显式传入项目路径时，从插件目录向上查找项目根目录
$detectedProjectRoot = ""
if ([string]::IsNullOrWhiteSpace($ProjectPath)) {
    $detectedProjectRoot = Find-ProjectRoot -StartDirectory $pluginRoot
}

# 解析并验证 .uproject 路径
$ProjectPath = Resolve-ProjectPath `
    -RequestedPath $ProjectPath `
    -DetectedRoot $detectedProjectRoot

# 编辑器运行时不允许启动测试命令，避免资产锁和多个编辑器进程冲突
if (Get-Process -Name "UnrealEditor" -ErrorAction SilentlyContinue) {
    throw "请先关闭 Unreal Editor，再运行自动化测试。"
}

# 读取项目使用的引擎版本号
$projectData = Get-Content -LiteralPath $ProjectPath -Raw | ConvertFrom-Json
$association = [string]$projectData.EngineAssociation
if ([string]::IsNullOrWhiteSpace($association)) {
    throw "项目文件缺少 EngineAssociation: $ProjectPath"
}

# 根据 EngineAssociation 定位对应版本的引擎目录
$resolvedEngineRoot = Resolve-EngineRoot `
    -RequestedRoot $EngineRoot `
    -Association $association

# 拼接并验证 UnrealEditor-Cmd.exe 路径
$editorCommand = Join-Path `
    $resolvedEngineRoot `
    "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
if (-not (Test-Path -LiteralPath $editorCommand -PathType Leaf)) {
    throw "UnrealEditor-Cmd.exe 不存在: $editorCommand"
}

# 每次运行使用独立报告目录，避免把上一轮报告误判为本次结果
$runId = "{0}_{1}" -f (Get-Date -Format "yyyyMMdd_HHmmss_fff"), $PID
$reportRootDirectory = Join-Path $pluginRoot "Saved\Automation\MetaDataOfAssets\Runs"
$reportDirectory = Join-Path $reportRootDirectory $runId
New-Item -ItemType Directory -Path $reportDirectory -Force | Out-Null
$reportFile = Join-Path $reportDirectory "index.json"

# 组装 UnrealEditor-Cmd 测试参数
# 不传 -TestExit，避免不同版本在报告写出前结束进程或完成后无法退出
$editorArguments = @(
    $ProjectPath,
    "-ExecCmds=Automation RunTests $TestFilter",
    "-unattended",
    "-nop4",
    "-nosplash",
    "-NoSound",
    "-log",
    "-ReportExportPath=$reportDirectory"
)

# 无界面运行自动化测试时固定关闭 RHI
$editorArguments += "-nullrhi"

# 输出本次执行上下文，便于确认项目和报告位置
Write-Host "Engine : $resolvedEngineRoot"
Write-Host "Project: $ProjectPath"
Write-Host "Plugin : $pluginRoot"
Write-Host "Filter : $TestFilter"
Write-Host "Reports: $reportDirectory"

# 按 Windows CommandLineToArgvW 规则转义单个参数：含空格或引号时用双引号包裹，
# 并对结尾的反斜杠加倍，确保 "-ExecCmds=..." 作为单个参数传入。
function Quote-ProcessArgument([string]$Argument)
{
	if ($Argument -notmatch '[\s"]') { return $Argument }
	$escaped = $Argument -replace '(\\*)"', '$1$1\"'
	$escaped = $escaped -replace '(\\*)$', '$1$1'
	return '"' + $escaped + '"'
}

function Read-AutomationReport {
    <#
    .SYNOPSIS
        尝试读取已经完整写入的本次自动化测试报告

    .DESCRIPTION
        JSON 文件尚未生成或仍在写入时返回 $null
        只有 JSON 可以解析且包含结果统计字段时才返回报告对象
    #>

    param(
        [string]$Path
    )

    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        return $null
    }

    try {
        $content = Get-Content -LiteralPath $Path -Raw -ErrorAction Stop
        if ([string]::IsNullOrWhiteSpace($content)) {
            return $null
        }

        $candidate = $content | ConvertFrom-Json -ErrorAction Stop
        foreach ($propertyName in @(
            "succeeded",
            "succeededWithWarnings",
            "failed",
            "notRun"
        )) {
            if ($null -eq $candidate.PSObject.Properties[$propertyName]) {
                return $null
            }
        }

        return $candidate
    }
    catch {
        # 报告可能正在写入，解析失败时留到下一次轮询继续检查
        return $null
    }
}

function Stop-EditorProcessTree {
    <#
    .SYNOPSIS
        结束本次脚本启动的 UnrealEditor-Cmd 及其子进程
    #>

    param(
        [System.Diagnostics.Process]$ProcessToStop
    )

    if ($null -eq $ProcessToStop -or $ProcessToStop.HasExited) {
        return
    }

    $taskKill = Join-Path $env:SystemRoot "System32\taskkill.exe"
    if (Test-Path -LiteralPath $taskKill -PathType Leaf) {
        & $taskKill /PID $ProcessToStop.Id /T /F | Out-Null
        if ($ProcessToStop.WaitForExit(5000)) {
            return
        }
    }

    try {
        if (-not $ProcessToStop.HasExited) {
            $ProcessToStop.Kill()
            $ProcessToStop.WaitForExit()
        }
    }
    catch {
        # 进程可能已在结束过程中消失，清理失败不影响报告判定
    }
}

$ArgumentString = (@($editorArguments | ForEach-Object { Quote-ProcessArgument $_ })) -join ' '

Write-Host "Command: $editorCommand $ArgumentString"

$ProcessInfo = New-Object System.Diagnostics.ProcessStartInfo
$ProcessInfo.FileName = $editorCommand
$ProcessInfo.Arguments = $ArgumentString
$ProcessInfo.UseShellExecute = $false
$ProcessInfo.WorkingDirectory = Split-Path -Parent $ProjectPath

$Process = New-Object System.Diagnostics.Process
$Process.StartInfo = $ProcessInfo
$null = $Process.Start()

$PollIntervalMs = 500
$ReportWaitStopwatch = [System.Diagnostics.Stopwatch]::StartNew()
$PendingReportSignature = ""
$PendingReport = $null
$Report = $null

while ($ReportWaitStopwatch.Elapsed.TotalSeconds -lt $TimeoutSeconds)
{
    $candidateReport = Read-AutomationReport -Path $reportFile

    if ($null -ne $candidateReport)
    {
        $reportItem = Get-Item -LiteralPath $reportFile
        $reportSignature = "{0}:{1}" -f (
            $reportItem.Length
        ), (
            $reportItem.LastWriteTimeUtc.Ticks
        )

        # 连续两次读取到相同且可解析的报告，确认写入已完成
        if (
            $null -ne $PendingReport -and
            $reportSignature -eq $PendingReportSignature
        ) {
            $Report = $candidateReport
            break
        }

        $PendingReportSignature = $reportSignature
        $PendingReport = $candidateReport
    }
    else
    {
        $PendingReportSignature = ""
        $PendingReport = $null
    }

    if ($Process.HasExited)
    {
        # 进程退出后不会再追加写入，最后再读取一次完整报告
        $candidateReport = Read-AutomationReport -Path $reportFile
        if ($null -ne $candidateReport)
        {
            $Report = $candidateReport
        }
        break
    }

    Start-Sleep -Milliseconds $PollIntervalMs
}

if ($null -eq $Report)
{
    $timedOut = (
        $ReportWaitStopwatch.Elapsed.TotalSeconds -ge $TimeoutSeconds
    )
    if (-not $Process.HasExited)
    {
        if ($timedOut)
        {
            Write-Warning (
                "Editor did not produce a complete report within " +
                "$TimeoutSeconds seconds; terminating editor process tree."
            )
        }
        else
        {
            Write-Host (
                "Editor exited without a complete report; " +
                "cleaning up remaining editor process tree."
            )
        }
        Stop-EditorProcessTree -ProcessToStop $Process
    }

    if ($timedOut)
    {
        throw (
            "Automation tests timed out after $TimeoutSeconds seconds " +
            "(report: $reportFile)."
        )
    }

    if ($Process.HasExited)
    {
        throw (
            "Editor exited before producing a complete automation report " +
            "(report: $reportFile)."
        )
    }

    throw "Automation report was not available at '$reportFile'."
}

# 报告已经写出，给引擎一个短暂的自然退出窗口
$NaturalExitStopwatch = [System.Diagnostics.Stopwatch]::StartNew()
while (
    -not $Process.HasExited -and
    $NaturalExitStopwatch.ElapsedMilliseconds -lt 1500
) {
    Start-Sleep -Milliseconds 100
}

if (-not $Process.HasExited)
{
    Write-Host (
        "Automation report was generated but the editor did not exit " +
        "on its own; terminating editor process tree."
    )
    Stop-EditorProcessTree -ProcessToStop $Process
}

# 测试结果只由报告内容判定，不使用引擎退出码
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
	throw (
        "The test filter '$TestFilter' did not match any automation tests. " +
        "Report: $reportFile"
    )
}

# 管道符 | 将测试对象依次传给 Where-Object 和 ForEach-Object
# $_ 表示当前管道对象，fullTestPath 是测试的完整 Automation 名称
if ([int]$Report.failed -ne 0 -or [int]$Report.notRun -ne 0)
{
    $failedTests = @()
    if ($null -ne $Report.tests)
    {
        $failedTests = @(
            $Report.tests |
                Where-Object { $_.state -eq "Fail" -or $_.state -eq "NotRun" } |
                ForEach-Object { $_.fullTestPath }
        )
    }

    $failedDetails = if ($failedTests.Count -gt 0) {
        $failedTests -join ", "
    } else {
        "see report $reportFile"
    }
    throw "Automation tests failed: $failedDetails"
}

Write-Host "Automation tests completed successfully."
Write-Host "Report: $reportFile"

# exit 0 向调用方明确报告成功
exit 0
