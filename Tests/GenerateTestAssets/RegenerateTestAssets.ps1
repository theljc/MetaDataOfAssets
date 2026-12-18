<#
.SYNOPSIS
    重新生成 MetaDataOfAssets 插件的规模测试资产

.DESCRIPTION
    脚本位于 <插件>\Tests\GenerateTestAssets，输出固定写入 <插件>\Content\Tests
    项目路径和插件路径从脚本当前位置向上推导
    引擎路径由 .uproject 的 EngineAssociation、注册表或环境变量定位
#>

[CmdletBinding()]
param(
    # 可选：手动指定 UE 引擎根目录；不传时自动从注册表和环境变量查找
    [string]$EngineRoot = "",

    # 可选：手动指定 .uproject；不传时从 Tests 目录向上推导项目根目录
    [string]$ProjectPath = "",

    # 可选：覆盖 METADATA_TEST_COUNTS，例如 "100,1000,5000"
    [string]$Counts = "",

    # 可选：覆盖 METADATA_TEST_HEAVY，例如 "100,1000"
    [string]$Heavy = "",

    # 可选：覆盖 METADATA_TEST_LARGE_ROWS，例如 "10000,100000"
    [string]$LargeRows = "",

    # 可选：跳过 4K 贴图生成
    [switch]$SkipTexture,

    # 可选：即使 4K 贴图已存在也重新导入
    [switch]$ForceTexture
)

# 任何未处理错误都立即终止，避免带着错误路径继续生成
$ErrorActionPreference = "Stop"


function Find-PluginDirectory {
    <#
    .SYNOPSIS
        从脚本目录向上查找包含唯一 .uplugin 文件的插件根目录

    .PARAMETER StartDirectory
        开始向上查找的目录，通常是脚本所在目录
    #>

    param(
        [string]$StartDirectory
    )

    # 从脚本目录开始逐级向上查找，兼容 Tests 和 Tests/GenerateTestAssets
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

    # 无法定位插件根目录时终止，避免写入错误位置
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


# 当前脚本所在目录，即 <插件>\Tests\GenerateTestAssets
$testsDirectory = $PSScriptRoot

# 向上查找插件根目录，避免脚本位于 Tests 子目录时路径推导错误
$pluginDirectory = Find-PluginDirectory -StartDirectory $testsDirectory

# 未显式传入项目路径时，从插件目录向上查找项目根目录
$detectedProjectRoot = ""
if ([string]::IsNullOrWhiteSpace($ProjectPath)) {
    $detectedProjectRoot = Find-ProjectRoot -StartDirectory $pluginDirectory
}

# 固定输出目录：<插件>\Content\Tests
$targetContentDirectory = Join-Path $pluginDirectory "Content\Tests"

# Seed 模板源目录：<插件>\Tests\GenerateTestAssets\Seed
$sourceSeedDirectory = Join-Path $testsDirectory "Seed"

# Seed 最终输出目录：<插件>\Content\Tests\Seed
$targetSeedDirectory = Join-Path $targetContentDirectory "Seed"


function Resolve-EngineRoot {
    <#
    .SYNOPSIS
        根据 .uproject 的 EngineAssociation 自动查找 UE 引擎根目录

    .PARAMETER RequestedRoot
        调用者通过 -EngineRoot 显式传入的引擎目录

    .PARAMETER Association
        项目 .uproject 中的 EngineAssociation，例如 5.8 或源码构建 GUID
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

    # 为当前版本构造类似 UE_5_8_ROOT 的专用环境变量名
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
        # PATH 中通常是 <Engine>\Engine\Binaries\Win64\UnrealEditor-Cmd.exe，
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

    # 未显式传入时，在推导出的项目根目录中查找 .uproject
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


function Prepare-TestOutput {
    <#
    .SYNOPSIS
        创建 Content\Tests，并在缺少时复制 Seed 模板资产
    #>

    # 输出目录不存在时创建；已存在时直接复用
    New-Item `
        -ItemType Directory `
        -Path $targetContentDirectory `
        -Force | Out-Null

    # Seed 目标目录同样按需创建
    New-Item `
        -ItemType Directory `
        -Path $targetSeedDirectory `
        -Force | Out-Null

    # 只复制脚本生成所需的两个 Seed 文件
    $seedFiles = @(
        "S_TestRow.uasset",
        "DT_TestSeed.uasset"
    )
    foreach ($seedFile in $seedFiles) {
        # 构造模板源路径和目标路径
        $sourceFile = Join-Path $sourceSeedDirectory $seedFile
        $targetFile = Join-Path $targetSeedDirectory $seedFile

        # Seed 模板缺失说明 Tests 目录不完整，应立即中止
        if (-not (Test-Path -LiteralPath $sourceFile -PathType Leaf)) {
            throw "缺少 Seed 模板文件: $sourceFile"
        }

        # 目标已存在时不覆盖，保证已生成结果可以继续增量更新
        if (Test-Path -LiteralPath $targetFile -PathType Leaf) {
            continue
        }

        # 目标不存在时复制，随后由 Unreal 从 Content\Tests 加载
        Copy-Item -LiteralPath $sourceFile -Destination $targetFile
        Write-Host "Seed copied: $seedFile"
    }
}


# 第一步：解析项目文件，脚本位置推导失败时仍可通过参数覆盖
$ProjectPath = Resolve-ProjectPath `
    -RequestedPath $ProjectPath `
    -DetectedRoot $detectedProjectRoot

# 第二步：读取项目使用的引擎版本号
$projectData = Get-Content -LiteralPath $ProjectPath -Raw | ConvertFrom-Json
$association = [string]$projectData.EngineAssociation
if ([string]::IsNullOrWhiteSpace($association)) {
    throw "项目文件缺少 EngineAssociation: $ProjectPath"
}

# 第三步：根据 EngineAssociation 定位对应版本的引擎目录
$resolvedEngineRoot = Resolve-EngineRoot `
    -RequestedRoot $EngineRoot `
    -Association $association

# 第四步：拼接并验证 UnrealEditor-Cmd.exe 路径
$editorCommand = Join-Path `
    $resolvedEngineRoot `
    "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
if (-not (Test-Path -LiteralPath $editorCommand -PathType Leaf)) {
    throw "找不到 UnrealEditor-Cmd.exe: $editorCommand"
}

# 第五步：确认 Python 生成脚本位于当前 Tests 目录
$generatorScript = Join-Path $testsDirectory "GenerateScaleTestAssets.py"
if (-not (Test-Path -LiteralPath $generatorScript -PathType Leaf)) {
    throw "生成脚本不存在: $generatorScript"
}

# 第六步：编辑器运行时不允许重新生成，避免文件锁或 AssetRegistry 冲突
if (Get-Process -Name "UnrealEditor" -ErrorAction SilentlyContinue) {
    throw "请先关闭 Unreal Editor，再重新生成测试资产。"
}

# 第七步：提前创建 Content\Tests 并准备 Seed，给 Unreal 启动扫描留出目录
Prepare-TestOutput

# 第八步：把可选参数转换为 Python 脚本读取的环境变量
if (-not [string]::IsNullOrWhiteSpace($Counts)) {
    $env:METADATA_TEST_COUNTS = $Counts
}
if (-not [string]::IsNullOrWhiteSpace($Heavy)) {
    $env:METADATA_TEST_HEAVY = $Heavy
}
if (-not [string]::IsNullOrWhiteSpace($LargeRows)) {
    $env:METADATA_TEST_LARGE_ROWS = $LargeRows
}
if ($SkipTexture) {
    $env:METADATA_TEST_LARGE_TEXTURE = "0"
}
if ($ForceTexture) {
    $env:METADATA_TEST_FORCE_IMPORT_TEXTURE = "1"
}

# 第九步：打印解析后的上下文，便于排查跨项目问题
Write-Host "Engine : $resolvedEngineRoot"
Write-Host "Project: $ProjectPath"
Write-Host "Tools  : $testsDirectory"
Write-Host "Output : $targetContentDirectory"
Write-Host "Script : $generatorScript"

# 第十步：组装 UnrealEditor-Cmd 参数并调用 Python 生成脚本
$editorArguments = @(
    $ProjectPath,
    "-run=pythonscript",
    "-script=$generatorScript",
    "-unattended",
    "-nop4",
    "-nosplash",
    "-nullrhi",
    "-nosound"
)

# 同步等待编辑器命令执行完成，确保退出码可用于判断成功与否
& $editorCommand @editorArguments
if ($LASTEXITCODE -ne 0) {
    throw "测试资产生成失败，UnrealEditor-Cmd 退出码: $LASTEXITCODE"
}

# 全部步骤完成后输出明确成功信息
Write-Host "测试资产重新生成完成。"
