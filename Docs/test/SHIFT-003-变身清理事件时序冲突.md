# SHIFT-003：变身清理事件重复执行，蓝图读取空数组导致越界

| 字段 | 内容 |
| --- | --- |
| 报告编号 | SHIFT-003 |
| 测试对象 | ShiftStore / SHIFT 24（UE 5.8.2，Windows x64） |
| 模块 / 类型 | 怪物显形 / 事件时序、异常日志测试 |
| 严重程度 | 中（显形时日志报错，旧衣物清理可能异常） |
| 优先级 | P1 |
| 状态 | 代码已修复；最新本地日志未再出现该错误 |
| 发现阶段 | 2026-12 下旬 |
| 环境 | UE 5.8.2；Windows x64；PIE / Development 运行 |
| 触发入口 | 伪装怪客第一次显形 |
| 分析方式 | AI 辅助日志 / 蓝图与 C++ 调用链排查 + 源码核对 |
| 证据 | [ApplyMonsterVisuals](<C:/Users/15956/Desktop/gameoff/Source/ShiftStore/ShiftCustomer.cpp#L406>) · [DestroyOutfitMeshes](<C:/Users/15956/Desktop/gameoff/Source/ShiftStore/ShiftCustomer.cpp#L808>) · [ShiftCustomer.h](<C:/Users/15956/Desktop/gameoff/Source/ShiftStore/ShiftCustomer.h#L99>) |

## 1. 结论摘要

怪物显形时出现日志：

```text
Attempted to access index 0 from array
'CallFunc_GetComponentsByTag_ReturnValue' of length 0
Node: Destroy Component ... BP_ShiftCustomer
```

旧衣物清理逻辑存在两个所有者：

- C++ `ApplyMonsterVisuals()` 先调用 `DestroyOutfitMeshes()`，销毁所有带 `Outfit*` 标签的衣物；
- 蓝图的 `OnMonsterTransformStart` 仍然继续执行，用 `GetComponentsByTag` 再查一次衣物，并直接访问结果数组的第 0 项。

C++ 已经清空衣物后，蓝图拿到长度为 0 的数组并访问 `[0]`，于是产生越界错误。根因是**清理职责和事件时序没有单一约定**，不是数组本身的数据问题。

## 2. 复现步骤

1. 在加入 C++ `DestroyOutfitMeshes()` 的版本中，保持 `BP_ShiftCustomer.OnMonsterTransformStart` 的旧清理节点仍可执行。
2. 启动 PIE，进入第 3 位伪装怪客即将显形的流程。
3. 保持输出日志可见，等待 `ApplyMonsterVisuals()` 执行。
4. 观察日志是否出现 `CallFunc_GetComponentsByTag_ReturnValue` 长度为 0 的越界访问。

**预期结果**：显形时旧衣物被清理一次，蓝图不再重复清理，日志无越界错误，怪物模型正常显示。  
**实际结果**：C++ 先销毁衣物，蓝图再按标签取组件得到空数组并访问 `[0]`，日志报错。

## 3. 影响与严重程度

- **严重程度：中。** 不一定会阻断整个显形，但说明同一份资源被两套逻辑重复管理；一旦蓝图后续继续加入“关闭碰撞 / 停止动画 / 销毁特效”等逻辑，可能在空组件上继续报错。
- 错误发生在显形关键时刻，容易被怪物模型的视觉冲击掩盖，必须依赖日志才能发现。
- 衣物清理不完整时还会产生“怪物已经变身，但身上残留衣物”的视觉问题，属于玩家可见缺陷。

## 4. 定位过程

1. 在日志中定位错误节点：`BP_ShiftCustomer` 的 `OnMonsterTransformStart` 中 `GetComponentsByTag` 返回数组长度为 0。
2. 确认 C++ 新加的 `DestroyOutfitMeshes()` 在 `ApplyMonsterVisuals()` 开头就执行，并且使用了 `OutfitPants` / `OutfitTop` / `OutfitJacket` / `OutfitChain` / `OutfitShoes` 标签。
3. 检查蓝图事件：旧清理图仍在，并假设数组中一定有衣物；C++ 删除后，该假设失效。
4. 核对时序：先 C++ 清理，再进入蓝图事件；蓝图的“按旧标签取组件”没有与 C++ 的清理归属建立互斥。
5. 修复为单一清理所有者，移除 `ApplyMonsterVisuals()` 对 `OnMonsterTransformStart()` 的调用，保留 C++ `DestroyOutfitMeshes()`。

## 5. 根因

同一份旧衣物资源同时由两套代码管理：

- C++：`ApplyMonsterVisuals()` → `DestroyOutfitMeshes()`，按 `Outfit*` 标签销毁；
- 蓝图：`OnMonsterTransformStart` → `GetComponentsByTag` → 访问结果 `[0]` 并销毁。

两者没有约定“谁负责清理”，也没有在蓝图访问数组前判空。C++ 先执行后，蓝图侧的所有前置条件（数组至少有一项）已经不再成立。

## 6. 修复

1. 在 `ApplyMonsterVisuals()` 中只保留 C++ 清理：

   ```cpp
   void AShiftCustomer::ApplyMonsterVisuals()
   {
       DestroyOutfitMeshes();   // 唯一清理入口
       // 应用 monster_reveal 外观、复制 MonsterPose，...
   }
   ```

2. 不再从 C++ 调用 `OnMonsterTransformStart()`；蓝图的旧清理图应删除，或至少不能再有实际清理职责。
3. 衣物销毁统一以 `Outfit*` 分类标签为准，不再依赖单一公共标签；如果未来新增衣物，必须同时补分类标签。
4. 头文件中已无用的 `OnMonsterTransformStart` 声明也建议随检查删除，避免新人再次误用。

## 7. 回归验证

| 验证项 | 结果 |
| --- | --- |
| 最新本地日志 | 未再发现 `CallFunc_GetComponentsByTag_ReturnValue` 长度为 0 的越界记录 |
| 当前源码 | `ApplyMonsterVisuals()` 中已没有 `OnMonsterTransformStart()` 调用 |
| 当前清理入口 | `DestroyOutfitMeshes()` 作为唯一清理路径 |
| 识别条件 | 8 个衣物组件带有 `Outfit*` 分类标签；`GetMesh()` 不被误删 |
| 复测要求 | 完整走到第 3 位怪客显形，确认衣物全部消失、MonsterPose 正常显示、日志无错误 |

**状态说明**：该问题属于开发分支内的并行修复，代码层面已完成单所有权收敛；由于当前自动化 SelfTest 主要验证 C++ 逻辑，建议在编辑器 / 打包版各做一次完整显形流程回归。

## 8. 测试启示

1. **清理职责只能有一个所有者**：C++ 与蓝图同时管理同一资源时，必须明确谁负责销毁、谁只读取。
2. **数组访问前先检查非空**：`GetComponentsByTag` 可能返回 0 项，不能假设蓝图中一定还有衣物。
3. **测试要覆盖事件时序**：验证“显形触发后的第一帧”是否报错，而不只是验证最终模型是否出现。
4. **日志也是断言**：自动化测试应扫描 `Attempted to access index 0`、`Accessed None` 等异常日志。
5. **清理与表现解耦**：衣物销毁由 C++ 专职完成；蓝图只负责表现或接收结果，减少跨层耦合。

## 9. AI 参与与验证边界

AI 辅助关联日志节点、C++ 清理函数和蓝图事件，提出“重复清理导致空数组”的假设；通过当前源码确认调用链已收敛，并以最新本地日志未再出现该错误作为阶段性验证。蓝图事件不再被调用后，仍需完整怪物显形流程回归，不能只以编译成功作为通过。
