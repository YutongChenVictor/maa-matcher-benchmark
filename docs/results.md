# 测试方法与结果

## 1. 记录环境

- CPU：AMD Ryzen 5 5600G
- OS：Linux x86_64
- 编译器：Clang 20.1.8
- OpenCV：4.12.0，12 线程
- MAA 基线：`b0bc1f3057811b81ed0006f7d48d66ba5856b8f8`
- MaaUtils：`f093a19d07db89f2a03bf0ec50c2061a49758783`
- 正确性：Debug 和 RelWithDebInfo
- 性能：RelWithDebInfo

所有 A/B 使用相同 MAA 资源、测试输入和运行环境。优化版改动由 [patches/matcher-early-exit.patch](../patches/matcher-early-exit.patch) 提供。

## 2. 测试层级

三类自动化测试的测量对象如下：

| 测试 | 测量对象 | 可以说明的内容 |
| --- | --- | --- |
| `matcher_regression` | 合成用例、真实资源和单个 `Matcher::analyze()` | 首个达标语义和错误约定 |
| `roguelike_benchmark` | 真实背景、官方模板和受控模板位置 | 不同命中位置减少的模板匹配工作量 |
| `vision_baseline` | 前期离线识别、split 和 NMS | 方案调查阶段的开销构成 |

肉鸽测试把指定官方模板复制到任务 ROI 中央，构造确定的命中位置，测量范围为 Matcher 匹配耗时。前期调查的原始输出保存在 [vision-baseline.txt](../results/performance/vision-baseline.txt)。

## 3. 正确性

原始文件：

- [Debug baseline](../results/correctness/debug-baseline.txt)
- [Debug optimized](../results/correctness/debug-optimized.txt)
- [RelWithDebInfo baseline](../results/correctness/relwithdebinfo-baseline.txt)
- [RelWithDebInfo optimized](../results/correctness/relwithdebinfo-optimized.txt)

覆盖场景：

- 首个、中间、最后一个模板命中。
- 全部未命中和多个模板同时命中。
- 单模板和指定 ROI。
- 掩码、RGBCount、HSVCount 和 pure color。
- MultiMatcher 多候选结果。
- `preproc_and_match()` 遇到 oversized 模板时返回空数组。
- 真实 StartUp、ChangeToRaidDifficulty、StartWithSanity 和 GameStart 输入。

两种构建的基线和优化版均各有 20 条有效 `CASE`/`MULTI` 记录，逐条一致。真实 StartUp 命中 `SwitchTheme@ToggleSettingsMenu.png`，坐标为 `(290, 391, 29, 24)`，分数为 `0.994301975`。

公开 StartUp 输入已遮盖账号昵称和 ID。遮盖后重新生成上述结果，记录保持一致。

## 4. 肉鸽受控测试

原始输出：[baseline](../results/performance/roguelike-baseline.txt)、[optimized](../results/performance/roguelike-optimized.txt)。下表使用七组采样的中位数，单位均为 ms。

| 任务 | 场景 | 基线 | 优化版 | **减少** |
| --- | --- | ---: | ---: | ---: |
| Sarkaz Routing，21 模板 | 首个命中 | 1422.758 | 66.996 | **95.29%** |
| Sarkaz Routing，21 模板 | 中间命中 | 1428.812 | 772.298 | **45.95%** |
| Sarkaz Routing，21 模板 | 末模板命中 | 1433.166 | 1419.889 | **0.93%** |
| Sarkaz Routing，21 模板 | 全部未命中 | 1434.099 | 1419.048 | **1.05%** |
| Sami CheckCollapsalParadigmsOnStage，8 模板 | 首个命中 | 0.710 | 0.090 | **87.28%** |
| Sami CheckCollapsalParadigmsOnStage，8 模板 | 中间命中 | 0.710 | 0.445 | **37.22%** |
| Sami CheckCollapsalParadigmsOnStage，8 模板 | 末模板命中 | 0.710 | 0.709 | **0.17%** |
| Sami CheckCollapsalParadigmsOnStage，8 模板 | 全部未命中 | 0.710 | 0.709 | **0.15%** |
| Mizuki LastReward-EnterPoint，7 模板 | 首个命中 | 71.530 | 10.343 | **85.54%** |
| Mizuki LastReward-EnterPoint，7 模板 | 中间命中 | 71.631 | 41.143 | **42.56%** |
| Mizuki LastReward-EnterPoint，7 模板 | 末模板命中 | 71.705 | 71.406 | **0.42%** |
| Mizuki LastReward-EnterPoint，7 模板 | 全部未命中 | 71.756 | 71.580 | **0.25%** |

所有 `CHECK` 均为 `correct=1`。末模板命中和全部未命中场景的变化处于本组测量波动范围内，可视为基本持平。

## 5. 萨卡兹完整探索

在受控 Matcher 测试之外，补充进行了萨卡兹完整探索实机跑图：先连续记录基线 15 局，再连续记录优化版 15 局，比较完整探索的单局耗时。

| 对照方式 | 平均单局时长 | 最佳（最短）单局时长 |
| --- | ---: | ---: |
| 基线连续 15 局，随后优化版连续 15 局 | 减少 26% | 减少 42% |

本组采用连续测试，结果可能受到探索路线、事件及其他随机因素影响，应视为实机观察结果。
