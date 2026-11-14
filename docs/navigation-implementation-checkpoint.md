# 导航试验版实施检查点

## 共用紫/粉回折修复及取消DC断尾（2026-11-14）

用户反馈门/key/HSU固定目标仍回折，不能只用DC partial解释。日志证实入口与HSU每0.5s往返。恢复53517f9 visitedDoor语义，改为每层RootContext独立记忆；门重新锁定重置。

确定的C++缺陷：AppendWalkPath输入from原为引用，Refine传输出vector.back()，push_back扩容后remember再次读取from，构成悬空引用。改端点按值传入，缓存键在扩容后仍稳定；共享青线路径函数仅修内存语义，不改青线选路主体。

紫/粉所有routeTo先验证课程图边可通过，再尝试一条完整NavMesh corridor；完整时不再强制经过近似portal中心并重起查询，partial整段结果丢弃后沿用旧版portal顺序partial+point。用户明确要求取消DC断尾，已移除breakUnverified参数和相关NaN插入；不以断线掩盖错误。真实地图全局最短、门采样位置仍未闭环，不能声称已实机根治。

BranchGeometry日志包含每类action原始anchors和最终output（最多96点，变化或每3s）；便于区分原锚点绕路和局部角点回绕。新增path-input-alias-regression通过强制扩容验证输入值稳定（mock，不是Unity）。


## DC corridor修复（基线13c08db）

用户要求保存当前版本，已提交13c08dbe46e66c31ea95defa8fa88c3744569da5。当前只修DC插key路线：候选过滤与routeTo都用reachableOnly=true、excludeLockedBulkhead；禁用DC动作的FineNav捷径，保留筛选出的portal corridor。RefineWalkPolyline新增默认false的breakUnverified参数，仅DC动作开启；partial角点保留，但未验证的尾段插入RouteGap，避免实线穿墙补到locator。其他路线默认参数行为不变，青线和绿色PREP不改。DCCorridor按变化记录from/to node、locator与portal状态。

验证：独立只读评审未发现新增阻断；7个静态/规格检查通过、8个原有mock fixture通过；NaN gap不被绘制器或advance跨接。真实Unity路径与DC locator位置仍待实测。验收限制：可能出现断线而非假连续；这表示局部路径未验证，不应宣称DC局部完全可达。locator/SpawnNode空间对应仍需实机日志确认；不重新猜测最近节点来掩盖元数据问题。


## 生命周期扫描修订（2026-11-14，基线8aefa7b）

开始时工作区干净，先前版本已提交8aefa7b。按用户要求先有Git回退点再修改，无空提交。

移除60次Generator补扫和UpdateNavAssistant中独立的3次AutoRescan，统一由UpdateWorldScan负责。dump真实就绪接口为LG_Factory.BuildDone和Global.IsGenerating。观察到Generating的正常加载使用Setup/OnBuildDone缓存；新增LG_PowerGenerator_Core.Setup登记standalone core。中途注入InLevel且factory已完成，执行全类型Rescan，只有terminal锚点仍缺失时才重试，最多5次；空generator/可选类别不视为失败。每次输出扫描耗时、次数、来源。terminal是就绪代理，特殊无terminal关卡会用尽5次后停止；非实机全覆盖证明。预算按世界生成周期计数，切维度/玩家替换不重置；真实Generating转换要求actualState和previousState核对。真退出时同步清理core缓存，checkpoint例外保留。

路线：支线入口原有RefineWalkPolyline(true)已经包含partial+point；新增与青线相同的可选verified FineNav分支，回退保持portal顺序和精确终点。青线主体不改，DC候选可达性规则不放宽。全局实际最短并非由partial几何保证。

TDD off，修改后6个静态脚本、现有8个mock回归、生产构建和EXE嵌入校验。实机spawn hook执行、late-injection扫描次数/耗时与门路程待验证。用户仅要求修改前提交，回退点8aefa7b已存在，完成版保留工作区。6个静态/规格脚本、8个mock fixture通过；MSVC最终生成DLL/EXE，内嵌校验与build同步通过。EXE时间2026-11-14 03:27:56，SHA256=564839db8bd02803f1f286b6dd204c5540229d737965e7347edbf014b24350d5。DLL SHA256=ee5335952429c578b0f29271686839b82e6f3aa4f9632de9bce0af46b100000d。命令在产物生成后未退出，结束遗留进程；不宣称该进程退出码为成功。


## DC 重选与 Generator 补扫修复（2026-11-14）

用户授权修复后提交本轮导航试验代码。已有绿色PREP保留，主要青线搜索/细化不改。DC等待插key阶段每次分支刷新重选，carried/team key优先于地面key，且必须经过当前严格可达的课程图路径；携带key候选终点统一使用真实DC locator。Bulkhead锁组件有关联DC时，Closed=1不再套用普通门可手动通行规则，仅9/10/11/16视为解锁入口。已插key/解锁DC保留任务上下文。

Generator日志证明早期扫描全0、后续Rescan得到5个core。补扫放在InLevel阶段：每2秒分别检查generator cluster/core列表，只补扫仍为空的类型，最多60次；某一类型先出现不会阻止另一类型补扫，两类均有数据后停止；重新入关或player/dimension变化重置预算。没有generator的关卡有界退出，不长期循环全量Rescan。

本轮验证：check-dc-recovery.mjs覆盖静态调用与排名规格；5个静态/规格脚本与8个现有mock fixture重跑通过；青线主体对照基线相同。MSVC已生成生产DLL及内嵌EXE，验证EXE内嵌本轮DLL逐字节一致。上述首次构建产物已被评审后的分类型补扫修改取代，交付哈希以最终 build 校验结果为准。实机DC可插入性及地图门状态仍需用户验证，不把静态可达等同运行时交互成功。


## 最新修订：三层阶段恢复（2026-11-14）

按用户纠正，主要/次要/附加共三层；Additional 与旧 Overload 为同一 ThirdLayer=2。自动任务解析恢复 DC 选取与关联门解锁门槛，已解锁 DC 保留为上下文；未入区且距入口大于3m时先引导入口，进入/靠近后导航本层任务目标。移除进入区域立即退休 active 的动作，避免清空上下文后丢失目标。独立6槽位和日志保留；第7独立入口槽位未新增。下方“目标先于DC”等为前一版记录，以本节为准。

本次既有工作区修改全部保留，不重置、不新建提交。check-branch-stages、check-parallel-routes、check-purple-routing、check-nested-root 四个静态/阶段规格检查通过；8个mock fixture重跑通过。青线主体与2575900按换行归一对照一致。MSVC已输出DLL/EXE，二进制验证确认EXE内嵌本轮DLL完全一致。DLL SHA256=19782f69dd04032df462abd32433bb7370aae517e0655d5338f94184546df688；EXE SHA256=f2a7dc91c379f4351eb7ea82a4de6327f60c2b800b233a629f1dd01e6d535ee5。MSBuild产物生成后命令进程未退出，终止遗留进程，不宣称退出码通过。实机阶段尚待用户验证。

基线：2575900fa3c6b48c4af40e5ecc907ca359365aa6，master；任务开始时 staged/unstaged/untracked 均为空，单 worktree，无待处理 Git 操作。

执行边界：保留青线目标搜索、图权重和几何细化。拆分支线 PREP 输出；使已启动 Warden 目标独立于 active DC；增加两个已证实 Layer 的独立状态与路线显示；补 Objective/chain、Progression、Bulkhead 变化日志及菜单完成提示。附加业务类别未确认映射前不生成第四 Layer、不按 chain>0 猜类别。

TDD Route：off / skipped；修改后运行聚焦回归、生产构建和差异检查。实机任务激活与附加类别识别由用户测试。

Change Necessity：code-change，配置与文案无法隔离共享 PREP 槽位或解耦 DC/任务目标。

复杂度：esp.cpp 为大型混合文件，本轮仅在既有分支解析/发布边界调整，不新增寻路算法；诊断函数在现有 UpdateObjectives 边界调用。移除分支对主线 prepPoints 的写入；保留原青线路径与算法。

状态：代码与诊断连线完成；单节点 MSVC Release 已输出最新 DLL 与 Injector，待用户实机验证。代码暂未提交，原基线 2575900 保持可回退。

已执行：8 个原有 native regression fixture 全部通过（它们是 mock 副本，不是本次完整 UpdateNavPath 实机测试）；check-parallel-routes、check-purple-routing、check-nested-root 三个静态脚本通过；青线目标选择/portal 构造/细化主体与基线按换行归一后逐字相同；差异空白检查通过。独立评审提出入口引导消失与 recall 退休缓存问题，已补入口导航与门状态回滚重验证。

构建环境：MSVC 18 Insiders；本机 FreeType include 通过 CL=/I 指定，不更改工程依赖。首轮缺头文件，后续一次 Release 构建成功；最后小修重编遇到 MSBuild 并行子节点退出，已切单节点复核。测试输出位于仓库外 build/nav-tests，避免污染源码。

交付注意：开启 ESP Diagnostic；收集 ObjectiveState、ObjectiveCatalog、ProgressionState、BulkheadState、RouteDecision。Additional 暂无独立蓝/金路线，等待类别映射证据。生产 DLL 输出 repo/x64/Release/GTFOHax-v1.24.dll。

验证要求：主线函数差异审查；支线 PREP 不写入主线槽位；Secondary/Overload 上下文隔离；日志按变化输出；构建成功；现有导航 fixture 按其 mock 覆盖范围报告，不能冒充实机验证。

未知：Additional 与 Warden chain/Progression 的真实映射；未知时只记录诊断数据。最多九条路线是后续映射完成后的显示容量，不代表本诊断版已实现九条业务路线。
