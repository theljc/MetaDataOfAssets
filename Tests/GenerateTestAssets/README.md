# MetaDataOfAssets 测试资产生成说明

## 生成前准备

**项目需要启用 Python Editor Script Plugin 插件**

生成工具位于：

```text
<插件名>\Tests\GenerateTestAssets
```

固定输出到：

```text
<插件名>\Content\Tests
```

如果 `Content\Tests` 不存在，脚本会自动创建；如果已存在，则复用并增量生成

## 使用方法

**在编辑器关闭的状态下，执行 RegenerateTestAssets.bat**

或者在 PowerShell 中执行：

```powershell
cd "<插件名>\Tests\GenerateTestAssets"
.\RegenerateTestAssets.ps1
```

**可选参数**

- `-Counts <列表>`：指定要生成的规模资产数量，使用英文逗号分隔，默认值为 `100,1000,5000,10000`；传入 `0` 时跳过规模资产生成
- `-Heavy <列表>`：指定 HeavyMeta 资产要生成的标签数量，默认值为 `100,1000,5000`；传入 `0` 时跳过高标签资产生成
- `-LargeRows <列表>`：指定大行数 DataTable 的行数，默认值为 `10000,100000`；传入 `0` 时跳过大行数资产生成
- `-SkipTexture`：跳过 4K 贴图生成
- `-ForceTexture`：4K 贴图已存在时也强制重新导入
- `-ProjectPath <uproject>`：手动指定项目 `.uproject` 文件；不传时自动从插件目录向上查找
- `-EngineRoot <引擎目录>`：手动指定 UE 引擎根目录；不传时根据 `.uproject` 的 `EngineAssociation`、UE 注册表、`UE_ROOT` 或版本环境变量自动查找

**示例：**

```text
RegenerateTestAssets.bat -Counts "100,1000" -Heavy "100" -LargeRows "10000" -SkipTexture

RegenerateTestAssets.bat -Counts "0" -Heavy "0" -LargeRows "0" -ForceTexture
```

## 目录结构

| 文件或目录 | 用途 |
|---|---|
| `GenerateScaleTestAssets.py` | 实际资产生成脚本 |
| `RegenerateTestAssets.ps1` | 自动定位引擎和项目并执行 Python 脚本 |
| `RegenerateTestAssets.bat` | 运行 ps1 文件 |
| `Seed` | 用于生成资产的模板，生成时会复制到`/MetaDataOfAssets/Tests/Seed` |
| `TestSources/T_Test4K.png` | 4K 贴图源文件 |

## 生成内容

| 目录 | 内容 |
|---|---|
| `Seed` | 从模板复制而来的`S_TestRow` 和 `DT_TestSeed` |
| `Scale_100` | 100 个规模资产 |
| `Scale_1000` | 1000 个规模资产 |
| `Scale_5000` | 5000 个规模资产 |
| `Scale_10000` | 10000 个规模资产 |
| `HeavyMeta` | 100、1000、5000 个标签及 100KB 长 Value |
| `LargeAssets` | 10K、100K 行 DataTable 和 4K 贴图 |
