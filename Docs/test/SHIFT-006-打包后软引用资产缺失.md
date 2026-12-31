# SHIFT-006：打包后软引用资产未进入 Cook，顾客外观与怪物变身缺失

| 字段 | 内容 |
| --- | --- |
| 报告编号 | SHIFT-006 |
| 测试对象 | ShiftStore / SHIFT 24（UE 5.8.2，Windows x64，Development 打包） |
| 模块 / 类型 | 发布验收 / Cook 依赖 / 资源加载 |
| 严重程度 | 高（打包版核心外观和变身不完整） |
| 优先级 | P0 |
| 状态 | 已修复；Cook / Stage 清单已核对 |
| 发现时间 | 2026-12-30 |
| 环境 | UE 5.8.2；Win64 Development 打包；目标平台 Windows |
| 触发入口 | 打包版开局，顾客进店 / 怪物显形 |
| 分析方式 | AI 辅助 Cook 日志 / Manifest 对照 + 配置修复 + 重新生成验证 |
| 证据 | [DefaultGame.ini](<C:/Users/15956/Desktop/gameoff/Config/DefaultGame.ini#L109>) · [Packaged Manifest](<C:/Users/15956/Desktop/gameoff/Saved/StagedBuilds/Windows/Manifest_UFSFiles_Win64.txt>) · [ShiftCostumeSubsystem.cpp](<C:/Users/15956/Desktop/gameoff/Source/ShiftStore/Costumes/ShiftCostumeSubsystem.cpp#L16>) |

## 1. 结论摘要

编辑器 PIE 中顾客服装、怪物变身正常，但重新打包后：

- `BP_ShiftCustomer`、`BP_ShiftCostumeDirector` 没有进入 Cook 输出；
- `/Game/Whisper` 的怪物模型、`ABP_Whisper`、`ABP_Unarmed` 等也没有进入 Manifest；
- 运行时只能回退到 C++ `AShiftCustomer`，服装组件、随机穿搭、怪物显形资源缺失，出现“顾客衣服不对 / 变身不完整”的现象。

根因是 Cook 依赖图只追踪地图和硬引用；而项目通过 `TSoftClassPtr`、`TSoftObjectPtr` 和 `costumes.json` 字符串路径延迟加载这些资产，Cooker 看不到它们。

## 2. 复现步骤

1. 导出 Windows 包并检查 Cook 输出 / Manifest。
2. 在 `Saved/Cooked/Windows/ShiftStore/Content/ShiftStore/Blueprints/` 中查找：
   - `BP_ShiftCustomer`
   - `BP_ShiftCostumeDirector`
3. 在 `Manifest_UFSFiles_Win64.txt` 中搜索 `BP_ShiftCustomer`、`Whisper`、`ABP_Unarmed`、`Whisper/SK_Whisper`。
4. 启动打包版，进入夜班等待顾客 / 怪物显形。

**预期结果**：Manifest 含以上蓝图和关键资产，打包版顾客外观、动画和怪物变身与编辑器一致。  
**实际结果**：关键蓝图和资源缺失，`LoadSynchronous()` 返回空或回退到 C++ 基类，顾客缺少衣物 / 动画，怪物变身不完整。

## 3. 影响与严重程度

- **严重程度：高。** 编辑器测试通过但发布包不可用，属于典型的“只在打包版复现”的发布阻断缺陷。
- 直接破坏顾客 + 怪物这条核心玩法线，影响随机穿搭、显形表现、音效 / 材质等多个下游系统。
- 它是“测试环境与交付环境不一致”的典型例子：仅靠编辑器 PIE 无法发现，必须在打包版上验收。

## 4. 定位过程

1. 在编辑器 PIE 中确认 `Costumes.json` 能加载、服装系统正常。
2. 在打包版查看日志，发现 `BP_ShiftCustomer` / `BP_ShiftCostumeDirector` 或 `ABP_Unarmed`、`Whisper` 相关对象加载失败。
3. 对照 Manifest：`BP_ShiftPlayerCharacter`、`BP_ShiftStoreGameMode` 在包内，但 `BP_ShiftCustomer`、`BP_ShiftCostumeDirector` 和相关衣物、Whisper 资产不在。
4. 检查代码引用方式：
   - `CustomerClass` 是 `TSoftClassPtr<AShiftCustomer>`；
   - `DirectorClass` 是 `TSoftClassPtr<UShiftCostumeDirector>`；
   - 服装清单由 JSON 保存的字符串路径运行时加载。
5. 确认 Cooker 只从地图和硬引用追踪，所以这些 soft reference / 字符串引用不在依赖图。
6. 加入 AlwaysCook 目录后重新打包，核对新 Manifest 已包含关键资产。

## 5. 根因

Cook 的依赖发现机制与运行时加载方式不一致：

- 地图硬引用 → 自动 Cook；
- `TSoftClassPtr` → 需要运行时按路径加载，Cooker 不一定追踪；
- JSON 字符串路径 → Cooker 完全看不到；
- 资产存在、编辑器可加载 ≠ 会自动进入发布包。

## 6. 修复

在 `Config/DefaultGame.ini` 的打包设置中添加：

```ini
+DirectoriesToAlwaysCook=(Path="/Game/ShiftStore/Blueprints")
+DirectoriesToAlwaysCook=(Path="/Game/ElesPeople1/_Character")
+DirectoriesToAlwaysCook=(Path="/Game/ElesPeople1/_Clothing")
+DirectoriesToAlwaysCook=(Path="/Game/ElesPeople1/Materials")
+DirectoriesToAlwaysCook=(Path="/Game/Whisper")
```

作用是：

- `/Game/ShiftStore/Blueprints`：保证 `BP_ShiftCustomer`、`BP_ShiftCostumeDirector` 进包；
- `/Game/ElesPeople1/_Character`：身体、骨架、动画蓝图、动画；
- `/Game/ElesPeople1/_Clothing`：8 类衣物；
- `/Game/Whisper`：怪物网格、骨架、动画、材质和贴图。

这条修复的代价是包体变大；更长期的方案是把关键资源改成硬引用、用 DataAsset 汇总，或按实际引用精确配置 NeverCook / AlwaysCook。

## 7. 回归验证

| 验证项 | 结果 |
| --- | --- |
| Cook 输出的 `BP_ShiftCustomer.uasset` | 存在 |
| Manifest 中的 `BP_ShiftCustomer` / `BP_ShiftCostumeDirector` | 均已出现 |
| Manifest 中的 `ABP_Unarmed`、`Whisper/ABP_Whisper`、`Whisper/SK_Whisper` | 均已出现 |
| 打包版运行 | 需继续以实际顾客进店 / 显形验证最终表现 |
| 后续风险 | 新增服装、怪物材质、动画仍需同步维护 AlwaysCook，或改为硬引用 |

**说明**：本次验证已确认资源进入 Cook / Stage；从“资源在包内”到“玩家看到的最终表现完全正确”之间仍建议保留一次打包版人工走查。

## 8. 测试启示

1. **发布验收必须跑打包版**：编辑器 PIE 通过不能代表 Cook 后的资源齐全。
2. **把 Manifest 当测试报告**：对关键类 / 资产建立打包后存在性断言，比如 `BP_ShiftCustomer`、`BP_ShiftCostumeDirector`、`ABP_Whisper`。
3. **区分强引用与隐式引用**：`TSoftClassPtr`、JSON 路径、运行时 `LoadObject` 都是潜在 Cook 盲区。
4. **回退逻辑会掩盖缺陷**：`LoadSynchronous()` 失败后回退 C++ 基类让游戏还能跑，但测试必须监控“是否使用了回退”，否则看不到资源缺失。
5. **测试环境三套口径**：编辑器 PIE、Development 包、Shipping 包都可能不同；至少对开发包和 Shipping 包各做一次启动 / 顾客 / 显形的最小验收。

## 9. AI 参与与验证边界

AI 辅助比对 Cook 日志、Manifest、资产引用路径和项目配置，识别出 soft reference / JSON 字符串引用的 Cook 缺口；修复通过新增 AlwaysCook 配置并重新生成。验证以 Manifest 中关键资产实际存在为准，但未将“清单存在”夸大为“完整人工通关验收”。
