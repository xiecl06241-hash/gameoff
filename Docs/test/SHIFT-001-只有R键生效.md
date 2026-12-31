# SHIFT-001：GameMode 生成 C++ 基类角色，除 R 外输入全部无效

| 字段 | 内容 |
| --- | --- |
| 报告编号 | SHIFT-001 |
| 测试对象 | ShiftStore / SHIFT 24（UE 5.8.2，Windows x64） |
| 模块 / 类型 | 输入 / 角色初始化 / 功能测试 |
| 严重程度 | 高（核心操作不可用） |
| 优先级 | P0 |
| 状态 | 已修复，回归通过 |
| 发现阶段 | 2026-11；修复提交 f6038b6（2026-12-01） |
| 环境 | UE 5.8.2；Windows x64；Normal.umap；PIE |
| 入口 | 标题界面 → 新游戏 / 继续游戏 |
| 分析方式 | AI 辅助资产检查 + 运行时类检查 + 修复后 PIE 验证 |
| 证据 | [输入系统排查](<C:/Users/15956/Desktop/deepseek harness/GameoffReadme/03_EnhancedInput输入系统.md#L349>) · [打包与排错](<C:/Users/15956/Desktop/deepseek harness/GameoffReadme/07_构建打包与调试.md#L198>) · [ShiftStoreGameMode.cpp](<C:/Users/15956/Desktop/gameoff/Source/ShiftStore/ShiftStoreGameMode.cpp#L98>) |

## 1. 结论摘要

`BP_ShiftPlayerCharacter` 的 Input Action、IMC 映射和 24 条键位配置都正确，但 PIE 中只有 R 能响应，其余移动、交互、暂停等输入全部无效。

根因不在 Enhanced Input 的配置，而在**实际生成的 Pawn 不是蓝图角色**：

- `Normal.umap` 的 World Settings 覆盖 GameMode 为 `/Script/ShiftStore.ShiftStoreGameMode`；
- C++ GameMode 的 `DefaultPawnClass` 指向 `AShiftPlayerCharacter`；
- 因此场上生成的是 C++ 基类，`BP_ShiftPlayerCharacter` 里的 Input Actions 根本没有上场。

## 2. 复现步骤

1. 打开 `Normal.umap`，确认 World Settings 的 Game Mode Override 指向 C++ `ShiftStoreGameMode`。
2. 打开 `BP_ShiftPlayerCharacter`，确认 Input 字段已配置，`IMC_Gameplay` 含 24 条映射。
3. PIE 开始游戏，尝试 W/A/S/D、E、Pause、Throw 等操作。
4. 在运行时打印 `GetPawn()->GetClass()->GetName()`。

**预期结果**：角色为 `BP_ShiftPlayerCharacter_C`，W/A/S/D、E、Pause 等映射生效。  
**实际结果**：只测试到 R 有响应，其余按键无反应；运行时 Pawn 为 `AShiftPlayerCharacter` 或其 C++ 类，不是蓝图子类。

## 3. 影响与严重程度

- **严重程度：高。** 玩家无法移动、交互、暂停，核心玩法不可用。
- 该现象很容易误导排查方向：只看 BP 的 Input 配置会认为“输入配置没问题”，从而长期卡在输入代码里。
- 也说明“配置资产正确”不等于“运行时实际使用了该资产”。

## 4. 定位过程

1. 确认输入相关资产：`BP_ShiftPlayerCharacter` 的 Input Action、`IMC_Gameplay` 的 24 条映射、`IA_Pause` 的 `Trigger when Paused`。
2. 检查 `BeginPlay()` 是否调用 `AddMappingContext`；确认蓝图侧逻辑存在。
3. 转为检查运行时对象：打印当前 Pawn 的类，发现不是蓝图子类。
4. 追踪 GameMode 来源：地图 World Settings 覆盖了 GameMode；C++ GameMode 的 `DefaultPawnClass` 仍是 C++ 基类。
5. 修复后验证 CDO 的 `DefaultPawnClass` 为蓝图类，再用 PIE 实测键位。

## 5. 根因

C++ GameMode 构造器原逻辑：

```cpp
DefaultPawnClass = AShiftPlayerCharacter::StaticClass();
```

当地图使用这个 C++ GameMode 时，即使蓝图子类 `BP_ShiftPlayerCharacter` 已经存在，默认 Pawn 仍是 C++ 基类。蓝图里的 Input Action 字段、组件和事件都不会被实例化，`GameplayContext` 也没有按蓝图配置赋值。

因此问题应归类为**运行时类选择 / 配置覆盖**，而不是 Enhanced Input 的映射错误。

## 6. 修复

在 C++ GameMode 构造器中先尝试加载蓝图 Pawn，加载失败才回退到 C++ 基类：

```cpp
DefaultPawnClass = AShiftPlayerCharacter::StaticClass();

static ConstructorHelpers::FClassFinder<APawn> PlayerPawnBP(
    TEXT("/Game/ShiftStore/Blueprints/BP_ShiftPlayerCharacter"));

if (PlayerPawnBP.Class)
{
    DefaultPawnClass = PlayerPawnBP.Class;
}
```

另一种等价方案是把地图 World Settings 的 GameMode Override 改为 `BP_ShiftStoreGameMode`。项目选择在 C++ GameMode 内显式指定蓝图类，以减少地图配置漂移。

## 7. 回归验证

| 验证项 | 结果 |
| --- | --- |
| GameMode CDO / Pawn 类 | 指向 `BP_ShiftPlayerCharacter_C` |
| PIE 输入 | 移动、交互、暂停等恢复响应 |
| 输入资产 | 24 条 IMC 映射仍然存在，未通过删改映射绕过问题 |
| 打包验证 | 需要继续以完整键位表人工验收，不能只依赖编辑器 |

项目排障记录见 [03_EnhancedInput输入系统.md](<C:/Users/15956/Desktop/deepseek harness/GameoffReadme/03_EnhancedInput输入系统.md#L349>)、[08_面试问题与回答.md](<C:/Users/15956/Desktop/deepseek harness/GameoffReadme/08_面试问题与回答.md#L294>)。

## 8. 测试启示

1. **先用运行时事实定位**：打印 Pawn 类、IMC 数量和 `GetActiveMappingContexts()`，再决定查输入配置还是查生成流程。
2. **启动自检**：在 `BeginPlay` 或 smoke test 中断言实际 Pawn 的类、`GameplayContext != nullptr`、IMC 映射数量。
3. **同时检查 World Settings 覆盖**：地图的 GameMode Override 优先级高于项目默认 GameMode。
4. **输入验收要覆盖多类按键**：至少抽测移动、交互、暂停、打开规则、退出；只测一个键会产生假通过。
5. **不要用“蓝图里配置了”代替“运行时上场了”**：这是本次排查最关键的思维转折。

## 9. AI 参与与验证边界

AI 辅助比对输入资产、GameMode 和 World Settings 的配置，提出“实际 Pawn 类不匹配”的假设；通过运行时类检查、CDO 验证和 PIE 复测确认。报告未将“BP 配置正确”视为功能已验证。
