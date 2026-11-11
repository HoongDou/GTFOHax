# 导航路线多上下文开发文档

## 1. 文档目的

在不重写现有青线寻路、路径细化和 Bulkhead 候选算法的前提下，扩展导航显示与任务上下文管理：

- 主线、次要任务、Overload 各自保留任务上下文；
- 多个任务可以同时存在，但自动导航每类只选择一个当前目标；
- 主线和支线前置路线不互相覆盖；
- 手动选择目标后，仍沿用现有任务阶段推进逻辑；
- 已完成目标仍可继续显示其当前阶段路线，直到切回 Auto 或任务上下文没有后续路线。

## 2. 基线与当前事实

基线仓库：`GTFOHax`，分支 `master`。

当前基线提交：`53517f9 Normalize source line endings to CRLF and pin it in .gitattributes`。

相关现有入口：

- `GTFOHax/hacks/esp.cpp`：任务扫描、NavTarget、主线/支线寻路、前置解析、Bulkhead DC 选择与路线发布；
- `GTFOHax/hacks/esp.h`：`NavTarget`、导航全局状态和任务目标接口；
- `GTFOHax/menu.cpp`：导航菜单、目标选择和路线绘制；
- `tests/navigation/`：导航搜索、前置、状态和路径回归 fixture。

现有路线槽位：

- `navPathPoints`：主线目标，当前绘制为青色；
- `navPrepPathPoints`：主线前置，当前绘制为橙色；
- `bulkheadPathPoints`：当前支线/Bulkhead 路线，现阶段绘制为紫色；
- `NavTarget` 已包含 `solved`、`held`、`mainObjective`、`generatorTarget`、`layer`、`chain`、`identity`、`node` 等信息；
- 菜单已支持 `Automatic` 与历史目标手动选择，并显示 `[done / last known]` 或 `[pending]`。

## 3. 目标语义

### 3.1 路线颜色

颜色语义保持稳定：

| 颜色 | 语义 |
|---|---|
| 青色 | 主线当前目标 |
| 橙色 | 主线当前前置 |
| 紫色 | 当前次要任务目标；没有活动次要目标时，作为 Bulkhead fallback |
| 绿色 | 次要任务前置，包括 Bulkhead key/DC |
| 粉色 | 当前 Overload 目标 |
| 浅绿色 | Overload 前置；第一阶段可与绿色共享显示策略，但数据上下文必须独立 |

同一个 Bulkhead key/DC 的颜色由其服务的任务上下文决定：主线前置用橙色，次要前置用绿色，Overload 前置用浅绿色；没有活动支线目标时才使用紫色 fallback。

### 3.2 自动导航

自动模式下：

1. 主线继续使用现有青线/橙线选择与路径算法；
2. 次要任务和 Overload 目标全部进入候选集合；
3. 每一类只选择一个当前最短、可达、未完成目标；
4. 当前目标完成后，从剩余候选中选择下一个；
5. 当前目标被 Bulkhead 或其他前置阻挡时，目标路线保持其任务语义，前置路线单独显示；
6. 没有活动支线目标时，紫色路线才退化为可达最短 Bulkhead key/DC fallback；
7. key 拿到后，fallback 目标切换为可达最短 DC；DC 激活后，重新评估任务目标。

### 3.3 手动导航

手动选择锁定的是完整任务身份，而不是固定物品坐标：

```text
type + layer + chain + identity
```

手动模式仍然推进该任务的现有阶段路线：

- 选中任务后，沿用当前任务阶段解析；
- 任务目标为门时，路线指向门；门已打开后，仍按现有逻辑继续渲染该任务的后续路线；
- HSU、CRYO 和其他任务物品遵循同一规则；
- `solved`、`held` 影响菜单/ESP 提示，但不会直接清除手动任务路线；
- 切回 `Automatic` 后，才恢复自动任务选择和自动切换；
- 手动目标完成后可显示 `[done]`，但不自动跳到其他目标。

## 4. 最小实现方案

采用增量方案，不重写青线和现有路径算法。

### 4.1 数据分流

保留现有主线槽位：

```text
navPathPoints       -> 青色
navPrepPathPoints   -> 橙色
```

新增或恢复独立支线槽位：

```text
branchObjectivePathPoints -> 紫色/粉色目标
branchPrepPathPoints      -> 绿色/浅绿色前置
```

保留 `bulkheadPathPoints` 作为紫色 fallback；当支线目标存在时隐藏 fallback，避免 Bulkhead DC 抢占任务目标显示。

不把主线和支线写入同一 `prepPoints/prepLabel` 发布槽位。

### 4.2 任务上下文

每个任务上下文至少绑定：

```text
owner: Main / Secondary / Overload
type + layer + chain + identity
objective route
preparation route
current requirement portal
solved / held 状态
manual/automatic selection state
```

第一阶段最多激活：

```text
1 个主线上下文
1 个次要任务上下文
1 个 Overload 上下文
```

任务候选可以有多个，但实际渲染和导航每类只使用一个活动目标。

### 4.3 前置归属

`requirement` 只生成主线橙线；`branchRequirement` 只生成支线绿色/浅绿色线。

前置必须绑定目标身份，不能只按 `layer` 判断归属。层级用于路径合法性检查，但不能作为主线/支线分流的唯一条件。

### 4.4 菜单

保留现有目标历史和 `Automatic` 入口，扩展显示：

- 任务类型；
- layer/chain；
- 当前状态；
- `[pending]`、`[done]`、必要时 `[held]`；
- 手动选择后显示当前选中目标。

手动切换只替换对应任务上下文，不清除其他上下文的路线。

## 5. 非目标

本阶段不做：

- 重写主线目标选择；
- 重写 FineNav、NavMesh 细化或 Dijkstra 权重；
- 改变青线现有几何稳定策略；
- 同时渲染所有次要/Overload 候选；
- 引入统一大规模 `NavRoute` 框架；
- 处理此前已观察到的近处线段残影问题；
- 通过 layer 单独决定路线颜色或前置归属。

## 6. 验收标准

### 主线兼容

- 主线目标和主线前置视觉与基线一致；
- 支线出现时，主线橙线不消失、不被覆盖；
- 主线切换目标时只更新主线上下文。

### 次要任务

- 没有活动次要目标时，紫色可以寻找可达最短 Bulkhead key/DC；
- 次要目标激活后，紫色显示任务目标；
- 次要目标被下一扇 Bulkhead 阻挡时，绿色显示 key，然后切换到 DC；
- DC 激活后，绿色前置结束，紫色恢复任务目标；
- 次要目标完成后，自动模式选择下一个候选，手动模式保留当前任务完成提示。

### Overload

- Overload 目标可以独立成为当前活动目标；
- Overload 前置不覆盖主线橙线或次要绿色线；
- Overload 完成后的自动/手动行为与次要任务一致。

### 手动导航

- 手动选中的任务目标遵循现有任务阶段路线；
- 门已打开、物品已携带或目标已完成时，路线不因状态提示而直接消失；
- 菜单和 ESP 文本显示完成状态；
- 切回 Auto 后恢复自动任务状态机。

### Bulkhead fallback

- 已退休 DC 不重复选择；
- 锁着的 Bulkhead 后方 DC 不作为当前可达候选；
- 有活动次要/Overload 目标时，fallback 不抢占紫色/粉色目标线。

## 7. 开发顺序

1. 建立本文件对应的 Git 基线；
2. 先拆分主线前置与支线前置的发布槽位；
3. 增加活动次要/Overload 目标选择与目标路线发布；
4. 将 Bulkhead key/DC 作为对应任务的前置或无任务 fallback；
5. 扩展菜单状态和手动目标提示；
6. 修改渲染端，按固定颜色绘制最多 6 条活动语义路线；
7. 添加/刷新导航 regression fixture；
8. 使用实际 dump/log 验证主线、次要、Overload、手动切换和 Bulkhead 阶段切换。

## 8. 风险与回滚

主要风险是现有 `requirement`、`branchRequirement` 和共享 `prepPoints` 的状态覆盖。每个任务上下文必须独立清理和发布。

回滚边界：

- 主线槽位和主线生产逻辑保持不变；
- 支线扩展只影响新增槽位与渲染条件；
- 若支线状态识别失败，可隐藏新增支线路线并恢复现有 Bulkhead fallback；
- 不删除现有 `NavTarget` 历史和手动选择机制。

## 9. 验证命令

在 x64 MSVC Developer Prompt 中运行现有导航 fixture，命令见 `tests/navigation/README.md`：

```text
cl /nologo /std:c++17 /EHsc tests/navigation/<fixture>.cpp /Fe:tests/navigation/<fixture>.exe
```

运行前检查：

- `git diff --check`；
- 主线 fixture；
- prerequisite/scan 状态 fixture；
- 支线/紫线相关脚本；
- 实机日志中的 `BranchNav`、`Prep`、`PrepResolved` 和目标切换记录。
