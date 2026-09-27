# 四款共用一个大词典

正式源码只有 `shared/dictionaries/dictionary_zh.json`。EmberGen、GeoGen、IlluGen、
LiquiGen 的安装包使用该文件的相同副本；各软件仍独立安装和卸载。
正式版本保持 1.0.0，已解决节点缩放卡顿的渲染代码保持不变。

## 内容和语境

原四款共有 17,632 条普通词条记录，去重后为 12,384 个英文匹配键；另有 18 个
动态模板。163 个同名匹配键有不同译文，保留为产品覆盖项，没有在合并时改译。
通用值采用现有译文中的多数值，数量相同时按稳定的软件顺序选取。

| 部分 | 用途 |
| --- | --- |
| `translations` | 去重后的通用译文，12,384 条 |
| `templates` | 动态文本模板，18 条 |
| `products.EmberGen` | 82 条普通词条覆盖项 |
| `products.GeoGen` | 6 条普通词条覆盖项 |
| `products.IlluGen` | 58 条普通词条覆盖项 |
| `products.LiquiGen` | 20 条普通词条覆盖项 |

覆盖项仍在同一个 JSON 文件内，不另建小词典。同一个冲突键可能有多款覆盖项，
所以覆盖记录数不等于冲突键数。原有英文匹配键、中文译文和占位符保持不变。

## 加载和维护

启动时读取通用部分，再按当前软件名应用覆盖项，建立现有精确查词、动态模板、
模糊匹配和缓存索引。绘制时不解析文件，也不新增软件判断、定时器或磁盘访问。
解析器保留旧格式支持；用户额外 `_zh.json` 词典仍按文件名顺序加载。
重复的产品名、重复区段、错误类型或格式错误会拒绝整个文件，不提交部分内容。

补词工具统一通过 `tools/formal_dictionary.py` 读写；旧工具请求原来的产品路径时，
写入会转到这一个正式文件。已有译文冲突会拒绝写入。构建暂存和正式安装包从
共同源码取文件；正式暂存不允许重新拆成多个词典。安装时，旧枚举词典移到
用户目录的备份中，避免旧文件再次覆盖新的通用部分，用户自建词典保留。

## 迁移和验证

合并前八个正式文件完整备份在
`shared/build/archive/dictionaries-before-suite-20260927-095443/`，备份验证 SHA-256 后
才写入新文件和移除旧正式文件。迁移报告记录四款原译文遗漏 0、改写 0。

`shared/tests/test_formal_dictionary.py` 核对所有已归档的旧译文和模板，验证共同写入、
覆盖项与冲突回滚；`shared/tests/test_shared_dictionary.cpp` 使用实际 C++ 加载器核对
迁移前后的逐条结果，并检查 JSON 顺序、默认值、模板和无效文件的处理。
暂存、安装清理、诊断载荷拒绝、统一安装器及四款真实启动检查继续保留。

完整统一构建已通过，日志为 `shared/build/audit/shared-dictionary-build-20260927.log`。
部署后四款仅剩随附的 `dictionary_zh.json`，均与共用源码逐字节一致，原程序哈希不变。
四款后台启动成功，词典拒绝数为 0、`atlas_pages=1`；记录分别位于
`shared/build/audit/shared-dictionary-installed-20260927.json` 和
`shared/build/audit/shared-dictionary-live-20260927/verification.json`。
