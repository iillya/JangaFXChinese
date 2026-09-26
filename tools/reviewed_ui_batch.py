"""Apply a manually reviewed UI translation batch to installed JangaFX builds.

Entries are exact source strings, never machine translated. Reject stale source
strings and existing dictionary keys so each batch is reviewable and repeatable.
"""

import json
import re
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PLACEHOLDER = re.compile(r"%(?:\d+\$)?[vdfs]")


def apply(product: str, additions: dict[str, str]) -> int:
    base = ROOT / product
    inventory = base / "build" / "analysis" / "odin-strings.json"
    if product == "EmberGen":
        inventory = base / "build" / "analysis" / "1.2.12" / "odin-strings.json"
    observed = {entry["text"] for entry in json.loads(inventory.read_text(encoding="utf-8"))}
    dictionaries = base / "source" / "dictionaries"
    existing = {}
    loaded_files = list(dictionaries.glob("*_zh.json"))
    if product != "EmberGen":
        loaded_files += list((ROOT / "shared" / "dictionaries").glob("*_zh.json"))
    for path in loaded_files:
        existing.update(json.loads(path.read_text(encoding="utf-8")).get("translations", {}))
    for source, translation in additions.items():
        if source not in observed:
            raise ValueError(f"{product}: absent from installed inventory: {source!r}")
        if source in existing and existing[source] != translation:
            raise ValueError(f"{product}: conflicting translation: {source!r}")
        if not translation.strip():
            raise ValueError(f"{product}: empty translation: {source!r}")
        if PLACEHOLDER.findall(source) != PLACEHOLDER.findall(translation):
            raise ValueError(f"{product}: format placeholders changed: {source!r}")
    target = dictionaries / "dictionary_ui_zh.json"
    data = json.loads(target.read_text(encoding="utf-8"))
    pending = {key: value for key, value in additions.items() if key not in existing}
    data["translations"].update(pending)
    target.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return len(pending)


REVIEWED = {
    "EmberGen": {
        "MIDI Learn": "MIDI 学习",
        "Select File To Import": "选择要导入的文件",
        "HDR Toggle": "切换 HDR",
        "Failed to load project %s -- %v": "加载工程 %s 失败——%v",
        "Unknown message": "未知消息",
        "Diffie-Hellman key exchange error": "Diffie-Hellman 密钥交换错误",
        "Rounding": "圆角化",
        "Atlas": "图集",
        "Disabled Node": "已禁用的节点",
        "Fatal Error": "严重错误",
        "A basic overview of EmberGen's user interface.": "EmberGen 用户界面的基础介绍。",
        "A recovery file from a previous session exists; would you like to load it?": "发现上次会话留下的恢复文件，是否加载？",
        "License not found": "未找到许可证",
        "MIDI learn": "MIDI 学习",
        "Alpha": "透明度",
        "Particles: Render": "粒子：渲染",
        "Particles: Only Render": "粒子：仅渲染",
        "3rd Party Licenses": "第三方许可协议",
        "3rd Party Licenses...": "第三方许可协议…",
        "Cubemap texture": "立方体贴图",
        "Library version: %v.%v": "库版本：%v.%v",
        "Product not found": "未找到产品",
        "Server ran out of memory": "服务器内存不足",
        "File has %v grid(s)": "文件包含 %v 个网格",
        "Grid name: %v": "网格名称：%v",
        "Mesh has %v UV channels. Only the first channel will be exported.": "网格有 %v 个 UV 通道，仅导出第一个通道。",
        "(Editing %d Nodes)": "（正在编辑 %d 个节点）",
        "%d days remaining": "剩余 %d 天",
        "%v Days Left": "剩余 %v 天",
    },
    "GeoGen": {
        "Toggles the X/Y/Z camera gizmo in the bottom left of the viewport": "切换视口左下角的 X/Y/Z 相机方向控件。",
        "CM Textures": "立方体贴图",
        "Post processing": "后期处理",
        "Your license has expired. You may keep using GeoGen, but you will be unable to export.\nIf you'd like to purchase a new license, click Visit Store below.": "您的许可证已过期。您仍可使用 GeoGen，但无法导出。\n如需购买新许可证，请点击下方的“前往商店”。",
        "Shadows resolution": "阴影分辨率",
        "AO resolution": "环境光遮蔽分辨率",
        "Heightmap resolution": "高度图分辨率",
        "Lighting model": "光照模型",
        "Hot reload": "热重载",
        "Adaptive Load": "自适应加载",
        "Recorders": "记录器",
        "Replayers": "回放器",
        "Promises": "异步任务",
        "Mount": "挂载",
        "Atmosphere LUT": "大气查找表",
        "Mip Level": "Mip 级别",
        "Cube Face": "立方体贴图面",
        "Draw as isocontours": "按等值线绘制",
        "Usage": "使用率",
        "Download: %v seconds": "下载：%v 秒",
        "Write: %v seconds": "写入：%v 秒",
        "Location: ": "位置： ",
        "User Gradient %d": "用户渐变 %d",
        "Randomise:": "随机化：",
        "Resolution not supported by Unity: %vx%v": "Unity 不支持此分辨率：%v×%v",
        "Unlabelled equalizer": "未命名均衡器",
        "BETA": "测试版",
        "Your license is not valid for this version of GeoGen. Click to go to your account.": "您的许可证不适用于此版本的 GeoGen。点击前往账户页面。",
        "A new version of GeoGen is available": "GeoGen 有新版本可用",
        "WIP version, does not reflect the quality and features of the final product.": "当前版本仍在开发中，不能代表正式产品的画质和功能。",
    },
    "IlluGen": {
        "Convert grayscale to sRGB before rendering": "渲染前将灰度值转换为 sRGB",
        "Post processing": "后期处理",
        "EmberGen can be used without restriction as long as your license remains active.\nIf you'd like to extend your license, click Visit Store below.": "只要许可证仍有效，您就可以不受限制地使用 IlluGen。\n如需延长许可证，请点击下方的“前往商店”。",
        "Your license has expired. You may keep using EmberGen, but you will be unable to export.\nIf you'd like to purchase a new license, click Visit Store below.": "您的许可证已过期。您仍可使用 IlluGen，但无法导出。\n如需购买新许可证，请点击下方的“前往商店”。",
        "This is a quick access list of the parameters on this node which have been modified from their default value. This node currently has no modified parameters.": "这里可快速查看此节点中偏离默认值的参数。当前节点没有已修改的参数。",
        "Click": "单击",
        "Drop Spline Selection": "取消样条线选择",
        "Double Click": "双击",
        "Add Spline Point": "添加样条线控制点",
        "Simplify": "简化",
        "Fly Mode Enabled": "飞行模式已启用",
        "Focus on Active": "聚焦活动项",
        "Solve Time": "求解时间",
        "Recorders": "记录器",
        "Replayers": "回放器",
        "Promises": "异步任务",
        "Mount": "挂载",
        "Island": "岛屿",
        "U rel.": "相对 U",
        "V rel.": "相对 V",
        "W: %v px     H: %v px": "宽：%v px     高：%v px",
        "Write: %v seconds": "写入：%v 秒",
        "Environment Map": "环境贴图",
        "Render RGB channels": "显示 RGB 通道",
        "Render red channel only": "仅显示红色通道",
        "Render green channel only": "仅显示绿色通道",
        "Render blue channel only": "仅显示蓝色通道",
        "Render alpha channel only": "仅显示 Alpha 通道",
        "Render RGBA channels": "显示 RGBA 通道",
        "Checkered": "棋盘格",
        "Color checkered": "彩色棋盘格",
        "Open skybox texture": "打开天空盒纹理",
        "Reset grid": "重置网格",
        "Crossfade frames = %v": "交叉淡化帧数 = %v",
        "Save SVG File": "保存 SVG 文件",
        "Randomise:": "随机化：",
        "Download materials": "下载材质",
        "Download for Unreal": "下载 Unreal 版本",
        "Download for Unity": "下载 Unity 版本",
        "Toggle grid visibility": "切换网格显示",
        "Toggle shadows": "切换阴影",
        "View vertices normal, tangent and binormal": "查看顶点法线、切线与副切线",
        "View points orientation": "查看点的朝向",
        "Set mask display mode": "设置遮罩显示模式",
        "A new version of IlluGen is available": "IlluGen 有新版本可用",
        "Export Prewarm": "导出预热",
        "Auto Recompile": "自动重新编译",
        "Auto recompile on every keystroke?\nPress Alt+Enter to force recompilation": "每次按键后自动重新编译？\n按 Alt+Enter 可强制重新编译。",
        "Code Editor": "代码编辑器",
        "Syntax Highlighting": "语法高亮",
        "Show Whitespace": "显示空白字符",
    },
    "LiquiGen": {
        "First virtual index": "首个虚拟索引",
        "Next-to-last virtual index": "倒数第二个虚拟索引",
        "Viscosity [%s]": "黏度 [%s]",
        "LiquiGen can be used without restriction as long as your license remains active.\nIf you'd like to extend your license, click Visit Store below.": "只要许可证仍有效，您就可以不受限制地使用 LiquiGen。\n如需延长许可证，请点击下方的“前往商店”。",
        "Your license has expired. You may keep using LiquiGen, but you will be unable to export.\nIf you'd like to purchase a new license, click Visit Store below.": "您的许可证已过期。您仍可使用 LiquiGen，但无法导出。\n如需购买新许可证，请点击下方的“前往商店”。",
        "Trial Warning": "试用版提示",
        "Tune Solver Parameters...": "调整求解器参数…",
        "Surface Tension": "表面张力",
        "Pressure Error (Divergence)": "压力误差（散度）",
        "Viscosity Error (Imbalance)": "黏度误差（不平衡）",
        "Pressure: Over-relaxation": "压力：超松弛",
        "Viscosity: Over-relaxation": "黏度：超松弛",
        "PCIe Gen": "PCIe 代数",
        "PCIe Width": "PCIe 通道宽度",
        "Fan": "风扇",
        "Power": "功耗",
        "MEM total": "显存总量",
        "MEM used": "已用显存",
        "MEM free": "可用显存",
        "GPU clock": "GPU 频率",
        "MEM clock": "显存频率",
        "GPU utilization": "GPU 使用率",
        "MEM utilization": "显存使用率",
        "PCIe RX": "PCIe 接收",
        "PCIe TX": "PCIe 发送",
        "Recorders": "记录器",
        "Replayers": "回放器",
        "Timers -- Solver": "计时器——求解器",
        "Timers -- All Render": "计时器——全部渲染",
        "Timers -- Other": "计时器——其他",
        "BVH build": "BVH 构建",
        "Mount": "挂载",
        "Pivot To Cursor": "将枢轴移至光标",
        "Pivot To Ground": "将枢轴移至地面",
        "Always Show Pivot": "始终显示枢轴",
        "Zoom Input Axis": "缩放输入轴",
        "Pan Sensitivity": "平移灵敏度",
        "Pan Plane": "平移平面",
        "Pan (alt)": "平移（替代方式）",
        "Fly Sensitivity": "飞行灵敏度",
        "Show normals": "显示法线",
        "Liquid Particles": "液体粒子",
        "Sizing": "尺寸设置",
        "Whitewater Particles": "白水粒子",
        "Show SDF": "显示有符号距离场",
        "Ignore disabled forces": "忽略已禁用的力场",
        "Tiles": "分块",
        "Main Liquid": "主液体",
        "Select File To Import": "选择要导入的文件",
        "Visual type": "可视化类型",
        "Sparsity": "稀疏度",
        "Hide Empty": "隐藏空区域",
        "Slice Axis": "切片轴",
        "Slice offset": "切片偏移",
        "Bindings": "按键绑定",
        "WASD Fly Plane": "WASD 飞行平面",
        "Atmosphere LUT": "大气查找表",
        "Mip Level": "Mip 级别",
        "Cube Face": "立方体贴图面",
        "Draw as isocontours": "按等值线绘制",
        "Usage": "使用率",
        "Location: ": "位置： ",
        "Randomise:": "随机化：",
        "Liquid's appearance": "液体外观",
        "VAT info": "顶点动画纹理信息",
        "VAT geometry": "顶点动画纹理几何体",
        "VAT lookup texture": "顶点动画查找纹理",
        "VAT position texture": "顶点动画位置纹理",
        "VAT rotation texture": "顶点动画旋转纹理",
        "Out of memory error when writing VAT files": "写入顶点动画纹理文件时内存不足",
        "Timers -- Mesh->SDF": "计时器——网格转 SDF",
        "Timers -- PT": "计时器——路径追踪",
    },
}

COMMON_UI = {
    "3rd Party Licenses": "第三方许可协议",
    "3rd Party Licenses...": "第三方许可协议…",
    "Cubemap texture": "立方体贴图",
    "Library version: %v.%v": "库版本：%v.%v",
    "Product not found": "未找到产品",
    "Server ran out of memory": "服务器内存不足",
    "File has %v grid(s)": "文件包含 %v 个网格",
    "Grid name: %v": "网格名称：%v",
    "Mesh has %v UV channels. Only the first channel will be exported.": "网格有 %v 个 UV 通道，仅导出第一个通道。",
    "(Editing %d Nodes)": "（正在编辑 %d 个节点）",
    "%d days remaining": "剩余 %d 天",
    "%v Days Left": "剩余 %v 天",
    "Start: %f s\nEnd: %f s": "开始：%f 秒\n结束：%f 秒",
    "A fatal error occurred:\n%v: %v\nat %v": "发生严重错误：\n%v：%v\n位置：%v",
    "Could not verify authenticity of server": "无法验证服务器的真实性",
    "Retrieved trial information": "已获取试用信息",
    "Retrieved license information": "已获取许可证信息",
    "Could not retrieve license information: %v": "无法获取许可证信息：%v",
    "Using trial license valid for %v more day(s)": "正在使用试用许可证，剩余 %v 天",
    "Successfully fetched %d licenses.": "已成功获取 %d 个许可证。",
}
for _product in ("GeoGen", "IlluGen", "LiquiGen"):
    REVIEWED[_product].update(COMMON_UI)

COMMON_ERRORS = {
    "%s Crash Report": "%s 崩溃报告",
    "Out of activations": "激活次数已用尽",
    "Bad number of items in filename: %s": "文件名中的项目数量不正确：%s",
    "File has top-level tiles, which are not supported": "文件包含顶层分块，当前不支持。",
    "Grid has compression (%v), which is not supported": "网格使用了不支持的压缩方式（%v）。",
    "Grid has instance parent, which is not supported": "网格包含实例父级，当前不支持。",
    "Invalid magic number, is this really a VDB file?": "文件标识无效；这确实是 VDB 文件吗？",
    "Unknown grid type: %v": "未知的网格类型：%v",
    "Unsupported file version %v": "不支持的文件版本 %v",
    "Failed to load Ogawa archive %v": "无法加载 Ogawa 归档 %v",
}
for _product in REVIEWED:
    REVIEWED[_product].update(COMMON_ERRORS)


if __name__ == "__main__":
    total = 0
    for name, entries in REVIEWED.items():
        count = apply(name, entries)
        print(f"{name}: {count} manually reviewed translations")
        total += count
    print(f"Total: {total}")
