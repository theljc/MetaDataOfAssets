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

## 使用方法

**在编辑器关闭的状态下，执行 RegenerateTestAssets.bat**

**每次执行都会清理 `Content\Tests` 目录，并重新生成全部测试资产**

**可选参数**

- `-Counts <列表>`：指定要生成的规模资产数量，使用英文逗号分隔，默认值为 `100,1000,5000,10000`；传入 `0` 时跳过规模资产生成
- `-Heavy <列表>`：指定 HeavyMeta 资产要生成的标签数量，默认值为 `100,1000,5000`；传入 `0` 时跳过高标签资产生成
- `-LargeRows <列表>`：指定大行数 DataTable 的行数，默认值为 `10000,100000`；传入 `0` 时跳过大行数资产生成
- `-SkipTexture`：跳过 4K 贴图生成
- `-ProjectPath <uproject>`：手动指定项目 `.uproject` 文件；不传时自动从插件目录向上查找
- `-EngineRoot <引擎目录>`：手动指定 UE 引擎根目录；不传时根据 `.uproject` 的 `EngineAssociation`、UE 注册表、`UE_ROOT` 或版本环境变量自动查找

**示例：**

```text
RegenerateTestAssets.bat -Counts "100,1000" -Heavy "100" -LargeRows "10000" -SkipTexture
```

## 目录结构

| 文件或目录 | 用途 |
|---|---|
| `GenerateScaleTestAssets.py` | 实际资产生成脚本 |
| `RegenerateTestAssets.ps1` | 自动定位引擎和项目并执行 Python 脚本 |
| `RegenerateTestAssets.bat` | 运行 ps1 文件 |
| `Seed` | 仅包含 `S_TestRow` 模板，生成时会复制到 `/MetaDataOfAssets/Tests/Seed` |
| `TestSources/T_Test4K.png` | 4K 贴图源文件 |

脚本会使用复制后的 `S_TestRow` 自动创建 `Content\Tests\Seed\DT_TestSeed.uasset`

## 生成内容

| 目录 | 内容 |
|---|---|
| `Seed` | 复制后的 `S_TestRow` 和脚本创建的 `DT_TestSeed` |
| `Scale_100` | 100 个规模资产 |
| `Scale_1000` | 1000 个规模资产 |
| `Scale_5000` | 5000 个规模资产 |
| `Scale_10000` | 10000 个规模资产 |
| `HeavyMeta` | 100、1000、5000 个标签及 100KB 长 Value |
| `LargeAssets` | 10K、100K 行 DataTable 和 4K 贴图 |
