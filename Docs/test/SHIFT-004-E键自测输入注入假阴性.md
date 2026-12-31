# SHIFT-004：Enhanced Input 下 InputKey 注入不触发 E 键 Action，自测假阴性

| 字段 | 内容 |
| --- | --- |
| 报告编号 | SHIFT-004 |
| 测试对象 | ShiftStore / SHIFT 24（UE 5.8.2，Windows x64） |
| 模块 / 类型 | 自动化测试 / 输入系统 |
| 严重程度 | 中（不影响正常玩法，但阻塞自动化验收） |
| 优先级 | P1 |
| 状态 | 已修复；SelfTest 通过 |
| 发现阶段 | 2026-12；修复提交 13a71f8（2026-12-03） |
| 环境 | 打包版 Windows；`-ShiftSelfTest -NullRHI`；`real_E_picks_up_stock_carton` 用例 |
| 触发入口 | 自动玩法的“取纸箱”步骤 |
| 分析方式 | AI 辅助日志 / 输入链路排查 + 源码改动 + 回归 |
| 证据 | [自动化测试](<C:/Users/15956/Desktop/deepseek harness/GameoffReadme/06_自动化测试.md#L449>) · [面试记录](<C:/Users/15956/Desktop/deepseek harness/GameoffReadme/08_面试问题与回答.md#L286>) · [ShiftStoreSelfTest.cpp](<C:/Users/15956/Desktop/gameoff/Source/ShiftStore/ShiftStoreSelfTest.cpp#L144>) |

## 1. 结论摘要

自动化里原来的 E 键模拟：

```cpp
PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::E, IE_Pressed, 1.f));
```

在切换到 Enhanced Input 后无法触发 Action，用例 `real_E_picks_up_stock_carton` 失败。失败原因不是“纸箱交互逻辑坏了”，而是**测试用的模拟输入路径和游戏实际使用的 Enhanced Input 链路不一致**。

修复方式是通过测试注入接口 `TestSetInteract()` 直接设置交互缓存，让用例验证“交互缓存 → Tick → 任务”的逻辑；物理按键映射则留给 PIE 人工验收。

## 2. 复现步骤

1. 在旧版 `ShiftStoreSelfTest.cpp` 中，用 `PC->InputKey(...EKeys::E...)` 模拟 E 键按下。
2. 启动打包版：

   ```powershell
   ShiftStore.exe /Game/ShiftStore/Maps/Normal -NullRHI -unattended `
     -ShiftSelfTest -ShiftSelfTestExit
   ```

3. 查看退出码或 `gameplay_selftest.json`。
4. 查找 `real_E_picks_up_stock_carton` 的结果。

**预期结果**：模拟 E 键后，角色拿起纸箱，断言为 true。  
**实际结果**：`real_E_picks_up_stock_carton = false`；但交互逻辑本身在通过其它注入 / 真实操作路径时可工作。

## 3. 影响与严重程度

- **严重程度：中。** 这是测试基础设施问题，不是玩家侧功能缺陷；但它会让测试误判“玩法逻辑坏了”，阻塞自动验收。
- 更危险的是反向影响：如果直接改断言或删用例，会掩盖真正的输入回归。本问题要求区分“输入映射未接通”和“交互逻辑未执行”。
- 直接影响 `75 项玩法自检` 的稳定性，也会影响后续 CI 对发布版的判定。

## 4. 定位过程

1. 确认纸箱对象存在、玩家拿到纸箱后的状态转移在其他路径下可验证，排除玩法逻辑全部损坏。
2. 对比旧输入系统与 Enhanced Input：
   - 旧代码每帧查询 `IsInputKeyDown()` / `WasInputKeyJustPressed()`；
   - 新系统通过 Input Action 回调和 `UEnhancedInputComponent` 分发。
3. 发现 `PC->InputKey(...)` 不会保证经过 Enhanced Input 的 Action 触发链，因此回调没有执行。
4. 修复测试注入层：提供 `TestSetInteract()`，直接设置交互按下状态；自测改用它。
5. 重新运行打包版 SelfTest，确认断言通过。

## 5. 根因

旧测试把“模拟物理按键”当作“触发游戏逻辑”的同义词。但在 Enhanced Input 下：

```text
物理按键 / 模拟输入
  → Input Action 映射
  → Enhanced Input 回调
  → bInteractPressed / bInteractHeld
  → Tick 交互逻辑
```

`InputKey` 注入没有稳定走完这条链。用例失败的是前段映射，不是后端交互逻辑。测试用错了注入层，导致**假阴性**。

## 6. 修复

在角色上提供只在开发 / 自动化构建中存在的注入接口：

```cpp
#if WITH_DEV_AUTOMATION_TESTS
void AShiftPlayerCharacter::TestSetInteract(bool bPressed)
{
    bInteractPressed = bPressed;
    bInteractHeld = bPressed;
}
#endif
```

测试侧改为：

```cpp
Player->TestSetInteract(true);
// 断言 HeldItem、任务状态等
Player->TestSetInteract(false);
```

这个改法保留了“交互缓存 → Tick → 任务逻辑”的测试覆盖，同时明确不再把本用例当作物理键映射的验证。

## 7. 回归验证

| 验证项 | 结果 |
| --- | --- |
| 打包版 SelfTest | 通过；当前 75 项检查全部为 true |
| 故意失败用例 | 强制一项失败后，76 项路径按预期退出码 1 |
| 注入范围 | 仅在 `WITH_DEV_AUTOMATION_TESTS` 下可用，不进入 Shipping 的测试接口 |
| 物理映射 | 必须另行人工测试 WASD / E / 交互 / 手柄等真实映射 |

**测试边界**：现在这个用例名称仍为 `real_E_picks_up_stock_carton`，但实现已改为注入交互缓存。它证明的是“交互逻辑链”，**不能证明“真实 E 键从物理输入到 Action 的完整链路”**。建议后续二选一：

- 将断言改名为 `interact_injection_picks_up_stock_carton`，另建输入层用例；
- 或在可注入 Enhanced Input 输入事件的测试环境中，补一条真正经过输入映射的用例。

## 8. 测试启示

1. **测试替身要匹配被测层**：要验证输入映射，就在输入层注入；要验证交互逻辑，就在交互缓存或逻辑层注入。两者不要混用。
2. **对“测试名称”保持怀疑**：`real_E_*` 的命名会让人误以为覆盖了物理键，实际上覆盖的是注入路径。
3. **区分假阴性与真缺陷**：这个失败的定位价值在于区分“输入映射链没通”和“游戏交互逻辑坏了”。
4. **声明覆盖边界**：自动化报告应写明“NullRHI、注入交互、不覆盖物理映射”，避免把自动化绿条当成完整验收。
5. **回归结构要分层**：输入映射、交互状态、任务结算分别有各自的用例，失败时才能快速定位。

## 9. AI 参与与验证边界

AI 辅助比对旧输入 API 与 Enhanced Input 的分发链路，提出“模拟 InputKey 未触发 Action”的假设；修复以打包版 SelfTest 通过和现有故意失败用例结果为验证。报告同时明确保留了人工 PIE 验证物理映射的边界，未将注入测试当作端到端输入测试。
