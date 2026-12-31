# SHIFT-002：顾客 / 怪物蓝图子类未生效，服装与蓝图事件缺失

| 字段 | 内容 |
| --- | --- |
| 报告编号 | SHIFT-002 |
| 测试对象 | ShiftStore / SHIFT 24（UE 5.8.2，Windows x64） |
| 模块 / 类型 | 顾客生成 / 蓝图集成 / 功能测试 |
| 严重程度 | 中（顾客外观和蓝图逻辑缺失） |
| 优先级 | P1 |
| 状态 | 已修复；修复提交 8bfc097（2026-12-24） |
| 环境 | UE 5.8.2；Windows x64；Normal.umap；PIE |
| 触发入口 | 夜班开始后顾客进店 |
| 分析方式 | AI 辅助代码 / 资产排查 + 运行时类检查 + 修复后验证 |
| 证据 | [修复提交 8bfc097](<https://github.com/xiecl06241-hash/gameoff/commit/8bfc097>) · [ShiftStoreGameMode.cpp](<C:/Users/15956/Desktop/gameoff/Source/ShiftStore/ShiftStoreGameMode.cpp#L109>) · [ShiftCustomer.cpp](<C:/Users/15956/Desktop/gameoff/Source/ShiftStore/ShiftCustomer.cpp#L408>) |

## 1. 结论摘要

`BP_ShiftCustomer` 上配置了 8 个独立衣物 SkeletalMesh 组件、组件标签、蓝图事件（如 `OnCustomerReady` / `OnMonsterTransformStart`），但测试中顾客没有这些衣物组件，蓝图事件也没有进入执行路径。

根因是顾客生成代码直接用了 C++ 基类：

```cpp
SpawnActor<AShiftCustomer>(
    ShiftData::OutsideDoor, FRotator(0.f, 90.f, 0.f), SP);
```

这个重载没有传入蓝图 `UClass*`，最终生成 `AShiftCustomer::StaticClass()`，而不是 `/Game/ShiftStore/Blueprints/BP_ShiftCustomer.BP_ShiftCustomer_C`。蓝图子类里的组件和事件因此完全没有上场。

## 2. 复现步骤

1. 打开 `BP_ShiftCustomer`，确认它有 8 个衣物 `SkeletalMeshComponent`，并配置了组件标签、`OnCustomerReady` 和显形相关事件。
2. 在事件触发前启动 PIE，等待第一位顾客生成。
3. 运行时打印：

   ```text
   GetClass()->GetName()
   GetComponentsByClass(SkeletalMeshComponent).Num()
   ```

4. 观察顾客是否只有 C++ 基类的身体，没有蓝图中新增的衣物 / 随机外观。

**预期结果**：顾客实例类为 `BP_ShiftCustomer_C`，能看到 8 个衣物组件，蓝图事件可以执行。  
**实际结果**：顾客实例为 C++ `AShiftCustomer`，蓝图衣物组件和事件不参与。

## 3. 影响与严重程度

- **严重程度：中。** C++ 基类仍能走完基础流程，所以不会像输入全失效那样直接阻塞游戏；但顾客外观、服装随机化、怪物显形事件等蓝图功能不完整，属于“看起来能玩、表现和设计不一致”的问题。
- 这类问题在测试中很容易被“生成的顾客确实存在”掩盖：断言只检查 `Customer != nullptr`，就会漏掉类不对、组件缺失的问题。
- 后续的随机穿搭、透明/显形、衣物清理等逻辑都建立在 BP 子类组件上，因此该类问题是多个后续缺陷的前置条件。

## 4. 定位过程

1. 检查蓝图资产：`BP_ShiftCustomer` 存在，组件和标签也保存了。
2. 检查生成流程：`TrySpawnNextCustomer()` 使用 `SpawnActor<AShiftCustomer>(Location, Rotation)`，没有使用任何蓝图类字段。
3. 确认 GameMode 中也没有覆盖默认顾客类，因此无论蓝图资产存在与否都会生成 C++ 基类。
4. 修复后增加 `TSoftClassPtr<AShiftCustomer> CustomerClass`，构造函数指向 `BP_ShiftCustomer_C`；生成时先 `LoadSynchronous()`，成功则使用该 `UClass`，失败才回退 C++ 基类。
5. 运行时检查实例类名、组件数量和蓝图事件，确认已切换为 BP 子类。

## 5. 根因

UE 的 `SpawnActor<T>(FVector, FRotator, ...)` 模板重载使用 `T::StaticClass()`，即代码中写的 C++ 类型。它不会自动查找同名蓝图子类，也不会读取蓝图 CDO。

本项目恰好把大量顾客表现（衣物组件、标签、`OnCustomerReady`、`OnMonsterTransformStart`）放在 `BP_ShiftCustomer` 中，所以“生成的是基类”直接导致这些内容全部丢失。

## 6. 修复

```cpp
// 构造器：先指向 C++ 基类，实际加载蓝图替代
CustomerClass = TSoftClassPtr<AShiftCustomer>(FSoftObjectPath(
    TEXT("/Game/ShiftStore/Blueprints/BP_ShiftCustomer.BP_ShiftCustomer_C")));

// 生成：用蓝图 UClass；找不到时回退 C++ 基类
UClass* SpawnClass = AShiftCustomer::StaticClass();
if (UClass* OverrideClass = CustomerClass.LoadSynchronous())
{
    SpawnClass = OverrideClass;
}
GetWorld()->SpawnActor<AShiftCustomer>(SpawnClass, Location, Rotation, SP);
```

修复后还补上了 `OnCustomerReady()` 的调用，让蓝图在 `Init()` 和 `ApplyCostume()` 之后进行最终外观设置。当前重构版进一步将随机穿搭和衣物清理集中在 C++（`RandomizeOutfit` / `DestroyOutfitMeshes`），但这不改变“必须实例化 BP 子类”的结论。

## 7. 回归验证

| 验证项 | 结果 |
| --- | --- |
| 实例类 | PIE 中为 `BP_ShiftCustomer_C`，不再总是 C++ 基类 |
| 组件 | 8 个衣物组件存在，组件标签 / 随机穿搭依赖可用 |
| 蓝图事件 | `OnCustomerReady` / 怪物显形相关蓝图逻辑可进入执行 |
| 编译 | 修复提交后 C++ 编译通过 |
| 自动化覆盖 | 当前 `ShiftStoreSelfTest` 有多处直接 `SpawnActor<AShiftCustomer>`，不会自动覆盖 BP 子类；需要真实生成路径的集成用例 |

这一块的**测试缺口**需要单独注意：75 项 SelfTest 全通过，不等于蓝图顾客的组件和视觉逻辑都验证过。后续验证应以真实 `TrySpawnNextCustomer()` 生成的 Actor 为准。

## 8. 测试启示

1. **检查对象身份，不只看对象是否存在**：断言实际类名，不只断言 `IsValid`。
2. **真实生成路径优先**：测试里不要全部用 `SpawnActor<C++Base>` 代替游戏中的 `CustomerClass` 生成流程，否则会漏掉蓝图 / 资产问题。
3. **组件级检查**：至少断言衣物组件数量、标签集合和关键事件可执行。
4. **蓝图子类与 Cook 分开测**：编辑器里类正确，不代表打包后类仍在；软引用还需经过 Cook 验证。
5. **“测试通过”要能覆盖你声称的功能**：如果 SelfTest 绕过蓝图，就不能用它证明蓝图服装、显形事件正确。

## 9. AI 参与与验证边界

AI 辅助比对 `SpawnActor` 重载、蓝图资产和 GameMode 构造流程，定位到“模板类型固定为 C++ 基类”的根因；修复在提交 `8bfc097` 中完成，并由后续实际顾客生成流程继续使用。报告中的验证边界明确列出：自动化 SelfTest 未覆盖 BP 顾客，不能把其通过结果当作本问题的完整回归。
