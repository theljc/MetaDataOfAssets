"""
MetaDataOfAssets 测试资产生成脚本

目录约定：
  - 脚本和模板目录位于：<插件>/Tests/GenerateTestAssets
  - 种子模板位于：<插件>/Tests/GenerateTestAssets/Seed
  - 4K 贴图源文件位于：<插件>/Tests/GenerateTestAssets/TestSources/T_Test4K.png
  - 最终生成的资产位于：<插件>/Content/Tests
  - Unreal 资产路径根为：/<插件名>/Tests

脚本会根据自身位置自动推导插件目录、插件名和项目无关的资产路径
"""

import os
import shutil
import time

import unreal


# 当前 Python 脚本所在目录，即 <插件>/Tests/GenerateTestAssets
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))


def resolve_plugin_dir(start_directory):
    """从脚本所在目录向上查找包含唯一 .uplugin 文件的插件根目录"""

    # 从当前目录开始逐级向上检查，兼容脚本位于 Tests 或 Tests/子目录
    current_directory = os.path.abspath(start_directory)
    while True:
        # 当前目录中存在唯一 .uplugin 文件时即认为是插件根目录
        plugin_files = [
            name
            for name in os.listdir(current_directory)
            if name.lower().endswith(".uplugin")
        ]
        if len(plugin_files) == 1:
            return current_directory

        # 到达磁盘根目录仍未找到时停止
        parent_directory = os.path.dirname(current_directory)
        if parent_directory == current_directory:
            break
        current_directory = parent_directory

    # 无法定位插件根目录时终止，避免输出到错误位置
    raise RuntimeError(
        f"无法从 {start_directory} 向上找到唯一的 .uplugin 文件"
    )


# 插件根目录，自动兼容 Tests 和 Tests/GenerateTestAssets 两种结构
PLUGIN_DIR = resolve_plugin_dir(SCRIPT_DIR)

# 插件 Content 目录
PLUGIN_CONTENT_DIR = os.path.join(PLUGIN_DIR, "Content")

# 生成资产使用的子目录名
OUTPUT_FOLDER_NAME = "Tests"

# 最终生成目录：<插件>/Content/Tests
TARGET_CONTENT_DIR = os.path.join(
    PLUGIN_CONTENT_DIR, OUTPUT_FOLDER_NAME
)

# 种子模板目录，即 <插件>/Tests/GenerateTestAssets/Seed
SOURCE_SEED_DIR = os.path.join(SCRIPT_DIR, "Seed")

# 种子复制到最终生成目录后的文件系统路径
TARGET_SEED_DIR = os.path.join(
    TARGET_CONTENT_DIR, "Seed"
)


def log(message):
    """向 Unreal Output Log 输出统一前缀的脚本日志"""

    # 统一前缀便于筛选所有由本脚本产生的信息
    unreal.log(f"[MetaDataTestAssets] {message}")


def resolve_plugin_name():
    """从插件根目录中的 .uplugin 文件推导 Unreal 插件挂载名"""

    # 插件根目录下必须存在且只能存在一个 .uplugin 文件
    plugin_files = [
        name
        for name in os.listdir(PLUGIN_DIR)
        if name.lower().endswith(".uplugin")
    ]

    # 无法唯一识别插件时立即终止，避免写入错误的内容路径
    if len(plugin_files) != 1:
        raise RuntimeError(
            f"无法在 {PLUGIN_DIR} 中确定唯一的 .uplugin 文件"
        )

    # Unreal 使用 .uplugin 文件名作为插件挂载名
    return os.path.splitext(plugin_files[0])[0]


def parse_int_list(env_name, default_value):
    """读取逗号分隔的整数环境变量，空项会被忽略"""

    # 环境变量不存在时使用脚本内置默认值
    raw_value = os.environ.get(env_name, default_value)

    # 拆分字符串并过滤空项，再转换成整数列表
    result = []
    for value in raw_value.split(","):
        stripped = value.strip()
        if stripped:
            parsed = int(stripped)
            if parsed > 0:
                result.append(parsed)
    return result


# 当前插件名：MetaDataOfAssets
PLUGIN_NAME = resolve_plugin_name()

# 生成资产的 Unreal 根路径，例如 /MetaDataOfAssets/Tests
ROOT = f"/{PLUGIN_NAME}/{OUTPUT_FOLDER_NAME}"

# 种子资产和 RowStruct 的 Unreal 路径
SEED_DIR = f"{ROOT}/Seed"
STRUCT_PATH = f"{SEED_DIR}/S_TestRow"
SEED_PATH = f"{SEED_DIR}/DT_TestSeed"

# 各资产的生成数量由环境变量控制，默认生成完整的压力测试矩阵
SCALE_COUNTS = parse_int_list(
    "METADATA_TEST_COUNTS", "100,1000,5000,10000"
)
HEAVY_COUNTS = parse_int_list(
    "METADATA_TEST_HEAVY", "100,1000,5000"
)
LARGE_ROW_COUNTS = parse_int_list(
    "METADATA_TEST_LARGE_ROWS", "10000,100000"
)

# 是否生成 4K 贴图，默认为开启
BUILD_LARGE_TEXTURE = (
    os.environ.get("METADATA_TEST_LARGE_TEXTURE", "1") != "0"
)

# 是否强制覆盖已存在的 4K 贴图资产
FORCE_IMPORT_TEXTURE = (
    os.environ.get("METADATA_TEST_FORCE_IMPORT_TEXTURE", "0") == "1"
)

# 缓存常用 Unreal 编辑器资产 API
assLib = unreal.EditorAssetLibrary
assetTools = unreal.AssetToolsHelpers.get_asset_tools()


def asset_path_to_filesystem(asset_path):
    """将 /插件名/... 资产路径转换为插件 Content 下的文件系统路径"""

    # 资产路径必须位于当前插件挂载根下
    expected_prefix = f"/{PLUGIN_NAME}/"
    if not asset_path.startswith(expected_prefix):
        raise RuntimeError(
            f"资产路径不在插件 {PLUGIN_NAME} 下: {asset_path}"
        )

    # 去掉挂载根前缀，得到 Content 下的相对路径
    relative_path = asset_path[len(expected_prefix):].strip("/")

    # 将 Unreal 路径分隔符转换成本机路径，并附带 .uasset 后缀
    parts = relative_path.split("/")
    return os.path.join(
        PLUGIN_CONTENT_DIR, *parts
    ) + ".uasset"


def asset_directory_to_filesystem(asset_directory):
    """将 Unreal 资产目录路径转换为插件 Content 下的文件系统目录"""

    # 目录路径同样必须位于当前插件挂载根下
    expected_prefix = f"/{PLUGIN_NAME}/"
    if not asset_directory.startswith(expected_prefix):
        raise RuntimeError(
            f"目录不在插件 {PLUGIN_NAME} 下: {asset_directory}"
        )

    # 去掉挂载根前缀并拆分各级目录
    relative_path = asset_directory[len(expected_prefix):].strip("/")
    if not relative_path:
        return PLUGIN_CONTENT_DIR

    return os.path.join(
        PLUGIN_CONTENT_DIR, *relative_path.split("/")
    )


def ensure_asset_directory(asset_directory):
    """确保目标目录在磁盘和 Unreal 编辑器中都已存在"""

    # 先在磁盘上创建目录，以便 Content 路径可以立即落盘
    filesystem_directory = asset_directory_to_filesystem(
        asset_directory
    )
    os.makedirs(filesystem_directory, exist_ok=True)

    # 再通过 EditorAssetLibrary 通知编辑器目录存在
    if not assLib.does_directory_exist(asset_directory):
        if not assLib.make_directory(asset_directory):
            raise RuntimeError(
                f"无法创建 Unreal 资产目录: {asset_directory}"
            )


def prepare_output_and_seed():
    """创建 Content/Tests，并在缺少时复制 Seed 模板资产"""

    # 输出目录不存在时自动创建；存在时直接复用
    os.makedirs(TARGET_CONTENT_DIR, exist_ok=True)
    os.makedirs(TARGET_SEED_DIR, exist_ok=True)

    # Seed 模板必须随 Tests 目录一起保留
    seed_files = ("S_TestRow.uasset", "DT_TestSeed.uasset")
    copied_files = []

    # 逐个检查目标 Seed 文件
    for filename in seed_files:
        source_path = os.path.join(
            SOURCE_SEED_DIR, filename
        )
        target_path = os.path.join(
            TARGET_SEED_DIR, filename
        )

        # 缺少模板时给出明确错误，避免脚本依赖项目私有资源
        if not os.path.isfile(source_path):
            raise RuntimeError(
                f"缺少 Seed 模板文件: {source_path}"
            )

        # 目标已有资产时不覆盖，确保已有生成结果可以继续增量使用
        if os.path.isfile(target_path):
            continue

        # 目标不存在时复制模板，后续由 Unreal 以新路径加载
        shutil.copy2(source_path, target_path)
        copied_files.append(filename)

    # 记录 Seed 的复制情况，便于确认是否进行了首次初始化
    log(
        f"SEED_PREPARED target={TARGET_SEED_DIR} "
        f"copied={copied_files}"
    )


def duplicate_or_load_asset(source_path, destination_path):
    """目标资产不存在时复制，存在时重新加载并复用"""

    # 通过实际磁盘文件判断目标是否存在，避免 AssetRegistry 缓存产生误判
    destination_file = asset_path_to_filesystem(
        destination_path
    )

    # 磁盘上已经存在时直接加载，实现幂等增量生成
    if os.path.isfile(destination_file):
        asset = assLib.load_asset(destination_path)

        # 若当前 AssetRegistry 尚未收录，主动刷新后再加载一次
        if asset is None:
            registry = unreal.AssetRegistryHelpers.get_asset_registry()
            registry.scan_paths_synchronous([ROOT], True)
            asset = assLib.load_asset(destination_path)

        # 文件存在但无法加载说明资产损坏或包路径错误
        if asset is None:
            raise RuntimeError(
                f"资产存在但无法加载: {destination_path} "
                f"file={destination_file}"
            )
        return asset

    # 目标不存在时确保父目录存在
    os.makedirs(
        os.path.dirname(destination_file), exist_ok=True
    )

    # 使用 Unreal 资产 API 从种子复制，保证包路径和内部引用正确
    asset = assLib.duplicate_asset(
        source_path, destination_path
    )
    if asset is None:
        raise RuntimeError(
            f"复制资产失败: {source_path} -> {destination_path}"
        )
    return asset


def save_asset(asset, label):
    """保存单个资产，失败时中止，避免生成结果只在内存中"""

    # only_if_is_dirty=False 确保即使检测不到脏标记也执行落盘
    if not assLib.save_loaded_asset(
        asset, only_if_is_dirty=False
    ):
        raise RuntimeError(f"保存资产失败: {label}")


def verify_seed():
    """验证复制到 Content/Tests 的种子 DataTable 和 RowStruct"""

    # 从最终 Unreal 路径加载种子 DataTable
    seed = assLib.load_asset(SEED_PATH)
    if seed is None:
        raise RuntimeError(
            f"找不到种子资产 {SEED_PATH}，请检查 Tests/Seed 和 "
            f"{TARGET_SEED_DIR}"
        )

    # 种子 DataTable 必须引用插件自己的 S_TestRow
    row_struct = seed.get_editor_property("row_struct")
    if row_struct is None:
        raise RuntimeError(
            f"种子 DataTable 没有 RowStruct: {SEED_PATH}"
        )

    # 核对内部包路径，避免使用从其他目录复制来的错误 Seed
    expected_struct = f"{STRUCT_PATH}.S_TestRow"
    if row_struct.get_path_name() != expected_struct:
        raise RuntimeError(
            f"Seed RowStruct 路径错误: {row_struct.get_path_name()} "
            f"!= {expected_struct}"
        )

    # 输出验证结果并返回种子，供后续说明和排查使用
    log(
        f"SEED_OK root={ROOT} struct={row_struct.get_path_name()} "
        f"asset={seed.get_path_name()}"
    )
    return seed


def configure_scale_metadata(asset, index):
    """按照资产索引写入共享、周期和唯一元数据标签"""

    # 所有规模资产共有 CommonA，用于交集和引用计数测试
    assLib.set_metadata_tag(
        asset, "CommonA", "SharedValue"
    )

    # 偶数索引共有 CommonB
    if index % 2 == 0:
        assLib.set_metadata_tag(
            asset, "CommonB", "SharedValue"
        )

    # 索引为 5 的倍数时添加 CommonC
    if index % 5 == 0:
        assLib.set_metadata_tag(
            asset, "CommonC", "EveryFifth"
        )

    # 索引为 10 的倍数时添加空字符串 Value，用于空值边界测试
    if index % 10 == 0:
        assLib.set_metadata_tag(
            asset, "EmptyValue", ""
        )

    # 只有前 10 个资产包含独立标签，避免生成大量唯一标签
    if index < 10:
        assLib.set_metadata_tag(
            asset,
            f"Unique_{index:05d}",
            "SingleAsset",
        )


def create_scale_set(count):
    """生成指定数量的 Scale_N 资产集合"""

    # 计算并确保当前规模对应的 Unreal 资产目录存在
    directory = f"{ROOT}/Scale_{count}"
    ensure_asset_directory(directory)

    # 记录开始时间用于输出生成耗时
    start = time.time()

    # 逐个生成固定编号的 DataTable 资产
    for index in range(count):
        # 构造目标路径，例如 /MetaDataOfAssets/Tests/Scale_100/DT_00000
        destination = f"{directory}/DT_{index:05d}"

        # 不存在则复制种子，存在则直接复用
        asset = duplicate_or_load_asset(
            SEED_PATH, destination
        )

        # 写入本索引对应的测试 Metadata
        configure_scale_metadata(asset, index)

        # 每个资产立即保存，避免大规模生成时占用过多脏包内存
        save_asset(asset, destination)

        # 每 1000 个资产输出一次进度，方便观察长时间任务
        if index > 0 and index % 1000 == 0:
            log(
                f"SCALE_PROGRESS count={count} current={index} "
                f"elapsed={time.time() - start:.1f}s"
            )

    # 输出该规模集的完成日志
    log(
        f"SCALE_OK count={count} "
        f"elapsed={time.time() - start:.1f}s"
    )


def create_heavy_metadata_set():
    """生成标签数量很多的资产和 100KB 长 Value 资产"""

    # 未配置任何重元数据数量时跳过整个步骤
    if not HEAVY_COUNTS:
        return

    # 确保 HeavyMeta 输出目录存在
    directory = f"{ROOT}/HeavyMeta"
    ensure_asset_directory(directory)

    # 按配置生成 100、1000、5000 等不同标签数量的资产
    for tag_count in HEAVY_COUNTS:
        # 构造目标资产路径
        destination = f"{directory}/DT_HeavyMeta_{tag_count}"

        # 复制种子或加载已存在的目标资产
        asset = duplicate_or_load_asset(
            SEED_PATH, destination
        )

        # 添加通用标签，便于做交集和引用计数测试
        assLib.set_metadata_tag(
            asset, "CommonA", "SharedValue"
        )

        # 标签越多时适当缩短单值，避免测试资产体积失控
        value = "X" * (64 if tag_count >= 1000 else 256)

        # 写入指定数量的 HeavyTag 标签
        for index in range(tag_count):
            assLib.set_metadata_tag(
                asset,
                f"HeavyTag_{index:05d}",
                value,
            )

        # 保存重元数据资产并记录结果
        save_asset(asset, destination)
        log(
            f"HEAVY_OK tags={tag_count} asset={destination}"
        )

    # 单独生成一个 100KB Value 资产，用于测试极长字符串
    long_value_path = (
        f"{directory}/DT_LongValue_100KB"
    )
    long_value_asset = duplicate_or_load_asset(
        SEED_PATH, long_value_path
    )

    # 添加通用标签和一个 102400 字符的长 Value
    assLib.set_metadata_tag(
        long_value_asset, "CommonA", "SharedValue"
    )
    assLib.set_metadata_tag(
        long_value_asset,
        "LongValue100KB",
        "L" * 100 * 1024,
    )

    # 保存长 Value 资产
    save_asset(
        long_value_asset, long_value_path
    )
    log(f"HEAVY_LONG_OK asset={long_value_path}")


def create_large_row_data_tables():
    """生成大量行的 DataTable，用于测试大文件加载和保存"""

    # 未配置大行数资产时跳过
    if not LARGE_ROW_COUNTS:
        return

    # 确保 LargeAssets 输出目录存在
    directory = f"{ROOT}/LargeAssets"
    ensure_asset_directory(directory)

    # 按配置生成 10K、100K 等不同行数的 DataTable
    for row_count in LARGE_ROW_COUNTS:
        # 通过行数推导资产名，例如 10000 对应 DT_LargeRows_10K
        asset_name = (
            f"DT_LargeRows_{row_count // 1000}K"
        )
        destination = f"{directory}/{asset_name}"

        # 复制种子或加载已有目标 DataTable
        asset = duplicate_or_load_asset(
            SEED_PATH, destination
        )

        # CSV 第一行是可识别的 Name 列和 S_TestRow 的三个字段
        lines = [
            "---,MemberVar_0,MemberVar_1,MemberVar_3"
        ]

        # 逐行拼接 CSV 内容，生成稳定的名称和字段值
        for row in range(row_count):
            lines.append(
                f"Row_{row:06d},"
                f"{'True' if row % 2 == 0 else 'False'},"
                f"{row},{row * 0.25:.2f}"
            )

        # 拼接完整 CSV 字符串并记录填充耗时
        csv_text = "\n".join(lines)
        start = time.time()

        # 使用 Unreal 官方函数将 CSV 填充到 DataTable
        ok = (
            unreal.DataTableFunctionLibrary
            .fill_data_table_from_csv_string(
                asset, csv_text
            )
        )
        if not ok:
            raise RuntimeError(
                f"填充 DataTable 失败: {destination}"
            )

        # 给大资产加一个通用标签，保证插件同步时会处理它
        assLib.set_metadata_tag(
            asset, "CommonA", "LargeAsset"
        )

        # 保存大资产并输出耗时
        save_asset(asset, destination)
        log(
            f"LARGE_ROWS_OK rows={row_count} "
            f"asset={destination} "
            f"elapsed={time.time() - start:.1f}s"
        )


def resolve_texture_source():
    """查找 4K 贴图源文件，优先使用环境变量和环境相对路径"""

    # 优先读取用户显式配置的贴图路径
    configured = os.environ.get(
        "METADATA_TEST_TEXTURE_PNG", ""
    ).strip()
    if configured:
        # 支持环境变量中的 ~ 和 %VAR% 展开
        configured = os.path.expandvars(
            os.path.expanduser(configured)
        )

        # 相对路径以脚本所在 Tests 目录为基准解析
        if not os.path.isabs(configured):
            configured = os.path.join(
                SCRIPT_DIR, configured
            )

        # 配置路径有效时直接使用
        if os.path.isfile(configured):
            return os.path.abspath(configured)

    # 未显式配置时，按固定相对位置依次查找测试贴图
    for relative_path in (
        "TestSources/T_Test4K.png",
        "T_Test4K.png",
        "LargeAssets/T_Test4K.png",
    ):
        candidate = os.path.join(
            SCRIPT_DIR, relative_path
        )
        if os.path.isfile(candidate):
            return os.path.abspath(candidate)

    # 所有候选路径都不存在时返回空字符串
    return ""


def import_large_texture():
    """把 4K PNG 导入为 /插件名/Tests/LargeAssets/T_Test4K"""

    # 计算目标资产路径和对应的磁盘文件路径
    directory = f"{ROOT}/LargeAssets"
    asset_path = f"{directory}/T_Test4K"
    target_file = asset_path_to_filesystem(
        asset_path
    )

    # 目标 .uasset 已存在且未要求强制覆盖时直接跳过
    if os.path.isfile(target_file) and not FORCE_IMPORT_TEXTURE:
        log(f"LARGE_TEXTURE_EXISTS asset={asset_path}")
        return

    # 查找源 PNG；找不到时直接报错，避免静默漏生成 4K 资产
    source_file = resolve_texture_source()
    if not source_file:
        raise RuntimeError(
            "找不到 4K 贴图源文件，请确认 "
            "Tests/TestSources/T_Test4K.png 存在"
        )

    # 导入前确保目标资产目录存在
    ensure_asset_directory(directory)

    # 构造 Unreal 官方导入任务，并指定目标包名和自动保存
    task = unreal.AssetImportTask()
    task.filename = source_file
    task.destination_path = directory
    task.destination_name = "T_Test4K"
    task.replace_existing = True
    task.automated = True
    task.save = True

    # 执行导入任务
    assetTools.import_asset_tasks([task])

    # 主动刷新目标目录的 AssetRegistry，消除新导入资产的缓存延迟
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    registry.scan_paths_synchronous([directory], True)

    # 优先通过 EditorAssetLibrary 加载新资产
    imported = assLib.load_asset(asset_path)

    # 极少数情况下 AssetRegistry 尚未返回，可按对象路径再加载一次
    if imported is None:
        imported = unreal.load_object(
            None, f"{asset_path}.T_Test4K"
        )

    # 加载失败说明导入过程没有产生有效 Texture2D
    if imported is None:
        raise RuntimeError(
            f"导入 4K 贴图失败: {source_file} -> {asset_path}"
        )

    # 再次确认磁盘文件确实存在，而不是只有内存对象
    if not os.path.isfile(target_file):
        raise RuntimeError(
            f"4K 贴图未写入磁盘: {target_file}"
        )

    # 保存资产并记录相对源路径，避免输出绝对路径
    save_asset(imported, asset_path)
    relative_source = os.path.relpath(
        source_file, SCRIPT_DIR
    )
    log(
        f"LARGE_TEXTURE_OK asset={asset_path} "
        f"source={relative_source}"
    )


def validate():
    """校验种子、规模集、重元数据、大表及 4K 贴图是否完整"""

    # 重新加载种子并确认 RowStruct 有效
    seed = assLib.load_asset(SEED_PATH)
    if seed is None:
        raise RuntimeError("缺少种子资产")
    row_struct = seed.get_editor_property(
        "row_struct"
    )
    log(
        f"VALIDATE_SEED root={ROOT} "
        f"struct={row_struct.get_path_name()}"
    )

    # 检查每个规模集的首个和最后一个编号资产
    for count in SCALE_COUNTS:
        first_file = asset_path_to_filesystem(
            f"{ROOT}/Scale_{count}/DT_00000"
        )
        last_file = asset_path_to_filesystem(
            f"{ROOT}/Scale_{count}/DT_{count - 1:05d}"
        )
        if not os.path.isfile(first_file):
            raise RuntimeError(
                f"缺少首个规模资产: {first_file}"
            )
        if not os.path.isfile(last_file):
            raise RuntimeError(
                f"缺少最后一个规模资产: {last_file}"
            )

    # 检查每个重元数据资产的标签总数
    for tag_count in HEAVY_COUNTS:
        path = f"{ROOT}/HeavyMeta/DT_HeavyMeta_{tag_count}"
        asset = assLib.load_asset(path)
        if asset is None:
            raise RuntimeError(
                f"无法加载重元数据资产: {path}"
            )
        tags = assLib.get_metadata_tag_values(asset)
        if len(tags) != tag_count + 1:
            raise RuntimeError(
                f"重元数据数量错误: {path} "
                f"expected={tag_count + 1} "
                f"actual={len(tags)}"
            )

    # 检查每个大行数 DataTable 的实际行数
    for row_count in LARGE_ROW_COUNTS:
        path = (
            f"{ROOT}/LargeAssets/"
            f"DT_LargeRows_{row_count // 1000}K"
        )
        table = assLib.load_asset(path)
        rows = (
            table.get_row_names() if table else []
        )
        if len(rows) != row_count:
            raise RuntimeError(
                f"大 DataTable 行数错误: {path} "
                f"expected={row_count} "
                f"actual={len(rows)}"
            )

    # 在启用 4K 生成时，确认文件、加载对象和类型均正确
    if BUILD_LARGE_TEXTURE:
        texture_path = f"{ROOT}/LargeAssets/T_Test4K"
        texture_file = asset_path_to_filesystem(
            texture_path
        )
        if not os.path.isfile(texture_file):
            raise RuntimeError(
                f"4K 贴图未生成: {texture_file}"
            )
        texture = assLib.load_asset(texture_path)
        if texture is None or not isinstance(
            texture, unreal.Texture2D
        ):
            raise RuntimeError(
                f"4K 贴图加载失败或类型错误: "
                f"{texture_path}"
            )

    # 所有检查通过后输出最终成功标记
    log("VALIDATION_OK")


def main():
    """按顺序完成目录准备、资产生成、4K 导入和最终校验"""

    # 输出本次运行的根路径和规模配置
    log(
        f"START root={ROOT} scale={SCALE_COUNTS} "
        f"heavy={HEAVY_COUNTS} "
        f"large_rows={LARGE_ROW_COUNTS}"
    )

    # 创建 Content/Tests，并在必要时复制 Seed 模板
    prepare_output_and_seed()

    # 让 AssetRegistry 在加载 Seed 前重新扫描目标目录
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    registry.scan_paths_synchronous([ROOT], True)

    # 校验种子资产及其 RowStruct 路径
    verify_seed()

    # 按配置生成所有规模集
    for count in SCALE_COUNTS:
        if count > 0:
            create_scale_set(count)

    # 生成重元数据和长 Value 资产
    if HEAVY_COUNTS:
        create_heavy_metadata_set()

    # 生成大量行 DataTable 资产
    if LARGE_ROW_COUNTS:
        create_large_row_data_tables()

    # 生成或强制重新导入 4K 贴图
    if BUILD_LARGE_TEXTURE:
        import_large_texture()

    # 对本次配置的所有输出做持久化校验
    validate()
    log("DONE")


# 直接执行脚本时启动完整生成流程
main()
