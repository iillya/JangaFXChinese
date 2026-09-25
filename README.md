# JangaFX 中文显示项目

本仓库维护同一安装目录下四款 JangaFX 软件的中文显示工作。每款软件单独保存词典、宿主指纹和发行结果；三款新产品的共用候选译文集中放在 `shared/dictionaries`。原程序及工程文件不参与构建。

| 软件 | 本机工程格式 | 当前状态 |
| --- | --- | --- |
| [EmberGen](EmberGen/README.md) | `.ember` | v1.0.0 安装包和运行验证完成 |
| [GeoGen](GeoGen/README.md) | `.geogen` | 宿主与词条清单、既有人工译文迁移完成；运行时待适配 |
| [IlluGen](IlluGen/README.md) | `.illugen` | 宿主与词条清单、既有人工译文迁移完成；运行时待适配 |
| [LiquiGen](LiquiGen/README.md) | `.liquigen` | 宿主与词条清单、既有人工译文迁移完成；运行时待适配 |

`build.bat` 当前构建已经验证的 EmberGen 产品。正式安装包位于 `EmberGen/dist`。各产品自己的 `source` 保存专属词典；`shared/dictionaries` 保存三款新产品确实共有、且沿用 EmberGen 人工审核译文的候选词条。相同英文原文不一定在不同上下文含义相同，因此迁移词条仍需各产品审查。

`shared/dictionaries/dictionary_common_zh.json` 收录本次直接核对英文原文后人工翻译的通用 UI 项。`*.candidate.json` 是 EmberGen 人工译文按相同英文原文迁移的待审查候选，不属于运行时加载词典，也不会进入安装包。

三款新产品的静态文本、PE 清单和函数定位记录分别放在各自 `build/analysis`，与安装程序的 SHA-256 一一对应。这些可生成的原始清单不纳入 Git；本机程序版本未变化时运行 `python tools/scan_products.py` 可重建。它们与 EmberGen 当前显示 Hook 的函数指纹不一致，尚无安全的运行时入口，不能把 EmberGen DLL 装进其他软件。新增适配需要分别验证文字转换、字体、菜单与工程启动，再打包部署。
