# JangaFX 中文显示项目

为 EmberGen、GeoGen、IlluGen 和 LiquiGen 提供纯显示层中文翻译。补丁通过独立启动器加载，不修改软件主程序、预设或工程文件。工程继续使用原来的格式；安装时可选择将双击打开工程关联到中文版，卸载时会恢复仍由补丁管理的原关联。

当前正式版：**v1.0.0**。[下载安装包](https://github.com/iillya/JangaFX/releases/tag/v1.0.0)。[发布审查记录](docs/release_audit_v1.0.0.md)包含本次修复、验证结果与兼容范围。

最新[四款词典来源复核](docs/ui_coverage_audit_2026-09-26.md)记录了本轮补入的 640 个产品内匹配项、来源范围和仍需运行时确认的内容；不能用词典无空白译文代表全部界面覆盖。

| 软件 | 本机工程格式 | 当前状态 |
| --- | --- | --- |
| [EmberGen](EmberGen/README.md) | `.ember` | v1.0.0 安装包和本机运行验证完成；词典持续补全 |
| [GeoGen](GeoGen/README.md) | `.geogen` | v1.0.0 安装包和本机运行验证完成；词典持续补全 |
| [IlluGen](IlluGen/README.md) | `.illugen` | v1.0.0 安装包和本机运行验证完成；词典持续补全 |
| [LiquiGen](LiquiGen/README.md) | `.liquigen` | v1.0.0 安装包和本机运行验证完成；词典持续补全 |

推荐使用统一安装包 **`dist/JangaFXChinese-v1.0.0-Setup.exe`**，一份下载包含四款。安装时勾选产品，确认各软件的原目录（目录内应有该软件的 `.exe`）；已检测到的软件自动勾选，自定义位置可浏览选择。完成后从“软件名 中文版”快捷方式启动。四款仍分别维护卸载和工程关联，互不覆盖。默认英文入口仍可正常使用。Windows 如果已通过“打开方式”锁定某个默认应用，可能需要手动把工程格式的默认应用改为中文版启动器。详见 [安装说明](docs/install_suite.md)。

GeoGen、IlluGen、LiquiGen 使用共用的 JUI 文字 Hook 和各自词典。已在本机安装版本上验证首页、部分预设工程、中文字体、启动器与安装/卸载；当前提取结果中确认的缺失界面文本、节点参数提示及预设名称已人工翻译并打包，复查范围见 [词典审查记录](docs/dictionary_review_2026-09-26.md)。运行时按可重定位的代码签名扫描原程序，只在文字函数唯一匹配、嵌入字体名称和结构通过校验时安装基础 Hook；长文本和换行 Hook 各自独立校验。软件更新若改变私有接口，相关功能可能停用，原版入口不受影响。检查结果记录在 `%LOCALAPPDATA%\JangaFXChinese\软件名\logs` 的 `compatibility-进程号.txt`。动态生成的文字及未覆盖的界面仍可能显示英文；词典翻译不会影响工程内部节点 ID、参数值或文件内容。

四款现已共用查词规则、缓存策略和字体优化策略：精确匹配优先，然后处理大小写、空白和名称分隔符差异，动态模板优先于拼写相似匹配。模糊匹配复用既有人工中文译文，相似度必须高于 90%，并保留数字、正负号及启用/禁用、方向等关键区别；有歧义时保持原文。字体优化包含同字重共享字体、按需生成字符、单次转换内字形复用、重复字号设置跳过和相邻轮廓复用；底层函数分别校验，更新后不符合签名的优化自动停用。详见 [统一与验证记录](docs/unified_runtime_2026-09-26.md)。这些变化只影响显示，词条译文、工程格式与正式版号保持不变。四款共用中英切换与蓝色署名按钮，默认 F3 切换，右键中/英设置快捷键；语言偏好按软件独立保存。

源码与词典分别放在每款产品的 `source` 下，四款共用的文字处理、匹配缓存和字体优化分别放在 `shared/text`、`shared/runtime`，每款正式词典统一为 `source/dictionaries/dictionary_zh.json`，公共译文已合入各软件。按钮与快捷键放在 `shared/ui`。`*.candidate.json` 是从 EmberGen 既有人工译文得出的待审候选，不直接进入安装包；正式加载的词典均以 `_zh.json` 结尾。`build` 保存可再生成的诊断与编译文件，根 `dist` 保存统一安装包，各产品 `dist` 是内含独立包的构建暂存。运行 `build.bat` 或 `build_all.bat` 构建全部四款和统一包；它会验证当前安装版本的文字签名和字体资源，但不会重写人工词典或兼容性签名。只重建 EmberGen 可运行 `build.bat EmberGen`；已有四款合格产物时可运行 `build.bat --package-only` 只打统一包。分析新版宿主时，再单独运行 `tools/scan_products.py`、`tools/generate_sibling_profiles.py` 等维护工具，并复核私有接口后提交新签名。日常构建需要本机安装的对应软件、Visual Studio Build Tools、Python 及 Inno Setup；新版宿主分析还需要 Capstone。

按钮统一与词典合并的验证记录见 [本轮更新](docs/buttons_and_dictionary_2026-09-26.md)。

统一安装包的设计与验证见 [安装包整合记录](docs/unified_installer_2026-09-26.md)。
