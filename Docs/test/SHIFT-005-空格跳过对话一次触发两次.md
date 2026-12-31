# SHIFT-005：空格跳过对话一次按键触发两次，控件被直接销毁

| 字段 | 内容 |
| --- | --- |
| 报告编号 | SHIFT-005 |
| 测试对象 | ShiftStore / Test 地图对话原型（UE 5.8.2，Windows x64） |
| 模块 / 类型 | UMG / Enhanced Input / 状态机 |
| 严重程度 | 中（仅 Test 原型，主发布流程未使用这套对话实现） |
| 优先级 | P2 |
| 状态 | 已修复（Test 蓝图改为 `Started`） |
| 发现时间 | 2026-12-28 |
| 环境 | UE 5.8.2 编辑器；Test 地图；PIE |
| 触发入口 | 靠近 NPC 触发 Greeting 对话后按空格 |
| 分析方式 | AI 辅助蓝图 / 资产核查 + 输入语义分析 |
| 证据 | [BP_MyCharacter](<C:/Users/15956/Desktop/gameoff/Content/ShiftStore/Blueprints/Test/BP_MyCharacter.uasset>) · [BP_SpeakBox](<C:/Users/15956/Desktop/gameoff/Content/ShiftStore/Blueprints/Test/Widget/BP_SpeakBox.uasset>) · [IA_SkipWriting](<C:/Users/15956/Desktop/gameoff/Content/ShiftStore/Blueprints/Test/Input/IA_SkipWriting.uasset>) |

## 1. 结论摘要

对话正在打字时按一下空格，预期是“先跳过当前文字，再按一次才关闭窗口”。实际表现为：**一次按键直接销毁了对话 Widget**，没有保留“第一次跳过”的中间状态。

根因是 `EnhancedInputAction IA_SkipWriting` 使用了 `Triggered` 引脚，但这个 Input Action 没有配置任何 Trigger：

- 没有 Trigger 的 Enhanced Input Action，在按键按住期间会持续触发 `Triggered`；
- 第一帧 `Triggered` 调用 `SkipWritting`，把 `IsWritting` 改成 false；
- 第二帧（按键还没有松开）再次触发 `Triggered`，此时分支进入 `else`，执行 `isUIShown = false → UI.RemoveFromParent`。

## 2. 复现步骤

1. 打开 Test 地图，进入 `BP_NPC` 的 Greeting Volume，触发 `BP_SpeakBox` 打字机对话。
2. 确认 `BP_MyCharacter` 的 `IA_SkipWriting` 事件接的是 `Triggered` 引脚。
3. 检查 `IA_SkipWriting` 的 Triggers 数组为空，`IMC_Dialog` 仅把 SpaceBar 映射到该 Action。
4. 在对话文字还没完全显示时，按住空格超过一帧。

**预期结果**：第一次按空格只补全当前对话（`SkipWritting`），控件留在屏幕上；松开后再按一次，才 `RemoveFromParent`。  
**实际结果**：同一次按键先后触发两次 `Triggered`，第二次直接销毁控件。

## 3. 影响与严重程度

- **严重程度：中。** 目前位于 `Content/ShiftStore/Blueprints/Test` 的对话原型，不影响主 C++ 开场白；但它是未来接入 NPC 对话的基础，若不修复会直接导致玩家看不到文本。
- 对测试而言，这暴露了一个典型问题：**按键“按下”和“按住”的语义没有被区分**。
- 如果玩家快速点按，可能在一帧内没有跨帧，因此偶发不复现；按住超过一帧则稳定复现。

## 4. 定位过程

1. 先看可见流程：`Triggered → Branch(isUIShown) → Branch(UI.IsWritting) → true: SkipWritting / false: RemoveFromParent`，逻辑本身是标准的两阶段关闭。
2. 关键在 `SkipWritting`：它会在同一帧把 `IsWritting` 设为 false，并立即补全文本。
3. 检查输入资产：`IA_SkipWriting` 是 Boolean，Triggers 为空；没有 `Pressed` 等 Trigger，Enhanced Input 会把“按住”视为持续触发。
4. 在蓝图里把 `Triggered` 换成 `Started`（或给 Action 加 `Pressed` Trigger），保证一次按下只触发一次。
5. 后续复核确认 `BP_MyCharacter` 已改为 `Started`，两阶段交互恢复正常。

## 5. 根因

```text
Triggered（按住期间每帧触发）
  ├─ 第 1 帧：IsWritting == true → SkipWritting()
  │              └─ IsWritting = false，补全文本
  └─ 第 2 帧：IsWritting == false → RemoveFromParent()
```

`Triggered` 是 Enhanced Input 中“满足触发条件时”的事件；在没有 Trigger 的情况下，按键持续满足条件，所以事件会持续触发。`Started` 是输入从无到有的边沿事件，更符合“按一次算一次”的跳过逻辑。

## 6. 修复

优先采用：

```text
IA_SkipWriting.Started
  → Branch(isUIShown)
    → Branch(UI.IsWritting)
      → true:  SkipWritting
      → false: isUIShown = false → RemoveFromParent
```

或等价地给 `IA_SkipWriting` 添加 `Pressed` Trigger，使 `Triggered` 也只触发一次。

修复后建议同步处理两个边界：

1. `RemoveFromParent` 之后清空 `UI` 引用，并移除对话用的 IMC 映射上下文，避免旧控件 / 映射残留。
2. 打字机完成判断使用 `>=` 而不是 `>`，否则刚好到达全文长度时会多走一帧，`IsWritting` 延迟一帧才变 false。

## 7. 回归验证

| 验证项 | 结果 |
| --- | --- |
| 当前输入绑定 | 后续复核确认 `BP_MyCharacter` 使用 `Started` |
| 两阶段交互 | 第一次空格只补全文，第二次空格才关闭 |
| 长按测试 | 按住空格超过 1 帧不再连续触发两次 |
| 快速点按 | 需要在 PIE 中确认一次点按只完成一步 |
| 测试范围 | 仅 Test 原型；主游戏 C++ 开场白需另行验证 |

## 8. 测试启示

1. **输入测试要覆盖“按住”**：只在 `Pressed` 事件里点一下无法发现 `Triggered` 的每帧重复问题。
2. **边沿事件 vs 电平事件**：`Started` 是边沿，`Triggered` 在无 Trigger 时是持续电平；设计“跳过 / 关闭”这类一次性动作时优先使用边沿。
3. **状态翻转要有同一事件内保护**：`SkipWritting` 修改了后续分支的判定条件，必须在设计上保证同一输入不会在同一帧或下一帧再次消费。
4. **测试要明确“两次按下”的语义**：自动化可设计为按住 2 帧、帧间释放、再按下，断言控件计数与文本长度。
5. **原型也应有最小回归**：Test 蓝图不进入主包，但它是后续功能基础；至少保留“按住不重复、点按不双发”的用例。

## 9. AI 参与与验证边界

AI 辅助从蓝图事件、`IsWritting` 写入时机和 Input Action 的 Triggers 配置中定位原因；修复点采用 `Started` 边沿事件。后续复核确认了绑定已修改，但未把“PIE 里看起来正常”当作完整回归，仍需按键时长和两阶段交互的显式测试。
