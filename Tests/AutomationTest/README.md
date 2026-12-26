# MetaDataOfAssets 自动化测试说明

## 运行前准备

- **需要确保插件的代码中有自动化测试的代码。参照https://github.com/theljc/MetaDataOfAssets/tree/main/Source/MetaDataOfAssets/Private/Tests**

- **确保插件已编译（如果修改过插件，运行前确保插件重新编译过）**

工具位于：

```text
<插件名>\Tests\AutomationTest
```

输出到：

```text
<插件名>\Saved\Automation\MetaDataOfAssets\Runs\<本次运行目录>
```

## 目录结构

| 文件 | 用途 |
|---|---|
| `RunAutomationTests.ps1` | 自动定位项目和 UE 引擎并运行自动化测试 |
| `RunAutomationTests.bat` | 运行 ps1 文件 |

## 使用方法

**直接执行 RunAutomationTests.bat**

**可选参数**

- `-TestFilter <string>`：指定 Automation Test 名称前缀，默认值为 `MetaDataOfAssets.Unit`
- `-ProjectPath <uproject>`：手动指定项目 `.uproject` 文件；不传时自动从插件目录向上查找
- `-EngineRoot <引擎目录>`：手动指定 UE 引擎根目录；不传时根据 `.uproject` 的 `EngineAssociation`、UE 注册表、`UE_ROOT` 或版本环境变量自动查找
- `-TimeoutSeconds <int>`：等待测试报告的秒数，默认值为 `120`

**示例：**

```text
RunAutomationTests.bat -TestFilter "MetaDataOfAssets.Unit.BFL"
```

## 默认测试范围

默认运行：

```text
MetaDataOfAssets.Unit
```

当前包括：

- `MetaDataOfAssets.Unit.BFL.NameValidation`
- `MetaDataOfAssets.Unit.BFL.MetadataIntersection`
- `MetaDataOfAssets.Unit.Settings.NormalizeScanPaths`
- `MetaDataOfAssets.Unit.MetaData.AddAndModify`
- `MetaDataOfAssets.Unit.MetaData.AssetRegistryTagRepair`
- `MetaDataOfAssets.Unit.Settings.ConfigPath`
