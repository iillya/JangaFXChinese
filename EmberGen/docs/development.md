# 开发与验证

本次正式发布的审查与验证结论见 [v1.0.0 发布审查](../../docs/release_audit_v1.0.0.md)。

## 结构

- `source/core/`：启动器、显示 Hook、初始化和可选诊断。
- 仓库 `shared/text/`：四款共用词典解析、动态文本匹配、中文换行、排版与字形缓存。
- 仓库 `shared/dictionaries/dictionary_zh.json`：唯一正式词典，保留原有全部人工译文。
- `source/ui/`：EmberGen 菜单 ABI 的薄适配器；按钮、快捷键和设置窗口共用仓库 `shared/ui/`。
- `source/compatibility/`：自动入口定位、指令指纹及依赖校验。`hook_profiles.h` 由已审查宿主生成，不应手改。
- `source/installer/`：安装器脚本、目录校验、载荷清单和可恢复的 `.ember` 工程关联。
- `source/tools/`：构建、提取、分析、词典审查和指纹生成工具。`reviewed_ui.tsv` 是人工翻译来源记录，必须保留。
- `source/tests/`：回归测试与明确命名的运行脚本，不再使用含义不明的 `test.bat`。
- `source/third_party/detours/`：第三方 Hook 库及许可证，保留上游文件名。
- `build/out/`：当前构建；`build/obj/`、`build/tests/`、`build/inno/`：可再生成的中间文件及验证输出。
- `build/analysis/`：翻译来源清单及审查记录，包含 TSV 索引依赖的旧版清单，不能当普通缓存整目录删除。
- `dist/`：可分发安装包。

源码不再使用仅差一个字母的 `translation` / `translations` 目录。
安装后的 `ChineseLauncher/translations` 是既有运行时路径，由仓库 `shared/dictionaries` 打包生成，
不要把构建副本当成第二份词典源码编辑。根目录 `build.bat` 是唯一面向用户的构建入口；
内部脚本分别命名为 `build_runtime.bat` 和 `build_installer.bat`，避免同名歧义。

## 构建

正式版本固定为 **1.0.0**。只有用户明确要求时才能更改版本号；补词、修复、重新构建和打包均不自动增加版本号。
安装包版本由 `source/installer/package_installer.py` 的 `--version` 默认值统一提供。
正式打包同时写入 `dist/README.md`、`release-manifest.json` 和 `SHA256SUMS.txt`；
发行说明仅包含用户部分，清单不包含本机路径。
安装包使用 `source/installer/EmberGen.ico`，直接提取自 EmberGen 1.2.12 主程序的第一个图标组，
保留原始 256 × 256 / 32 位图像。快捷方式和卸载列表直接引用安装目录中的原程序图标。

需要 Visual Studio 2022 C++ Build Tools、Python 3 和 Inno Setup 7。
运行根目录 `build.bat`。源码指纹生成另外需要 Capstone；用户运行补丁不需要这些工具。

运行中的 DLL 不能直接覆盖，可设置 `EMBERGEN_BUILD_OUT` 为项目内的独立输出目录，运行
`source/tools/build_runtime.bat --runtime-only`，再用 `source/installer/package_installer.py --runtime-dir <输出目录>` 打包。
安装器只收录明确列出的载荷。不要把开发捕获记录直接打包成正式词典。

## 验证

- `source/tests/run_localization_tests.bat`：真实词典、动态占位符、中文断行、片段生命周期和有限缓存。
- `source/tests/run_menu_tests.bat`：临时窗口中的快捷键、设置资源、保存和重复按键处理。
- `source/tests/run_launcher_tests.bat`：先构建正式运行库，再验证挂起子进程加载；向主线程保持挂起的真实宿主加载 DLL，检查词典、字体、Hook 和成功通知。测试结束仅终止自己的子进程，不打开软件界面；日志隔离在 `build/tests/startup-profile`。
- `source/tests/run_compatibility_tests.bat`：本机宿主匹配、内存重排样本、重复入口、指令变化及错误调用关系。
- `python source/tools/audit_dictionary.py`：词典重复、冲突、空白与占位符检查。
- `python source/tests/test_release_package.py`：正式载荷、诊断程序拒绝规则和仅含动态模板的真实宿主挂起加载。
- 测试安装包构建后运行 `python source/tests/test_file_association.py`：在私有 HKCU 测试子树验证关联、升级、恢复、取消关联、保留后续用户选择，以及中文/空格路径引号。
- `python source/installer/package_installer.py --test-mode --runtime-dir <输出目录>` 后运行
  `python source/tests/test_installer_lifecycle.py`：隔离目录安装、升级、载荷哈希、旧官方词典备份、用户词典保留、卸载以及原宿主保留。

兼容层只在启动扫描一次可执行节。完整函数指纹保留 ABI、结构成员位移、内部跳转和常量，
只屏蔽 RIP 地址和外部跳转位移；唯一匹配后继续检查已知函数依赖。
它能接受相同指令结构的地址重排，但不能保证编译器变化或所有 JUI 结构改动均兼容。
1.2.12 已用原有指纹通过真实启动验证，不要把模拟重排测试当成其他发行版的实测。

## 性能与诊断

普通模式不捕获文字、不逐字扫描缺失字形、不记录字体创建日志；精确翻译用不可变
string_view 索引查找，避免每次绘制创建英文字符串。诊断计数只在有限捕获窗口启用。
中文排版按字体、字号、宽度和译文缓存；每个渲染线程最多 256 项，计入预算的排版存储最多 1 MiB，
另有少量哈希桶开销。字体请求命中时保留缓存，仅新字体注册时淘汰该字体的条目。
短句先整体测宽，超宽段落只生成一次 UTF-8 边界表；动态模板按首字节和最短固定长度过滤。
缓存淘汰不影响已返回片段，因为片段恢复为正式词典内的永久地址。
回放测试验证同一提示请求 100,000 次只排版一次；这不等于整机 CPU/GPU 性能提升百分比。

替换字体的缓存名称按实际字体数据归并：Roboto Medium 和 RobotoMono Medium 均已使用
同一份雅黑常规字体，因此使用相同的私有缓存键；两种 Bold 同样归并到独立粗体键。
已验证的宿主 `font_init` 按名称和整数请求字号，在当前 renderer 的注册表内复用字体。
字号、粗细、renderer 仍独立；自定义字体和未替换字体沿用原名称。没有增加 Hook、
改写原生结构或缓存跨生命周期的字体指针。字号、字体字节、栅格化精度和词典均未改变。
原来两种名称在同字号使用相同字形时，可共用首次生成结果；首次看到的新字形仍需生成。
默认启用；`EMBERGEN_CHINESE_SHARE_FONTS=0` 可回退旧名称策略，兼容日志记录当前开关。
宿主缩放可能使用已注册字体的名称请求新字号；识别逻辑同时接受原 Roboto 名称和插件的
常规/粗体私有名称，保证后续字号继续使用中文字体数据及按需生成。测试覆盖该名称回传路径。
后台测试映射宿主但不执行其入口，调用完整指纹匹配的字体缓存命中分支，验证共享、
粗细隔离、相邻字号隔离及不同 renderer 隔离。缓存复用成立不等于已测得实际 FPS 提升。

在启动器的进程环境设置 `EMBERGEN_CHINESE_DIAGNOSTICS=1` 可开启启动阶段文字捕获。
日志写入 `%LOCALAPPDATA%/EmberGenChinese/logs`，捕获最多 4,096 个不同文本，
最多等待首个绘制调用 120 秒，随后捕获 15 秒；结束后停止计数和缺字扫描，释放捕获文本。
捕获内容可能包含当前界面上的工程名称或路径，按需提供。
启动、兼容和菜单状态分别写入 `startup-PID.txt`、`compatibility-PID.txt`、`native-menu-PID.txt`。
旧版共用名称的日志可能仍留在目录中；查看本次结果时应对应进程 ID。
文字捕获日志仍使用固定名称，多个实例同时捕获时应及时保存所需结果。

性能采样需要同时满足编译时 `EMBERGEN_PROFILE_BUILD=1` 和启动时 `EMBERGEN_CHINESE_PROFILE=1`。
诊断构建的启动器会为自己的子进程自动启用采样，不修改系统环境变量；直接打开诊断启动器即可，
无需全局快捷键、另开采集软件或分阶段回复。普通构建的启动器不设置这些变量。
诊断构建必须指定单独的 `EMBERGEN_BUILD_OUT`，并只运行 `source/tools/build_runtime.bat --runtime-only`；
打包器会分别检查 DLL 和启动器中的诊断标记，拒绝收录任一诊断构建。正式版即使继承性能环境变量，也不会计时或采样。
采样最多 300 秒，按进程 ID 写 CSV，并互斥关闭文字捕获，避免采样被缺字扫描和捕获锁干扰。
菜单回调间隔仅是 UI 活动代理，不能当作实际 GPU 呈现帧率；嵌套 Hook 的累计时间不能直接相加。

诊断启动器还会在恢复自己的 EmberGen 子进程前，后台启动同目录的 `PresentMon.exe`，
仅采集该 PID，300 秒后或进程退出后停止。无需快捷键，不申请提权，不停止其他 ETW 会话。
采集器缺失或启动失败不阻止插件启动；启动成功也不代表一定取得有效呈现或 GPU 指标。
构建诊断版需要 `build/benchmark/tools/PresentMon-2.6.0-x64.exe`；正式安装包不包含该工具。

日志目录中的 `presents-PID.csv` 保存实际呈现记录，`spans-PID.csv` 保存插件调用的 QPC 时间线，
`performance-PID.csv` 保存每秒聚合与进程 CPU，`presentmon-PID.log` 和 `frame-capture-PID.txt`
记录采集器状态。跨度队列最多 16,384 项，渲染线程只尝试入队，锁忙或队列满时丢样并计数，
不等待写盘；后台每 100 毫秒排空，最多写入 1,000,000 条跨度。
结束时 `trace-status-PID.txt` 记录写入、丢样和超预算计数。诊断本身仍有开销。

正常使用诊断版后，可生成关联报告：

```powershell
python source/tools/summarize_slow_frames.py --pid 进程号 --output build/analysis/performance/slow-进程号.json
```

工具同时输出 JSON 和 Markdown，按同一交换链相邻 `CPUStartQPC` 划分帧区间，
将超过 33.333 毫秒且超过最近最多 60 帧中位数两倍的区间列为慢帧候选。
启动、空闲、失焦和限帧也可能产生候选，因此不能自动认定为卡顿。
高频调用的 1/64 抽样跨度只报告实际观测值，不在单帧内乘以 64；同线程同事件重叠跨度取并集。
CPU/GPU 数据缺失时标明不可用，ETW 丢事件和采集器警告会保留在报告中。
真实呈现仍须在正常使用时验证，挂起启动测试或无界面采集器测试不能代替这一步。

统计分为词典/动态模板查询、原文转换、译文转换、字形查找与生成、原生换行、
中文排版计划、字体初始化、附加按钮。高频文字与字形调用按 1/64 抽样计时，
字体/排版/按钮全量计时；抽样最大值不代表所有调用的真实峰值。
字形统计需要可选字形 Hook 成功安装，包含缓存命中，不能将调用次数视为生成数量。
诊断构建还可通过已校验的字形创建入口区分 `glyph_new`（实际字形数组增长）和
`glyph_existing_index`（复用索引或未生成返回），两项全量计时。它们包含在外层字形/文字转换内，
不可相加。`glyph_build_profile_available=0` 表示入口未安装，汇总工具不会把零值解读为没有生成开销。
这个额外入口不进入正式构建，且不能追溯拆分旧日志。单次生成包含分配、栅格化及图集写入，
不代表独立 GPU 时间。
普通构建中所有统计接口都是空操作，诊断 DLL 仅输出到单独的构建目录。
`glyph_lookup_profile_available=0` 表示未安装实验字形查询 Hook，汇总时不把该项当成零开销。
它与诊断专用的字形创建入口独立；后者可在官方预生成路径下继续记录真实新字形生成。

后台 CSV 可在采样过程中汇总；示例：

```powershell
python source/tools/summarize_performance.py "$env:LOCALAPPDATA/EmberGenChinese/logs/performance-进程号.csv" --start 10 --end 90 --output build/analysis/performance/breakdown.json
```

报告使用实际经过时间，分项是包含原生子调用的墙钟时间，不能相加当成插件额外 CPU。
进程 CPU/内存属于整个 EmberGen，不能归到插件。没有原版同场景对照时不报告额外 CPU 百分比或 FPS 损失。

仓库 `shared/text/render_cache.h` 为四款绘制热路径提供固定容量缓存：256 项短文本查询结果，
同时缓存命中、动态模板生成结果及无译文结果；键和动态结果持有自己的字节，避免宿主复用输入缓冲造成错译。
另有 16 项长文本缓存，源文本上限 16 KiB、总存储预算 64 KiB；缓存命中和未命中，避免提示反复归一化。
超过长度上限仍走完整查询。动态缓存结果在进入原生绘制前复制到调用帧，避免嵌套调用覆盖其字节。
词典在运行期间只读，语言开关关闭时绕过查询缓存。
字形 Hook 另有 256 项字形缓存，只在同一外层文字转换内复用原生返回的指针，转换结束后逻辑失效，
新字体注册会令其失效；经完整指纹校验、仅返回现有字体的缓存命中保留转换内的缓存。
不持有跨帧字形、不写入原生字体数据、不更改字号。
字形缓存依赖已有完整指纹校验的可选 Hook，没有新增私有接口。
诊断 CSV 中 `translation_cache_hits` 和 `glyph_cache_hits` 记录避免的重复工作，普通构建无计数。

默认启用按需 ASCII 字形，与字体共享同时使用。每个新字号不再批量预生成 95 个常用字符，
真正显示的中英文、数字和符号仍交给原生字形生成及图集缓存处理。
`EMBERGEN_CHINESE_LAZY_GLYPHS=0` 可恢复官方批量预生成，便于同构建对照。
2026-09-25 实测的官方预生成版本（PID 40416）在约 46 秒活动区间中，
字体初始化累计 381.5 毫秒；此前按需版本（PID 35516）约 50 秒区间为 7.8 毫秒。
两次工作负载未严格一致，不能据此声称 FPS 提升；但数据明确显示中文字体的批量预生成
带来大量额外新字形工作，因此撤销该默认策略。保留字体共享，减少相同字体的重复生成。
只有经过完整指纹校验的字体初始化调用点才会跳过预填充；实际文字请求仍交给原生字形生成。
不匹配或可选 Hook 安装失败时保留基础翻译。它会把部分初始化工作推迟至首次绘制，
不能仅用初始化耗时降低推断整体流畅度；首次中文生成仍然有成本，须结合实际画面验证。
须检查首次及重复缩放，以及中英文字母、数字、标点是否完整。既往测量及局限见
[性能复审记录](performance-audit-2026-09-25.md)。

启动错误码：1 基础接口不匹配，3/4/5 Hook 事务失败，6 初始化异常，7 Windows 字体目录不可用，
8 字体缺失，9 没有有效词典。启动器接收失败事件后立即报告，不必等满 30 秒。

字典生成所用的静态清单仍来自已审查的 1.2.10；升级软件后不要直接覆盖原清单再复用 TSV 索引。
新增版本的词典提取应独立保存并审查，兼容扫描与词条提取是两个不同步骤。

例如本机 1.2.12 的提取命令：

```powershell
python source/tools/inspect_host.py --output-dir build/analysis/1.2.12
python source/tools/extract_ui_inventory.py --inventory-dir build/analysis/1.2.12
python source/tools/analyze_host.py --inventory-dir build/analysis/1.2.12 text
python source/tools/analyze_host.py --inventory-dir build/analysis/1.2.12 menu
python source/tools/analyze_host.py --inventory-dir build/analysis/1.2.12 disassemble 3c60d0
```

提取工具会拒绝覆盖不同宿主版本的旧清单，也会拒绝使用与当前 EXE 哈希不符的偏移。
2026-09-25 再次审查后新增 26 条人工翻译（1 条激活错误、25 条捕获的界面文案），
正式词典共 3,980 条不同英文键。没有收录内部函数名、日志模板、截断前缀和排版产生的单词碎片。
逐条记录见 `build/analysis/1.2.12/dictionary-review.json`；网络新闻更新仍可能带来新文案。

随后扫描 `presets_1_1_0` 的 75 个预设，补入 155 条人工翻译的注释和自定义节点名称，
正式词典累计 4,135 条不同英文键。初筛的 156 条中有 1 条搜索标签组合，复核后排除。
来源和译文记录见 `build/analysis/presets-1.1.0-review.json`。预设原文件保持不变。
