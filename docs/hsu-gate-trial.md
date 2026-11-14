# HSU特殊门与跨房间末段试验

## 范围

在现有未提交导航修复之上增加：主线保留最后前置门之前的portal前缀，单独尝试门后到目标的完整NavMesh走廊；成功时用真实角点替代近似房间中心，失败仍沿用连续partial+point，不恢复DC断尾。

HSU/Neonate特殊门：dump确认WO_ActivateSmallHSU.m_hsuActivatorCore为精确任务装置；其m_linkedItemGoingIn是输入Carry物品。普通LG_HSU不是该装置。当前阶段只匹配该层当前chain任务、ActivateHSU_Events中的Open/Unlock事件、无Condition、目标zone的dimension/layer/localIndex与portal实际spawned door身份一致的情况。通用EventsOnActivate/GotoWin不用于推断。

## 行为

只有匹配到上述关联，status7才从Blocked改为可规划Prerequisite（不是Passable）。未匹配的status7仍Blocked。输入未携带导航到输入物品，自己/队友携带则导航插入点；插入/处理状态仍保留关联并提示等待门事件，直到门真实解锁后原PREP清理生效。

## 证据与边界

dump提供字段/接口，但未恢复游戏UnlockSecurityDoor事件执行函数体。因此zone sourceGate映射仍属需实机确认的数据关联，不能称已证明任意特殊门可正确关联。条件事件被跳过，其他特殊门不放宽。HSUGateMapping记录portal/core/layer/chain/trigger/delay便于验证。

现有ResolvePrep递归有cycle/depth保护，若候选路径只能通过当前自依赖门会停止，不保证能搜索到所有其他可解前置绕行；本轮不扩展全局依赖搜索。

## 验证

check-hsu-prerequisite为静态检查；suffix-corridor-regression为拼接mock，不是Unity路径测试；原native fixture共10项输出PASS。生产构建后核对EXE嵌入DLL与build副本。实测重点：拿Neonate -> 插入点 -> 等待门解锁 -> PREP清除；普通NoKey门保持阻塞；锁门前缀和后房角点都保留。
