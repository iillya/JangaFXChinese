# 自动生成的命令名称复核

用户截图确认 IlluGen 将连字符命令 ID 转为空格分隔的标题，同时在快捷键列表和悬停提示中使用该名称。
`_From_parent`、`_From_graph` 等枚举会去掉前导下划线并格式化。匹配器已经支持这些等价形式；此前的主要问题是没有中文译文。

继截图修复后，本轮新增 88 个共享显示名称：导出、时间轴、节点图操作、视口工具、地形尺寸/分辨率、诊断工具，以及 Inherited / Reference。
人工译文保存在 `tools/review_shortcut_display.py`；脚本仅在当前产品的原生字符串中确认 ID 存在后写入现有共享正式词典。

## 检查范围

按明确列出的常见操作前缀（toggle、set、select、open、export 等）检查源命令 ID：

| 产品 | 检查数量 | 缺少对应显示译文 |
| --- | ---: | ---: |
| EmberGen | 60 | 0 |
| GeoGen | 102 | 0 |
| IlluGen | 89 | 0 |
| LiquiGen | 64 | 0 |

另人工审查并补入 switch、fit、search、align、convert、swap、randomize、spline 等名称。
源列表及结果在 `shared/build/coverage-audit/command-coverage-check.json`。
这是明确命令类别的源文本覆盖检查，不能等同于枚举所有运行时注册表或逐页面实机验证。

本轮重新扫描参数显示指令、安装预设名称，`confirmed_missing.json` 均为空。
大量未分类二进制候选仍存在，其中包含内部库、着色器、类型、状态与字段，不能计作缺失 UI 数量。

## 回归与交付

`shared/tests/test_matching.cpp` 增加截图标签用例，验证前导下划线、下划线/连字符、空格标题可匹配同一译文。
匹配测试通过。代码测试仅验证匹配器，不宣称验证了宿主的全部绘制路径。
本轮没有更改运行时绘制 Hook。正式版号保持 1.0.0。
