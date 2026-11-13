# 导航试验版实施检查点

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
