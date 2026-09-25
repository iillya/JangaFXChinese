# JangaFX 中文显示项目

为 EmberGen、GeoGen、IlluGen 和 LiquiGen 提供纯显示层中文翻译。补丁通过独立启动器加载，不修改软件主程序、预设或工程文件。工程继续使用原来的格式；安装时可选择将双击打开工程关联到中文版，卸载时会恢复仍由补丁管理的原关联。

| 软件 | 本机工程格式 | 当前状态 |
| --- | --- | --- |
| [EmberGen](EmberGen/README.md) | `.ember` | v1.0.0 安装包和运行验证完成 |
| [GeoGen](GeoGen/README.md) | `.geogen` | v1.0.0 已构建并安装；当前版本节点与界面词典已人工复核 |
| [IlluGen](IlluGen/README.md) | `.illugen` | v1.0.0 已构建并安装；当前版本节点与界面词典已人工复核 |
| [LiquiGen](LiquiGen/README.md) | `.liquigen` | v1.0.0 已构建并安装；当前版本节点与界面词典已人工复核 |

安装时选择对应软件的原安装目录（目录内应有该软件的 `.exe`），再从“软件名 中文版”快捷方式启动。四款软件各自安装与卸载，互不覆盖。默认英文入口仍可正常使用。Windows 如果已通过“打开方式”锁定某个默认应用，可能需要手动把工程格式的默认应用改为中文版启动器。

GeoGen、IlluGen、LiquiGen 使用共用的 JUI 文字 Hook 和各自词典。已在本机安装版本上验证首页、预设工程、中文字体、启动器与安装/卸载，并人工复核当前版本可提取的节点名称、参数说明及主要界面文字。与 EmberGen 相同，运行时按可重定位的代码签名扫描原程序，只在文字函数唯一匹配、嵌入字体名称和结构通过校验时安装 Hook；软件更新若改变这些私有接口，中文版会停止本次启动，原版入口不受影响。失败原因记录在 `%LOCALAPPDATA%\JangaFXChinese\软件名\logs` 的 `compatibility-进程号.txt`。动态生成的文字及未覆盖的界面仍可能显示英文；词典翻译不会影响工程内部节点 ID、参数值或文件内容。

源码与词典分别放在每款产品的 `source` 下，三款新产品的共用运行时及词典放在 `shared`。`*.candidate.json` 是从 EmberGen 既有人工译文得出的待审候选，不直接进入安装包；正式加载的词典均以 `_zh.json` 结尾。`build` 保存可再生成的诊断与编译文件，`dist` 保存安装包。构建全部四款可运行 `build_all.bat`；它会验证当前安装版本的文字签名和字体资源，但不会重写人工词典或兼容性签名。只重建 EmberGen 可运行 `build.bat`。分析新版宿主时，再单独运行 `tools/scan_products.py`、`tools/generate_sibling_profiles.py` 等维护工具，并复核私有接口后提交新签名。日常构建需要本机安装的对应软件、Visual Studio Build Tools、Python 及 Inno Setup；新版宿主分析还需要 Capstone。
