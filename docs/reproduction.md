# 复现步骤

本文使用 Linux x86_64、CMake 3.28 及以上版本、Ninja 和支持 C++23 的编译器。记录的原始环境为 Clang 20.1.8、OpenCV 4.12.0 和 12 个 OpenCV 线程。

## 1. 准备固定基线

```bash
git clone --recurse-submodules \
  https://github.com/MaaAssistantArknights/MaaAssistantArknights.git \
  -b dev-v2 MaaAssistantArknights
cd MaaAssistantArknights
git checkout b0bc1f3057811b81ed0006f7d48d66ba5856b8f8
git submodule update --init --recursive
python tools/maadeps-download.py
cd ..
```

确认 MaaUtils 版本：

```bash
git -C MaaAssistantArknights/src/MaaUtils rev-parse HEAD
# f093a19d07db89f2a03bf0ec50c2061a49758783
```

本仓库测试代码使用上述基线的 MaaCore 内部接口。其他提交可能需要同步调整。

## 2. 配置构建目录

```bash
export BENCHMARK_DIR=/path/to/maa-matcher-benchmark
export MAA_SOURCE_DIR=/path/to/MaaAssistantArknights

cmake -S "$BENCHMARK_DIR" -B "$BENCHMARK_DIR/build" \
  -G "Ninja Multi-Config" \
  -D MAA_SOURCE_DIR="$MAA_SOURCE_DIR" \
  -D CMAKE_TOOLCHAIN_FILE="$MAA_SOURCE_DIR/src/MaaUtils/MaaDeps/cmake/maa-x64-linux-toolchain.cmake" \
  -D MAADEPS_TRIPLET=maa-x64-linux
```

Ninja 不在 `PATH` 中时，在配置命令中追加：

```bash
-D CMAKE_MAKE_PROGRAM=/path/to/ninja
```

先构建未修改基线：

```bash
cmake --build "$BENCHMARK_DIR/build" --config Debug \
  --target matcher_regression roguelike_benchmark actual_task_benchmark vision_baseline
cmake --build "$BENCHMARK_DIR/build" --config RelWithDebInfo \
  --target matcher_regression roguelike_benchmark actual_task_benchmark vision_baseline
```

## 3. 运行基线

创建本地输出目录：

```bash
mkdir -p "$BENCHMARK_DIR/results/local" "$BENCHMARK_DIR/user-dirs/baseline"
```

设置运行时库路径：

```bash
export MAA_DEPS="$MAA_SOURCE_DIR/src/MaaUtils/MaaDeps"
export SYSROOT_LIB="$MAA_DEPS/x-tools/x86_64-linux-gnu/x86_64-linux-gnu/sysroot/usr/lib"
export LD_LIBRARY_PATH="$BENCHMARK_DIR/build/bin/RelWithDebInfo:$SYSROOT_LIB:$LD_LIBRARY_PATH"
```

RelWithDebInfo 正确性：

```bash
"$BENCHMARK_DIR/build/RelWithDebInfo/matcher_regression" \
  "$MAA_SOURCE_DIR" \
  "$BENCHMARK_DIR/inputs/startup-home-redacted.png" \
  "$BENCHMARK_DIR/user-dirs/baseline" \
  > "$BENCHMARK_DIR/results/local/relwithdebinfo-baseline.txt"
```

Debug 正确性使用对应库目录：

```bash
export LD_LIBRARY_PATH="$BENCHMARK_DIR/build/bin/Debug:$SYSROOT_LIB:$LD_LIBRARY_PATH"
"$BENCHMARK_DIR/build/Debug/matcher_regression" \
  "$MAA_SOURCE_DIR" \
  "$BENCHMARK_DIR/inputs/startup-home-redacted.png" \
  "$BENCHMARK_DIR/user-dirs/baseline" \
  > "$BENCHMARK_DIR/results/local/debug-baseline.txt"
```

肉鸽受控测试：

```bash
export LD_LIBRARY_PATH="$BENCHMARK_DIR/build/bin/RelWithDebInfo:$SYSROOT_LIB:$LD_LIBRARY_PATH"
"$BENCHMARK_DIR/build/RelWithDebInfo/roguelike_benchmark" \
  "$MAA_SOURCE_DIR" \
  "$BENCHMARK_DIR/inputs/roguelike-sarkaz.png" \
  "$BENCHMARK_DIR/user-dirs/baseline" \
  > "$BENCHMARK_DIR/results/local/roguelike-baseline.txt"
```

程序会将指定官方模板复制到任务 ROI 中央，构造首个、中间、末模板命中和全部未命中输入。它只处理本地图片，不连接模拟器。

## 4. 应用优化补丁并复测

```bash
git -C "$MAA_SOURCE_DIR" apply "$BENCHMARK_DIR/patches/matcher-early-exit.patch"
cmake --build "$BENCHMARK_DIR/build" --config Debug \
  --target matcher_regression roguelike_benchmark actual_task_benchmark vision_baseline
cmake --build "$BENCHMARK_DIR/build" --config RelWithDebInfo \
  --target matcher_regression roguelike_benchmark actual_task_benchmark vision_baseline
```

将第 3 节命令中的输出文件名和 `user-dirs` 名称从 `baseline` 改为 `optimized`，再次运行。随后比较有效识别记录：

```bash
python3 "$BENCHMARK_DIR/tools/compare_correctness.py" \
  "$BENCHMARK_DIR/results/local/relwithdebinfo-baseline.txt" \
  "$BENCHMARK_DIR/results/local/relwithdebinfo-optimized.txt"
python3 "$BENCHMARK_DIR/tools/compare_correctness.py" \
  "$BENCHMARK_DIR/results/local/debug-baseline.txt" \
  "$BENCHMARK_DIR/results/local/debug-optimized.txt"
```

预期输出：

```text
PASS: 20 correctness records match
```

Debug 日志可能与结果写入同一个输出文件，比较工具会忽略非 `CASE`、`MULTI` 行。性能数值不参与正确性比较。

测试完成后可还原 MAA 工作区：

```bash
git -C "$MAA_SOURCE_DIR" apply -R "$BENCHMARK_DIR/patches/matcher-early-exit.patch"
```

## 5. 其他测试程序

前期识别和 NMS 基线：

```bash
"$BENCHMARK_DIR/build/RelWithDebInfo/vision_baseline" \
  "$MAA_SOURCE_DIR" \
  "$BENCHMARK_DIR/inputs/startup-home-redacted.png" \
  "$BENCHMARK_DIR/user-dirs/baseline"
```

真实任务链程序会连接并操作模拟器。仅应在确认游戏状态和任务行为后运行，不要把作战、抽卡或消耗资源的任务当作性能用例。

```bash
"$BENCHMARK_DIR/build/RelWithDebInfo/actual_task_benchmark" \
  "$MAA_SOURCE_DIR" \
  - \
  "$BENCHMARK_DIR/user-dirs/actual" \
  /path/to/adb \
  HOST:PORT \
  General \
  StartUp \
  1
```

参数依次为 MAA 源码目录、连接 overlay、用户目录、ADB 路径、设备地址、连接配置名、任务名和重复次数。第二个参数为 `-` 时不加载 overlay；多显示器环境可提供自己的 overlay，并传入相应 `configName`。

## 6. 数据解释

- 使用七组采样中位数时，应同时保留迭代次数和原始输出。
- 首次命中和中间命中体现提前退出减少的工作量。
- 末模板命中和全部未命中用于检查完整遍历场景是否出现额外开销。
- ADB 截图、任务延迟、随机路线和系统调度会影响完整任务链，单次整局耗时不适合直接估算 Matcher 优化收益。
- 不同硬件和 OpenCV 构建的绝对数值不宜直接比较，基线与优化版应在同一环境内对照。
