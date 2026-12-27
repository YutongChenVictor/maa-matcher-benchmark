# MAA Matcher early-exit benchmark

[English](README.en.md)

本仓库用于复现 MAA 单结果 `Matcher` 提前退出优化的正确性对照和性能测试。对应改动在首个模板达到自身阈值后停止处理后续模板，公共接口保持不变。

- MAA 基线：`b0bc1f3057811b81ed0006f7d48d66ba5856b8f8`
- MaaUtils：`f093a19d07db89f2a03bf0ec50c2061a49758783`
- 优化补丁：[patches/matcher-early-exit.patch](patches/matcher-early-exit.patch)
- 测试日期：2026-12-27

## 结论摘要

- Debug 和 RelWithDebInfo 均完成构建及基线对照。
- 首、中、末模板命中、未命中、多模板同时命中、ROI、掩码、RGBCount、HSVCount、MultiMatcher 和 StartUp 游戏截图的识别结果一致。
- 肉鸽受控测试中，首个模板命中场景的匹配耗时减少约 85%～95%；中间模板命中场景减少约 37%～46%。
- 末模板命中和全部未命中仍需处理全部模板，耗时基本持平。
- 萨卡兹完整探索实机跑图中，基线与优化版各连续测试 15 局；优化版平均单局时长减少 26%，最佳（最短）单局时长减少 42%。

测试方法和详细数据见 [docs/results.md](docs/results.md)。

## 仓库内容

```text
.
├── CMakeLists.txt
├── src/
│   ├── matcher_regression.cpp       # 合成用例和真实任务正确性
│   ├── roguelike_benchmark.cpp      # 肉鸽多模板受控测试
│   ├── actual_task_benchmark.cpp    # 真实 MaaCore 任务链及 ADB 连接
│   └── vision_baseline.cpp          # 前期识别开销和 NMS 基线
├── patches/
│   └── matcher-early-exit.patch     # 可应用到上述 MAA 基线的改动
├── inputs/
│   ├── startup-home-redacted.png    # 已遮盖昵称和 ID 的主界面截图
│   ├── roguelike-sarkaz.png         # 萨卡兹肉鸽界面截图
│   └── SHA256SUMS
├── results/
│   ├── correctness/                 # 原始正确性输出
│   └── performance/                 # 受控测试的原始性能输出
├── tools/
│   ├── compare_correctness.py       # 忽略日志和耗时，比较有效识别记录
│   └── filter_correctness.py        # 从混合输出中提取可公开的对照记录
└── docs/
    ├── reproduction.md              # 构建和 A/B 复现步骤
    └── results.md                   # 测试方法、结果和适用范围
```

测试程序通过 `MAA_SOURCE_DIR` 使用外部 MAA 源码，本仓库不包含 MaaDeps、构建产物或动态库。

## 快速构建

准备 MAA 源码、子模块和 MaaDeps 后，在 Linux x86_64 上执行：

```bash
export BENCHMARK_DIR=/path/to/maa-matcher-benchmark
export MAA_SOURCE_DIR=/path/to/MaaAssistantArknights

cmake -S "$BENCHMARK_DIR" -B "$BENCHMARK_DIR/build" \
  -G "Ninja Multi-Config" \
  -D MAA_SOURCE_DIR="$MAA_SOURCE_DIR" \
  -D CMAKE_TOOLCHAIN_FILE="$MAA_SOURCE_DIR/src/MaaUtils/MaaDeps/cmake/maa-x64-linux-toolchain.cmake" \
  -D MAADEPS_TRIPLET=maa-x64-linux

cmake --build "$BENCHMARK_DIR/build" --config Debug \
  --target matcher_regression roguelike_benchmark actual_task_benchmark vision_baseline
```

如果 Ninja 不在 `PATH` 中，配置时追加：

```bash
-D CMAKE_MAKE_PROGRAM=/path/to/ninja
```

完整基线准备、补丁应用和运行命令见 [docs/reproduction.md](docs/reproduction.md)。

## 正确性对照

以下命令运行优化版的合成用例和真实资源用例：

```bash
export CONFIG=Debug
export MAA_DEPS="$MAA_SOURCE_DIR/src/MaaUtils/MaaDeps"
export SYSROOT_LIB="$MAA_DEPS/x-tools/x86_64-linux-gnu/x86_64-linux-gnu/sysroot/usr/lib"
export LD_LIBRARY_PATH="$BENCHMARK_DIR/build/bin/$CONFIG:$SYSROOT_LIB:$LD_LIBRARY_PATH"

mkdir -p "$BENCHMARK_DIR/user-dirs/optimized"

"$BENCHMARK_DIR/build/$CONFIG/matcher_regression" \
  "$MAA_SOURCE_DIR" \
  "$BENCHMARK_DIR/inputs/startup-home-redacted.png" \
  "$BENCHMARK_DIR/user-dirs/optimized"
```

比较基线和优化版输出：

```bash
python3 "$BENCHMARK_DIR/tools/compare_correctness.py" \
  baseline.txt optimized.txt
```

工具只比较 `CASE` 和 `MULTI` 记录，日志及性能计时不参与正确性判断。

## 隐私和发布范围

- 主界面截图中的昵称和 ID 已遮盖，遮盖区域不经过本次识别 ROI；遮盖后重新验证，所有输出与原始记录一致。
- 实机结果中的设备 UUID、完整日志、本机连接配置和绝对路径未发布。
- `inputs/SHA256SUMS` 可用于检查公开输入文件是否变化。
- 截图仅用于识别回归和性能复现，相关游戏素材权利归原权利人所有。

## 许可证

本仓库采用与 MAA 相同的 [GNU Affero General Public License v3.0](LICENSE)。MAA 源码、资源和补丁中涉及的原有代码保留其原有版权及许可条款。
