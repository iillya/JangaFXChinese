"""Apply the complete remaining-label review for the installed product snapshots.

Translations below are manually written. Native parameter-definition directives
are read only to extract their visible text; directive names and parameter IDs
are never translated. Existing formal translations are retained.
"""

import hashlib
import json
import re
from pathlib import Path
from extract_project_strings import strings as project_strings
from reviewed_native_help import REVIEWED as NATIVE_HELP

ROOT = Path(__file__).resolve().parents[1]
PRODUCTS = ("EmberGen", "GeoGen", "IlluGen", "LiquiGen")
DIRECTIVE = re.compile(
    r"^#(?:attention|info|locked)\s+\S+\s+(.+)$|"
    r"^#(?:text|label|warning)\s+(.+)$", re.S)
FORMAT = re.compile(r"(?<![0-9])(?:%%|%[-+ #0.123456789]*[diuxXofFeEgGsqv])")


def visible_sources(product):
    analysis = ROOT / product / "build/analysis"
    if product == "EmberGen":
        analysis /= "1.2.12"
    host = json.loads((analysis / "host.json").read_text(encoding="utf-8"))
    if hashlib.sha256(Path(host["host"]).read_bytes()).hexdigest() != host["sha256"]:
        raise ValueError(f"{product}: installed binary differs from the reviewed inventory")
    sources = set()
    native = json.loads((analysis / "odin-strings.json").read_text(encoding="utf-8"))
    cstrings = analysis / "native-cstrings.json"
    if cstrings.is_file():
        native += json.loads(cstrings.read_text(encoding="utf-8"))
    for item in native:
        source = item["text"]
        sources.add(source)
        match = DIRECTIVE.match(source)
        if match:
            sources.add(match.group(1) or match.group(2))
    installed = Path(host["host"]).parent
    auxiliary = list(installed.rglob("*.node_preset")) + list(installed.glob("*presets.config"))
    for path in auxiliary:
        sources.update(project_strings(path))
    projects = ROOT / product / "build/analysis/project-strings.json"
    if projects.is_file():
        sources.update(item["text"] for item in json.loads(
            projects.read_text(encoding="utf-8"))["strings"])
    for original, variants in EXPANDED_FORMATS.items():
        if original in sources:
            sources.update(variants)
    return sources


# Labels, tooltips, notices and user-facing file/export diagnostics. Rendering
# task names, shader source, serialized identifiers and compiler type names are
# excluded from this batch.
REVIEWED = {
    "Chebyshev": "切比雪夫",
    "Perlin": "柏林噪声",
    "Voronoi": "沃罗诺伊",
    "Ultra": "极高",
    "Billow": "波纹噪声",
    "Exponential": "指数",
    "Cartesian/Polar": "笛卡尔／极坐标",
    "Slash": "斜线",
    "Scharr": "Scharr 算子",
    "Sobel": "Sobel 算子",
    "Follow the tutorial at https://jangafx.com/insights/curl-noise": "教程地址：https://jangafx.com/insights/curl-noise",
    "Coordinates distribution": "坐标分布",
    "Ramp Up": "上升斜坡",
    "Ramp up": "上升斜坡",
    "Ramp Up Smooth": "平滑上升斜坡",
    "Ramp Fast Rising": "快速上升斜坡",
    "Ramp Slow Rising": "缓慢上升斜坡",
    "Ramp Up Short Left": "左侧短上升斜坡",
    "Ramp Up Short Middle": "中间短上升斜坡",
    "Ramp Up Short Right": "右侧短上升斜坡",
    "Ramp Down": "下降斜坡",
    "Ramp down": "下降斜坡",
    "Ramp Down Smooth": "平滑下降斜坡",
    "Ramp Slow Down": "缓慢下降斜坡",
    "Ramp Fast Down": "快速下降斜坡",
    "Ramp Down Short Left": "左侧短下降斜坡",
    "Ramp Down Short Middle": "中间短下降斜坡",
    "Ramp Down Short Right": "右侧短下降斜坡",
    "Ramp Up Down": "先升后降",
    "Ramp up down": "先升后降",
    "Ramp Up Down Smooth": "平滑先升后降",
    "Ramp Up Down Pinched": "紧缩型先升后降",
    "Ramp Up Down Hemisphere": "半圆型先升后降",
    "Ramp Down Up": "先降后升",
    "Ramp down up": "先降后升",
    "Ramp Down Up Smooth": "平滑先降后升",
    "Ramp Down Up Pinched": "紧缩型先降后升",
    "Ramp Down Up Hemisphere": "半圆型先降后升",
    "Bounce Increase": "递增弹跳",
    "Special": "特殊",
    "Bounce Decrease": "衰减弹跳",
    "Bounce Ceiling Decrease": "顶部反弹衰减",
    "Bounce Ceiling Increase": "顶部反弹递增",
    "All On": "全部为 1",
    "Ramp uniform": "恒定曲线",
    "All Off": "全部为 0",
    "All Halfway": "全部为 0.5",
    "MIDI Learn %v": "MIDI 学习 %v",
    "MIDI port": "MIDI 端口",
    " MIDI needs to be enabled in preferences": " 请先在偏好设置中启用 MIDI",
    "Could not extend trial: Invalid key": "无法延长试用期：密钥无效",
    "Could not create trial request": "无法创建试用申请",
    "Could not send trial request": "无法发送试用申请",
    "Starting trial failed: %v": "启动试用失败：%v",
    "Trial started successfully": "试用已成功启动",
    "Successfully fetched %d licenses.": "已成功获取 %d 个许可证。",
    "Could not verify authenticity of server": "无法验证服务器的真实性",
    "%v: Node-Locked": "%v：本机绑定许可证",
    "%v: Floating": "%v：浮动许可证",
    "#Floating License": "浮动许可证",
    "(%d items)": "（%d 项）",
    "Exported selection to: %s": "所选内容已导出至：%s",
    "Failed to load project (%v): %v": "加载工程（%v）失败：%v",
    "Failed to dump project (%v)": "导出工程数据失败（%v）",
    "Expected export node": "需要导出节点",
    "Unknown texture format.": "未知的纹理格式。",
    "Unknown texture type.": "未知的纹理类型。",
    "Open EmberGen": "打开 EmberGen",
    "A new version of EmberGen is available": "EmberGen 有新版本可用",
    "Would you like to update now?": "是否立即更新？",
    "A fatal error occurred:\n%v: %v\nat %v": "发生严重错误：\n%v：%v\n位置：%v",
    " Could not load image file '%s'": " 无法加载图像文件“%s”",
    "A node selection containing Input/Output nodes cannot be used with the \"Convert to subgraph\" action.": "所选节点包含输入或输出节点，无法使用“转换为子图”操作。",
    "Undo/Redo": "撤销／重做",
    "Columns / Rows": "列数／行数",
    "Odin Inspector": "Odin 检查器",
    "Technique Inspector": "渲染技术检查器",
    "Jitter (X/Y)": "抖动（X／Y）",
    "Planet": "行星",
    "Ramp green/red": "绿色／红色渐变",
    "Ramp blue/yellow": "蓝色／黄色渐变",
    "Domain map/coordinates": "域映射／坐标",
    "Bulge/Ridge intensity": "隆起／山脊强度",
    "Fog": "雾",
    "just now": "刚刚",
    "Summary": "概览",
    "Optimizations": "优化",
    "Compute": "计算",
    "Fragment": "片元",
    "Permute": "排列变体",
    "Filter": "筛选",
    "Warnings": "警告",
    "Errors": "错误",
    "Opinions": "建议",
    "Could not load %s": "无法加载 %s",
    "(Favorited Parameters)": "（已收藏参数）",
    "(Modified Parameters)": "（已修改参数）",
    "Color source": "颜色来源",
    "Write mask": "写入遮罩",
    "Scale source": "缩放来源",
    "Extrusion path": "挤出路径",
    "Extruded path": "挤出后的路径",
    "Split": "分离",
    "(Triangles)": "（三角形）",
    "(Quads)": "（四边形）",
    "(Pivots)": "（枢轴）",
    "Expand / collapse parameters": "展开／折叠参数",
    "Red/Green gradient": "红色／绿色渐变",
    "Export failed to write \"%s\": %s": "导出时无法写入“%s”：%s",
    "Unsupported format %v imported": "导入了不支持的格式 %v",
    "Wireframe": "线框",
    "%v pin is receiving %v": "%v 端口正在接收 %v",
    "Point Gradient": "点渐变",
    "Node %d": "节点 %d",
    "Activate / Copy": "激活／复制",
    "Encountered I/O error when writing ABC file": "写入 Alembic 文件时发生输入输出错误",
    "Encountered I/O error when writing VAT files": "写入顶点动画纹理文件时发生输入输出错误",
    "Some of the VAT textures are too big.\n  Data: %v\n  Lookup: %v\nNo dimension can exceed %v.%v": "部分顶点动画纹理过大。\n  数据纹理：%v\n  查找纹理：%v\n任一维度都不能超过 %v。%v",
    "Some of the VAT textures are too big.\n  Data: %v\nNo dimension can exceed %v.%v": "部分顶点动画纹理过大。\n  数据纹理：%v\n任一维度都不能超过 %v。%v",
    "Could not add image layer": "无法添加图像图层",
    "Min/Max": "最小值／最大值",
    "A binding is simply any combination of keys and/or mouse buttons.": "按键绑定可以是键盘按键、鼠标按键或两者的任意组合。",
    "The pivot is the place where orbit looks around, and the place where zoom moves towards/away.": "枢轴是环绕视图时的中心，也是缩放时靠近或远离的目标位置。",
    "Fly Sensitivity: %f": "飞行灵敏度：%f",
    "Orthographic width/size.": "正交视图的宽度或尺寸。",
    "Flipbook Columns / Rows": "翻页动画列数／行数",
    "Erosion/Dilation amount": "侵蚀／膨胀量",
    "Open/Close amount": "开运算／闭运算量",
    "PIC/FLIP ratio": "PIC／FLIP 比例",
    "Simplification": "简化",
    " File cannot be read or does not exist": " 文件无法读取或不存在",
    "[Advanced] The solver tuner can be used to optimize the overrelaxation to increase accuracy / speed.": "【高级】可使用求解器调节工具优化超松弛参数，提高精度或速度。",
    "%s is trying to save to an invalid filepath \"%s\". Ensure this path is valid, and you have the necessary permissions.": "%s 正尝试保存到无效路径“%s”。请确认路径有效，并具有所需权限。",
    "\nTry increasing the maximum width to %v for data and %v for lookup.": "\n尝试将数据纹理的最大宽度提高至 %v，将查找纹理的最大宽度提高至 %v。",
    "%v\nTry increasing the frames stride to %v.": "%v\n尝试将帧步幅提高至 %v。",
    "\nTry increasing the maximum width to %v for data.": "\n尝试将数据纹理的最大宽度提高至 %v。",
    "... and more ...": "…以及更多内容…",
    "0 - Arrow size is interpolated between the 'Min/Max' velocity values\n1 - All arrows have the same size defined by the 'Size' parameter": "0：根据速度的“最小值／最大值”插值计算箭头尺寸\n1：所有箭头使用“尺寸”参数指定的相同尺寸",
    "Note: The following functionality does not work with the Loop Simulation mode: upscaling, GPU-particles, shape particles.\nThis mode is slower to compute and uses more memory; using sharp gradients can cause flickering. Consume at your own risk": "注意：“循环模拟”模式不支持放大、GPU 粒子和形状粒子。\n此模式计算更慢、占用更多内存；使用突变的渐变可能导致闪烁，请谨慎使用。",
    "Yaw: %.3f °": "偏航角：%.3f°",
    "Pitch: %.3f °": "俯仰角：%.3f°",
    "Roll: %.3f °": "翻滚角：%.3f°",
    "Field of view: %.3f °": "视野角度：%.3f°",
    "Rotation: x: %.3f °, y: %.3f °, z: %.3f °": "旋转：X：%.3f°，Y：%.3f°，Z：%.3f°",
    "Position: %.3f, %.3f, %.3f": "位置：%.3f，%.3f，%.3f",
    "Yaw: %.3f": "偏航角：%.3f",
    "Pitch: %.3f": "俯仰角：%.3f",
    "Roll: %.3f": "翻滚角：%.3f",
    "Camera azimuth: %.3f": "相机方位角：%.3f",
    "Camera elevation: %.3f": "相机仰角：%.3f",
    "Camera roll: %.3f": "相机翻滚角：%.3f",
    "Orthographic camera: %v": "正交相机：%v",
    "Camera FOV: %.3f": "相机视野角度：%.3f",
    "Camera focus area: %.3f": "相机对焦区域：%.3f",
    "The selected coloring mode only works when the liquid is displayed as points. Either use the `Single Color` mode or enable `Points` mode from the viewport's View menu.": "所选着色模式仅适用于以点显示的液体。请改用“单色”模式，或在视口的“视图”菜单中启用“点”模式。",
    "Position: x: %.3f m, y: %.3f m, z: %.3f m": "位置：X：%.3f 米，Y：%.3f 米，Z：%.3f 米",
    "Position: %.3f m, %.3f m, %.3f m": "位置：%.3f 米，%.3f 米，%.3f 米",
    "Near clipping plane: %.3f m": "近裁剪平面：%.3f 米",
    "Far clipping plane: %.3f m": "远裁剪平面：%.3f 米",
    "The number of frames exceeds the maximum number of frames and will be truncated -- increase the rows or columns to fix this instead of the number of frames": "帧数超过最大容纳数量，多余帧将被截断。请增加行数或列数，而不是继续增加帧数。",
    "The Model tab in the Diagnostics panel can be used to help with adjusting this value": "可参考“诊断”面板中的“模型”选项卡来调整此值。",
    "Changing this parameter will reset the simulation": "更改此参数将重置模拟。",
    "This parameter is only available when a Whitewater node is connected.": "仅在连接白水节点后才能使用此参数。",
    "No forces are linked to the whitewater. This is perfectly fine, but typically you would want to connect at least the force of gravity.": "白水尚未连接任何力场。这样也能运行，但通常应至少连接重力场。",
    "Custom variables can be added for use with export node filepaths. For example, adding the variable with the name $code{bring_back} and the value $code{firefly} will replace all instances of $code{$(bring_back)} with $code{firefly} in all export node filepaths.": "可添加自定义变量，用于导出节点的文件路径。例如，添加名称为 $code{bring_back}、值为 $code{firefly} 的变量后，所有导出节点路径中的 $code{$(bring_back)} 都会替换为 $code{firefly}。",
    "A command that will be run after an export has finished — this can be useful for automatically performing a task after a long export. The '$' prefix can be used to perform an geogen shortcut, eg. '$quit'": "导出完成后执行的命令，可在耗时较长的导出结束后自动执行任务。使用“$”前缀可执行 GeoGen 快捷命令，例如“$quit”。",
    "A command that will be run after an export has finished — this can be useful for automatically performing a task after a long export. The '$' prefix can be used to perform an embergen shortcut, eg. '$quit'": "导出完成后执行的命令，可在耗时较长的导出结束后自动执行任务。使用“$”前缀可执行软件快捷命令，例如“$quit”。",
    "Our vision at JangaFX is to democratize VFX simulations and assets generation by building quality real-time tools that redefine 'rapid iteration' and provide easy to learn workflows.": "JangaFX 致力于打造高品质实时工具，重新定义快速迭代，提供易学的工作流程，让更多人能够进行特效模拟和素材制作。",
    "%.0f x %.0f x %.0f = %.0f (%.2f million) voxels": "%.0f × %.0f × %.0f = %.0f 个体素（%.2f 百万个）",
    "%.0f x %.0f x %.0f with %.0fx upscaling = %.0f (%.2f million) voxels": "%.0f × %.0f × %.0f，放大 %.0f 倍 = %.0f 个体素（%.2f 百万个）",
    "%v particles": "%v 个粒子",
    "%v vertices": "%v 个顶点",
    "%v triangles": "%v 个三角形",
    "%v tiles = %s voxels": "%v 个分块 = %s 个体素",
    "%v tiles = %s voxels (%.2f %%)": "%v 个分块 = %s 个体素（%.2f %%）",
    "%s particles (%.2f %%)": "%s 个粒子（%.2f %%）",
    "%s voxels (%.2f %%)": "%s 个体素（%.2f %%）",
    "%s vertices (%.2f %%)": "%s 个顶点（%.2f %%）",
    "%s triangles (%.2f %%)": "%s 个三角形（%.2f %%）",
    "%d iterations (%.2f %%)": "%d 次迭代（%.2f %%）",
    "%d°C / [slowdown: %d°C, shutdown: %d°C]": "%d°C／【降频：%d°C，关机：%d°C】",
    "%d°C / [slowdown: %d°C]": "%d°C／【降频：%d°C】",
    "%d°C / [shutdown: %d°C]": "%d°C／【关机：%d°C】",
    "  %s, frame %d": "  %s，第 %d 帧",
    "Scattering / Emissive": "散射／自发光",
    "Visibility": "可见性",
    "Upscaled Advection": "放大后的平流",
    "Upscaled Visibility": "放大后的可见性",
    "Active Texture": "活动纹理",
    "Sim Resolution": "模拟分辨率",
    "Texture Format": "纹理格式",
    "Memory Size": "内存大小",
    "Slice Direction": "切片方向",
    "Slice Position": "切片位置",
    "Read Voxel": "读取体素",
    "Sliced Layer": "切片图层",
    "Color Range": "颜色范围",
    "Color Scale": "颜色缩放",
    "Color Swizzle R": "颜色通道重排 R",
    "Color Swizzle G": "颜色通道重排 G",
    "Color Swizzle B": "颜色通道重排 B",
    "Show Clipped": "显示截断值",
    "Show NaN": "显示非数值（NaN）",
    "Show Inf": "显示无穷值（Inf）",
    "Log Colors": "对数颜色",
}


# Expression errors can be surfaced by the parameter attention text. Preserve
# function names, operators and format arguments so the diagnostic stays useful.
REVIEWED.update({
    "unmatched parenthesis": "括号不匹配",
    "unexpected character": "出现意外字符",
    "unespected end of expression": "表达式意外结束",
    "undeclared identifier": "标识符尚未声明",
    "Incomplete expression": "表达式不完整",
    "invalid expression": "表达式无效",
    "Invalid token": "无效的词法单元",
    "invalid number": "数值无效",
    "Not a constant": "不是常量",
    "Expected primary expression": "需要基本表达式",
    "Statement has no side-effects": "此语句不会改变程序状态",
    "Unsupported symbol type": "不支持的符号类型",
    "Unsupported prefix operator": "不支持的前缀运算符",
    "Unsupported prefix operator '%s'": "不支持的前缀运算符“%s”",
    "Operator '%s' cannot be used with '%s'": "运算符“%s”不能用于“%s”",
    "Cannot call '%s' (expected %d %s, but got %d)": "无法调用“%s”（需要 %d 个%s，实际为 %d 个）",
    "Cannot call 'main'": "不能调用“main”函数",
    "Cannot have an unsized array as a function parameter": "函数参数不能是不定长数组",
    "The %s operator cannot be applied on '%s'": "%s 运算符不能用于“%s”",
    "The '!' (logical not) operator cannot be applied on '%s'": "“!”（逻辑非）运算符不能用于“%s”",
    "The '~' (bitwise not) operator cannot be applied on '%s'": "“~”（按位取反）运算符不能用于“%s”",
    "Cannot index non-array type: '%s'": "不能对非数组类型“%s”使用索引",
    "Cannot index '%s' with expression of type: '%s'": "无法索引“%s”：索引表达式类型“%s”无效",
    "Cannot use this statement in a for loop initializer": "不能在 for 循环的初始化部分使用此语句",
    "Cannot use incomplete expression here": "此处不能使用不完整的表达式",
    "The binary operator '%s' cannot be applied to types: '%s' and '%s'": "二元运算符“%s”不能用于“%s”和“%s”类型",
    "Cannot assign to variable with opaque type '%s'": "不能给不透明类型“%s”的变量赋值",
    "Cannot use generic type '%s' here": "此处不能使用泛型“%s”",
    "The 'main' function cannot have parameters": "“main”函数不能带参数",
    "The 'main' function must return 'void'": "“main”函数的返回类型必须为“void”",
    "Cannot use internal compiler modifiers": "不能使用编译器内部修饰符",
    "Cannot call non-function: '%s'": "无法调用“%s”：它不是函数",
    "Cannot declare variable with type 'void'": "不能声明“void”类型的变量",
    "Cannot declare variable with type 'string'": "不能声明“string”类型的变量",
    "Cannot initialize variable with opaque type '%s'": "不能初始化不透明类型“%s”的变量",
    "Cannot initialize variable declared with 'in' modifier": "不能初始化带“in”修饰符的变量",
    "Cannot initialize variable declared with 'out' modifier": "不能初始化带“out”修饰符的变量",
    "Cannot initialize uniform": "不能初始化 uniform 变量",
    "Cannot initialize interface block": "不能初始化接口块",
    "Ternary result cannot be of array type": "三元表达式的结果不能是数组类型",
    "Cannot construct '%s' (expected exactly 1 argument, but got %d)": "无法构造“%s”（需要且只能有 1 个参数，实际为 %d 个）",
    "Cannot slice '%s' to '%s'. Perhaps you wanted '%s.%s' instead": "不能从“%s”中提取“%s”。您可能需要的是“%s.%s”",
    "Cannot declare variable '%s' here. Must be in a scope": "此处不能声明变量“%s”；必须在作用域内声明",
    "Function cannot return array type '%s'": "函数不能返回数组类型“%s”",
    "Function cannot return opaque type '%s'": "函数不能返回不透明类型“%s”",
    "Symbol '%s' is a builtin function and cannot be declared": "“%s”是内置函数，不能重新声明",
    "Cannot construct array type '%s' with atomic": "不能使用原子类型构造数组类型“%s”",
    "Cannot construct '%s' (expected %d arguments, but got %d)": "无法构造“%s”（需要 %d 个参数，实际为 %d 个）",
    "Cannot have an array of type 'void'": "数组元素不能是“void”类型",
    "Cannot have an array of type '%s'": "数组元素不能是“%s”类型",
    "Cannot pass argument: '%s' of type '%s' to '%s' constructor": "不能将“%s”（类型为“%s”）传给“%s”的构造函数",
    "Internal compiler error": "编译器内部错误",
    "Cannot return from 'void' function": "不能从“void”函数返回数值",
    "Cannot use 'break' statement here. Must be used inside a loop or a switch": "此处不能使用“break”；它必须位于循环或 switch 语句中",
    "Cannot use 'continue' statement inside a switch. Must be used inside a loop": "不能在 switch 语句中直接使用“continue”；它必须位于循环中",
    "Cannot use 'continue' statement here. Must be used inside a loop": "此处不能使用“continue”；它必须位于循环中",
    "Cannot modify '%s' variable '%s'": "不能修改带“%s”修饰符的变量“%s”",
    "Cannot modify 'in' variable '%s'": "不能修改带“in”修饰符的变量“%s”",
    "Cannot assign to '%s'": "不能给“%s”赋值",
    "Symbol '%s' was already defined": "符号“%s”已定义",
    "Symbol '%s' was already defined (at %d:%d)": "符号“%s”已在 %d:%d 定义",
    "Symbol '%s' already declared": "符号“%s”已声明",
    "Symbol '%s' was already declared": "符号“%s”已声明",
    "Symbol '%s' is not a type": "符号“%s”不是类型",
    "Function '%s' was already defined": "函数“%s”已定义",
    "Function '%s' can exit without returning a value": "函数“%s”的某些执行路径没有返回值",
    "Use of 'discard' statement is only allowed in fragment shaders": "“discard”语句只能用于片元着色器",
    "Suspicious ';' (semicolon) after 'if' statement": "if 语句后的“;”（分号）可能有误",
    "Suspicious ';' (semicolon) after 'else' statement": "else 语句后的“;”（分号）可能有误",
    "Suspicious ';' (semicolon) after '%s' statement": "%s 语句后的“;”（分号）可能有误",
    "The body of the 'if' statement is equivalent to the body of the 'else' statement": "if 和 else 的语句内容相同",
    "Type '%s' does not have a field named '%s'": "类型“%s”没有名为“%s”的字段",
    "Identical sub-expressions to the left and to the right of the '%s' operator.": "“%s”运算符两侧的子表达式相同。",
    "The ternary condition: '%s' always evaluates true": "三元表达式的条件“%s”始终为真",
    "The ternary condition: '%s' always evaluates false": "三元表达式的条件“%s”始终为假",
    "The ternary expression has identical true and false expressions": "三元表达式的真假分支相同",
    "The ternary expression: '%s ? %s : %s'. Should be rewritten as: '%s'": "三元表达式“%s ? %s : %s”应改写为“%s”",
    "Superfluous type cast: '%s(%s)'. Expression is already of correct type": "类型转换“%s(%s)”多余，表达式的类型已经正确",
    "Superfulous double negation: '!(%s)'. Should be rewritten as: '%s'": "双重否定“!(%s)”多余，应改写为“%s”",
    "Case must be a constant integer": "case 的值必须是整数常量",
    "Case must be a constant integer expression": "case 的值必须是整数常量表达式",
    "Duplicate case: 'default'": "重复的 default 分支",
    "Duplicate case: '%d'": "重复的 case 分支：“%d”",
    "Duplicate 'default' case": "重复的 default 分支",
    "Duplicate definition": "重复定义",
    "Duplicate definition of 'main'": "“main”函数重复定义",
    "Duplicate field '%s'": "字段“%s”重复",
    "Duplicate modifier '%s'": "修饰符“%s”重复",
    "Layout qualifier '%s' appears more than once": "布局限定符“%s”重复出现",
    "Suspicious swizzle: '%s.%s' is the same as '%s' (type is '%s')": "通道重排可能有误：“%s.%s”与“%s”相同（类型为“%s”）",
    "Unsized array is not allowed here": "此处不能使用不定长数组",
    "Input '%s' is not allowed in a compute shader": "计算着色器中不允许使用输入“%s”",
    "Output '%s' is not allowed in compute shader": "计算着色器中不允许使用输出“%s”",
    "Superfluous 'in' modifier on function parameter '%s'. Should be removed": "函数参数“%s”的“in”修饰符多余，应移除",
    "Expected %s, but got '%s'": "需要 %s，实际为“%s”",
    "Expected an identifier, but got type '%s'": "需要标识符，实际为类型“%s”",
    "Expected identifier for parameter, got '%s'": "参数需要标识符，实际为“%s”",
    "Expected a declaration, but got '%s'": "需要声明，实际为“%s”",
    "Expected expression of type '%s', but got '%s'": "需要“%s”类型的表达式，实际为“%s”",
    "Expected expression, but got '%s'": "需要表达式，实际为“%s”",
    "Expected expression suffix, but got '%s'": "需要表达式后缀，实际为“%s”",
    "Expected '%s'": "需要“%s”",
    "Expected EOF, got %s": "需要文件结束，实际为 %s",
    "Unexpected end of file": "文件意外结束",
    "Unknown identifier: '%s'": "未知的标识符：“%s”",
    "Unknown intrinsic: '%s'": "未知的内置函数：“%s”",
    "Unknown intrinsic '%s'": "未知的内置函数“%s”",
    "No matching function '%s' for call": "找不到与此次调用匹配的函数“%s”",
    "No matching function '%s' for call (%s)": "找不到与调用“%s”（%s）匹配的函数",
    "NUL character found": "发现空字符（NUL）",
    "invalid BOM found": "发现无效的字节顺序标记（BOM）",
    "Stray token": "出现多余的词法单元",
    "Malformed UTF-8 sequence": "UTF-8 字节序列格式错误",
    "Use of expression with opaque type '%s' in ternary expression is not allowed": "三元表达式中不能使用不透明类型“%s”的表达式",
    "Ternary expression of type 'void' is not allowed": "三元表达式不能是“void”类型",
    "Both sides of ternary expression do not have matching types: '%s' : '%s'": "三元表达式两侧的类型不匹配：“%s”与“%s”",
    "No type named '%s'": "没有名为“%s”的类型",
    "Too many components in swizzle": "通道重排中的分量过多",
    "Cannot swizzle expression: '%s' of type '%s'": "无法对表达式“%s”（类型为“%s”）进行通道重排",
    "Unknown swizzle component": "未知的通道重排分量",
    "Swizzle must contain at least one of 'xyzw'": "通道重排必须至少包含 x、y、z、w 中的一个分量",
    "Expected identifier for macro": "宏需要标识符",
    "expected binary digits after prefix": "前缀后需要二进制数字",
    "expected octal digits after prefix": "前缀后需要八进制数字",
    "expected hexadecimal digits after prefix": "前缀后需要十六进制数字",
    "expected a comma, got %s": "需要逗号，实际为 %s",
    "expected ), got %s": "需要右括号“)” ，实际为 %s",
    "expected a number as function call argument": "函数调用参数需要数值",
    "maximum number of arguments met for function call, maximum is %d": "函数调用参数数量已达上限，最多为 %d 个",
    "invalid use of call": "函数调用方式无效",
    "invalid value for unary operator %s": "一元运算符 %s 的操作数无效",
    "An array must have a positive non-zero size": "数组大小必须是大于零的整数",
    "An array must have a positive, non-zero size": "数组大小必须是大于零的整数",
    "An array must have size with const integer type, got '%s' instead": "数组大小必须是整数常量，实际为“%s”",
    "The size '%d' is too large for an array": "数组大小“%d”过大",
    "Superfluous nested constructor expression: '%s'. Should be rewritten as: '%s'": "嵌套构造表达式“%s”多余，应改写为“%s”",
    "The arguments to the '%s' constructor forms a splat. Should be rewritten as: '%s(%s)'": "“%s”构造函数的参数形成了相同分量填充，应改写为“%s(%s)”",
    "Unterminated block comment": "块注释尚未结束",
    "Stray '#elif'": "出现无匹配的“#elif”",
    "Stray '#else'": "出现无匹配的“#else”",
    "Stray '#endif'": "出现无匹配的“#endif”",
    "Unknown preprocessing directive: '%s'": "未知的预处理指令：“%s”",
    "Unterminated conditional directive": "条件预处理指令尚未结束",
    "Expected field name or swizzle after '.'": "“.”后需要字段名或通道重排",
    "Literal integer '%s' is too large": "整数字面量“%s”过大",
    "Literal integer '%s' is too small": "整数字面量“%s”过小",
    "Malformed integer literal: '%s'": "整数字面量“%s”格式错误",
    "Malformed floating-point literal: '%s'": "浮点数字面量“%s”格式错误",
    "Expected 'true' or 'false', but got '%s'": "需要“true”或“false”，实际为“%s”",
    "Unsupported statement": "不支持的语句",
    "Unsupported expression: %s": "不支持的表达式：%s",
    "Unsupported type '%v'": "不支持的类型“%v”",
    "Unsupported type: '%s'": "不支持的类型：“%s”",
    "Unsupported type: %v": "不支持的类型：%v",
    "Functions differ only in return type": "函数仅返回类型不同，无法据此重载",
    "Modifiers on parameter '%s' (argument '%s') differ between declaration and definition.": "参数“%s”（实参“%s”）的修饰符在声明与定义之间不一致。",
    "Suspicious assignment of '%s' with itself": "“%s”对自身赋值，可能有误",
    "Suspicious floating-point comparison: '%s'. Should be rewritten as: '%s(%s)'": "浮点比较“%s”可能有误，应改写为“%s(%s)”",
    "Suspicious comparison: '%s' always evaluates %s": "比较可能有误：“%s”始终得到 %s",
    "Expression: '%v / %v' overflows": "表达式“%v / %v”发生溢出",
    "Out of bounds index '%d' for type '%s'. The valid range is '0..%d'": "索引“%d”超出类型“%s”的范围；有效范围为 0..%d",
    "Out of range left-shift amount '%d' for type '%s'. The valid range is '0..%d'": "左移位数“%d”超出类型“%s”的范围；有效范围为 0..%d",
    "Out of range right-shift amount '%d' for type '%s'. The valid range is '0..%d'": "右移位数“%d”超出类型“%s”的范围；有效范围为 0..%d",
    "Expected constant expression for 'static if'": "“static if”需要常量表达式",
    "Expected constant expression": "需要常量表达式",
    "Expected integer constant expression": "需要整数常量表达式",
    "Expected a non-negative integer constant expression, but got '%s'": "需要非负整数常量表达式，实际为“%s”",
    "Expected a non-negative integer literal, but got '%s'": "需要非负整数字面量，实际为“%s”",
    "Ambiguous using '%s' in type '%s', matched in multiple anonymous fields": "使用“%s”访问类型“%s”时存在歧义，匹配到多个匿名字段",
    "Cannot call '%s' (expected addressable expression for parameter %d, but got '%s' which is non-addressable)": "无法调用“%s”：第 %d 个参数需要可寻址表达式，实际表达式“%s”不可寻址",
    "Cannot call '%s' (expected compile-time constant expression for parameter %d, but got '%s' which is not a compile-time constant expression)": "无法调用“%s”：第 %d 个参数需要编译期常量表达式，实际表达式“%s”不是编译期常量",
    "Self-shadowing of '%s' is not permitted": "不允许“%s”遮蔽自身名称",
    "Consider using exponentiation operator here": "此处建议使用幂运算符",
    "Type is not a number type": "此类型不是数值类型",
    "Type does not have columns": "此类型没有列",
    "Type does not have rows": "此类型没有行",
    "Type does not have a minimum value": "此类型没有最小值",
    "Type does not have a maximum value": "此类型没有最大值",
    "Type is not a generic type": "此类型不是泛型",
    "Type '%s' is not a number type": "类型“%s”不是数值类型",
    "Type '%s' does not have columns": "类型“%s”没有列",
    "Type '%s' does not have rows": "类型“%s”没有行",
    "Type '%s' does not have a minimum value": "类型“%s”没有最小值",
    "Type '%s' does not have a maximum value": "类型“%s”没有最大值",
    "Type '%s' is not a generic type": "类型“%s”不是泛型",
    "Unused function '%s'": "未使用的函数“%s”",
    "Unused variable '%s'": "未使用的变量“%s”",
    "Expected identifier or '('": "需要标识符或左括号“(”",
    "Expected '}', but got EOF": "需要右花括号“}”，但文件已结束",
    "Missing index in '[]'": "“[]”中缺少索引",
    "Expected integer constant expression on right-hand side of '**'": "“**”右侧需要整数常量表达式",
    "Cannot call 'asin' with 'abs(x) > 1'": "当 abs(x) > 1 时不能调用 asin",
    "Cannot call 'acos' with 'abs(x) > 1'": "当 abs(x) > 1 时不能调用 acos",
    "Cannot call 'atan' with 'x == 0 && y == 0'": "当 x == 0 且 y == 0 时不能调用 atan",
    "Cannot call 'pow' with 'x < 0'": "当 x < 0 时不能调用 pow",
    "Cannot call 'pow' with 'x == 0 && y <= 0'": "当 x == 0 且 y <= 0 时不能调用 pow",
    "Cannot call 'log' with 'x <= 0'": "当 x <= 0 时不能调用 log",
    "Cannot call 'log2' with 'x <= 0'": "当 x <= 0 时不能调用 log2",
    "Cannot call 'sqrt' with 'x < 0'": "当 x < 0 时不能调用 sqrt",
    "Cannot call 'inversesqrt' with 'x <= 0'": "当 x <= 0 时不能调用 inversesqrt",
    "Cannot call 'sign' with 'x == NaN || x == Inf'": "当 x 为 NaN 或 Inf 时不能调用 sign",
    "Cannot call 'mod' with 'x == y'": "当 x == y 时不能调用 mod",
    "Cannot call 'clamp' with 'minVal > maxVal'": "当 minVal > maxVal 时不能调用 clamp",
    "Cannot call 'smoothstep' with 'edge0 >= edge1'": "当 edge0 >= edge1 时不能调用 smoothstep",
    "Cannot call 'ldexp' with 'exp > 128'": "当 exp > 128 时不能调用 ldexp",
})


# These native formats use an English grammar argument rather than user data.
# Match both rendered forms, so an English plural "s" or "many" is not copied
# into a Chinese sentence. The original native format proves their provenance.
EXPANDED_FORMATS = {
    "Exporting %d item%s...": {
        "Exporting %d item...": "正在导出 %d 项…",
        "Exporting %d items...": "正在导出 %d 项…",
    },
    "%d Frame%s total": {
        "%d Frame total": "总计 %d 帧",
        "%d Frames total": "总计 %d 帧",
    },
    "invalid function used '%v' with %d argument%s": {
        "invalid function used '%v' with %d argument": "无效的函数调用：“%v”使用了 %d 个参数",
        "invalid function used '%v' with %d arguments": "无效的函数调用：“%v”使用了 %d 个参数",
    },
    "Too %s arguments to '%s' constructor (expected %d, but got %d)": {
        "Too many arguments to '%s' constructor (expected %d, but got %d)": "“%s”构造函数的参数过多（需要 %d 个，实际为 %d 个）",
        "Too few arguments to '%s' constructor (expected %d, but got %d)": "“%s”构造函数的参数过少（需要 %d 个，实际为 %d 个）",
    },
    "Cannot call '%s' (expected %d %s, but got %d)": {
        "Cannot call '%s' (expected %d argument, but got %d)": "无法调用“%s”（需要 %d 个参数，实际为 %d 个）",
        "Cannot call '%s' (expected %d arguments, but got %d)": "无法调用“%s”（需要 %d 个参数，实际为 %d 个）",
    },
}
for variants in EXPANDED_FORMATS.values():
    REVIEWED.update(variants)
REVIEWED.update(NATIVE_HELP)


def apply():
    unused = set(REVIEWED)
    counts = {}
    documents = []
    all_sources = set()
    covered = set()
    for product in PRODUCTS:
        sources = visible_sources(product)
        all_sources.update(sources)
        folder = ROOT / product / "source/dictionaries"
        files = list(folder.glob("*_zh.json"))
        if product != "EmberGen":
            files += list((ROOT / "shared/dictionaries").glob("*_zh.json"))
        existing = {}
        for path in files:
            existing.update(json.loads(path.read_text(encoding="utf-8"))["translations"])
        additions = {}
        for source, target in REVIEWED.items():
            if source not in sources:
                continue
            unused.discard(source)
            if FORMAT.findall(source) != FORMAT.findall(target):
                raise ValueError(f"format tokens changed: {source!r}")
            if source not in existing:
                additions[source] = target
        output = folder / "dictionary_ui_zh.json"
        document = json.loads(output.read_text(encoding="utf-8"))
        for original in EXPANDED_FORMATS:
            # Earlier entries from this review used English grammar captures.
            if original not in REVIEWED:
                document["translations"].pop(original, None)
        document["translations"].update(additions)
        document["translations"] = dict(sorted(document["translations"].items()))
        covered.update(sources & (existing.keys() | additions.keys()))
        documents.append((output, document))
        counts[product] = len(additions)
    # The old 500-byte ASCII scan emitted trailing fragments of long help.
    # Do not add those fragments when the complete native text is already
    # translated; reject a genuinely unobserved or uncovered entry instead.
    unresolved = []
    for fragment in unused:
        parents = {source for source in all_sources if fragment in source}
        if not parents or not parents <= covered:
            unresolved.append(fragment)
    if unresolved:
        raise ValueError(f"reviewed text absent or uncovered: {sorted(unresolved)!r}")
    for output, document in documents:
        output.write_text(json.dumps(document, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return counts


if __name__ == "__main__":
    for product, count in apply().items():
        print(product, count, "additional manually reviewed translations")
