# 优化内容
- 针对 UI 进行重构，采用 C++ 基类 + WBP 实现可供设计师进行自由设计的 UI 模块
- 优化输入系统，改为 EnhancedInput 输入，新增手柄输入
- 新增怪物/玩家/顾客建模，并处理bug
- Unlua热更
- 新增存档部分
- 加入logo动画，优化Title界面
- 加入开场剧情
- 重设计 UI 版面，使其更符合直觉
- 使用 Lut 贴图对游戏画面后处理
  
## 具体改动
- ../source 文件夹中新增 UI 文件夹，存放 UI 实现相关代码
- 修改 ShiftPlayerCotroller.h/.cpp 等一系列代码

## 后续优化方向
- 剧情