"""Generate clean Windows launcher files, bilingual README.txt, and third-party license notices."""
from __future__ import annotations

import argparse
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]

STALE_FILES = (
    '启动正常场景.cmd',
    '启动异常场景.cmd',
    '操作说明.txt',
    'README-v0.3.txt',
    'README-InputHotfix.txt',
)

PLAY_CMD = (
    '@echo off\r\n'
    'cd /d "%~dp0"\r\n'
    'start "" "%~dp0ShiftStore.exe" /Game/ShiftStore/Maps/Normal -fullscreen -ForceRes -ResX=1920 -ResY=1080\r\n'
)

README_TEXT = """SHIFT / 24 - v1.0.2 (GitHub Game Off 2026)
==========================================

[Quick Start]
1. Extract the ENTIRE ZIP archive into a folder before playing (keep ShiftStore.exe, Engine/, ShiftStore/, and Licenses/ together). Do not launch the game directly from inside a ZIP preview window.
2. Double-click `ShiftStore.exe` (windowed/default) or `Play-SHIFT-24.cmd` (1920x1080 fullscreen).
3. If Windows asks for Microsoft Visual C++ Runtime, run `Engine/Extras/Redist/en-us/vc_redist.x64.exe`.

[Language Selection]
- Supported languages: 1 English / 2 日本語 / 3 繁體中文 / 4 简体中文
- Both the startup language screen and the Title screen Language popup (`L` or the Language button) support:
  - Mouse click on any language
  - `Up` / `Down` (or `W` / `S`) + `Enter` / `Space`
  - Number keys `1` - `4` directly (`Esc` closes the Title language popup without changing language)

[Core Controls]
- W / A / S / D : Move
- Left / Right Shift : Sprint (uses stamina)
- Mouse (or Arrow Keys) : Look
- E / Left Mouse Button : Interact / Pick up / Hold for chores / Checkout / Shrine offering / Struggle free
- Tab : Pull out or put away your Pocket Shift Note (1/2/3 progressive rules per night)
- R : Refuse service to an abnormal visitor (or retry current night on Game Over)
- Q : Open / Close Yin-Yang Eye (or Reality Snap stun during chase)
- F / Right Mouse Button : Throw held item (stuns pursuing entity)
- G : Drop held item
- V : Cycle guided chore target
- Space / Enter : Start New Game (or Advance Title / Night Intro / Dawn screens)
- C (on Title screen) : Continue saved game (when a dawn checkpoint exists)
- Esc : Pause menu & Mouse Sensitivity (0.10x - 3.00x)
- Alt + F4 : Quit

[What Changed in v1.0.2]
- Added full keyboard focus & navigation (`Up`/`Down`/`W`/`S`, `1`-`4`, `Enter`/`Space`, `Esc`) to the UMG Language Popup and Title menu (`L` for language, `C` to continue).
- Kept the v1.0.1 fix restoring startup language-screen input and gameplay Enhanced Input setup in normal packaged runs.
- Replaced Chinese-named `.cmd` scripts and stale `README-v0.3.txt` with `Play-SHIFT-24.cmd` and this bilingual `README.txt`.

----------------------------------------------------------------------
[简体中文说明]
1. 请先将整个 ZIP 压缩包完整解压到同一目录（保留 ShiftStore.exe、Engine/、ShiftStore/、Licenses/ 等全部子目录），不要直接在压缩包预览窗口中双击运行。
2. 双击 `ShiftStore.exe`（默认窗口）或 `Play-SHIFT-24.cmd`（1920x1080 全屏）即可开始游玩。
3. 启动语言选择页与标题页 `L` / 语言弹窗均支持鼠标点击、上下方向键（或 `W`/`S`）+ `Enter`/`Space`，以及数字键 `1`–`4` 直接切换。
4. 标题页按 `Space`/`E`/`Enter` 或点击开始新游戏，有天亮存档时按 `C` 继续；局内 `WASD` 移动、`Shift` 冲刺、`E`/左键交互、`Tab` 查守则、`R` 拒单、`Q` 开阴阳眼、`F`/右键投掷、`G` 放下、`V` 切换任务、`Esc` 暂停与调灵敏度。
5. v1.0.2 补全了标题页与 UMG 语言弹窗的键盘焦点与快捷键操作，延续 v1.0.1 对启动语言输入与玩法输入映射的修复，并统一使用 `Play-SHIFT-24.cmd` 与本双语 `README.txt`。
"""


def write_launchers(out_dir: Path) -> None:
    out_dir.mkdir(exist_ok=True, parents=True)

    for stale_name in STALE_FILES:
        stale_path = out_dir / stale_name
        if stale_path.is_file():
            stale_path.unlink()

    licenses = out_dir / 'Licenses'
    licenses.mkdir(exist_ok=True)
    shutil.copy2(ROOT / 'SourceArt/Fonts/LICENSE', licenses / 'Noto-SIL-OFL-1.1.txt')
    shutil.copy2(ROOT / 'THIRD_PARTY_NOTICES.md', licenses / 'THIRD_PARTY_NOTICES.md')

    (out_dir / 'Play-SHIFT-24.cmd').write_bytes(PLAY_CMD.encode('ascii'))
    (out_dir / 'README.txt').write_text(README_TEXT, encoding='utf-8')
    print('LAUNCHERS_READY', out_dir)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        '--out',
        type=Path,
        default=ROOT / 'Builds/Windows',
        help='Target staged Windows output directory (default: Builds/Windows)',
    )
    args = parser.parse_args()
    write_launchers(args.out)


if __name__ == '__main__':
    main()
