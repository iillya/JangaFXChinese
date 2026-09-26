"""Publish manually translated, exact installed node-preset display names.

These labels come from preset file stems rather than static executable strings.
Host project/preset files are never modified.
"""

import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
INSTALLED = Path("C:/Program Files/JangaFX")

REVIEWED = {
    "GeoGen": {
        "Advanced cracks": "高级裂纹",
        "Advanced sediments": "高级沉积",
        "Advanced snow filter": "高级积雪滤镜",
        "Alien landscape": "异星地貌",
        "Anisotropic stretch": "各向异性拉伸",
        "Average snow": "普通积雪",
        "Canyon": "峡谷",
        "Clean creases": "干净的褶皱",
        "Cliff": "峭壁",
        "Crack": "裂纹",
        "Cracks 1": "裂纹 1",
        "Cracks 2": "裂纹 2",
        "Eroded terrain": "侵蚀地形",
        "Heavy snow": "厚积雪",
        "High frequencies Voronoi": "高频沃罗诺伊",
        "High frequencies perlin": "高频柏林噪声",
        "Island": "岛屿",
        "Large creases": "宽大褶皱",
        "Light and soft": "轻微柔和",
        "Light and windy": "轻微风蚀",
        "Light edge erosion": "轻微边缘侵蚀",
        "Line breaks": "线条断裂",
        "Max spikes": "最大尖峰",
        "More sediment": "更多沉积物",
        "Mountain 1": "山脉 1",
        "Mountain 2": "山脉 2",
        "Mountain ridges": "山脊",
        "Mountains": "群山",
        "Natural": "自然",
        "Natural creases": "自然褶皱",
        "Natural ground": "自然地面",
        "Natural rocks": "自然岩石",
        "Random cracks": "随机裂纹",
        "Reference mesh": "参考网格",
        "Ridges sharpening": "山脊锐化",
        "Rocky ground": "岩石地面",
        "Rolling downhill": "沿坡滚落",
        "Sand erosion": "沙地侵蚀",
        "Sand pile": "沙堆",
        "Sharp edges": "锐利边缘",
        "Sharp ridges": "锐利山脊",
        "Sharp shore": "陡峭海岸",
        "Simple bulge": "简单隆起",
        "Small rocks": "小岩石",
        "Soft and smooth": "柔和光滑",
        "Soft shore": "平缓海岸",
        "Soft valleys": "平缓山谷",
        "Spiky": "尖刺状",
        "Steep erosion": "陡坡侵蚀",
        "Sticky rocks": "黏附岩石",
        "Strong erosion": "强烈侵蚀",
        "Strong steep slope": "陡峭坡面",
        "Terraced slope": "梯田式坡面",
        "Terrain": "地形",
        "Valley": "山谷",
        "Venous erosion": "脉络状侵蚀",
        "Venous flow": "脉络状流动",
        "Volcano": "火山",
        "Wide flat beach": "宽阔平坦的海滩",
    },
    "IlluGen": {
        "Advanced scratches": "高级划痕",
        "Angular Gradient 1": "角度渐变 1",
        "Angular Gradient 2": "角度渐变 2",
        "Angular Gradient 3": "角度渐变 3",
        "Bevel": "倒角",
        "Blend Add": "混合：相加",
        "Blend Add Sub": "混合：加减",
        "Blend Alpha": "混合：Alpha",
        "Blend Burn": "混合：颜色加深",
        "Blend Dodge": "混合：颜色减淡",
        "Blend Hardlight": "混合：强光",
        "Blend Max Lighten": "混合：最大值变亮",
        "Blend Min Darken": "混合：最小值变暗",
        "Blend Mix": "混合：混合",
        "Blend Multiply": "混合：正片叠底",
        "Blend Overlay": "混合：叠加",
        "Blend Screen": "混合：滤色",
        "Blend Softlight": "混合：柔光",
        "Bowl": "碗形",
        "Braided Cable": "编织缆线",
        "Capsule": "胶囊体",
        "Cauliflower": "花椰菜状",
        "Clouds": "云层",
        "Coarse and lighter": "粗糙且较亮",
        "Comparer": "比较器",
        "Crystal noise": "晶体噪声",
        "Cube - Box": "立方体—盒体",
        "Cubist": "立体主义",
        "Cyan": "青色",
        "Darker": "更暗",
        "Diamond": "菱形",
        "Disk": "圆盘",
        "Donut": "甜甜圈",
        "Dripping paint filter": "滴落颜料滤镜",
        "Entangled": "缠绕",
        "Erode": "侵蚀",
        "Extended Polka Dots": "扩展圆点图案",
        "Fire ramp": "火焰渐变",
        "Fractal Quincunx": "分形梅花形排列",
        "Gabor": "加博尔噪声",
        "High Frequencies": "高频细节",
        "Horizontal Gradient 1": "水平渐变 1",
        "Horizontal Gradient 2": "水平渐变 2",
        "Horizontal Gradient 3": "水平渐变 3",
        "Ice ramp": "冰霜渐变",
        "Invert Inverse": "反相的反相",
        "Linear_to_sRGB": "线性空间转 sRGB",
        "Many Stars": "繁星",
        "Orange": "橙色",
        "Pentagon": "五边形",
        "Perlin": "柏林噪声",
        "Planar": "平面投影",
        "Plane": "平面",
        "Polar Disk": "极坐标圆盘",
        "Purple": "紫色",
        "Purple ramp": "紫色渐变",
        "Quantized Simplex": "量化单纯形噪声",
        "Quincunx Donut": "梅花形甜甜圈",
        "Radial Gradient": "径向渐变",
        "Regular Grid": "规则网格",
        "Regular Tiles": "规则平铺",
        "Rice": "米粒状",
        "Ring": "圆环",
        "Rocks": "岩石",
        "Rounded Square": "圆角方形",
        "Shard": "碎片",
        "Sharp Local": "局部锐利",
        "Sharpen": "锐化",
        "Shrink": "收缩",
        "Simplex": "单纯形噪声",
        "Soft Caustics": "柔和焦散",
        "Soft Global": "整体柔和",
        "Sphere": "球体",
        "Sphere Spiral": "球面螺旋",
        "Spiked": "尖刺状",
        "Spinning Top": "陀螺",
        "Square": "方形",
        "Square 2": "方形 2",
        "Star": "星形",
        "Strings": "细线",
        "Tiling hexagons": "平铺六边形",
        "Tornado": "龙卷风",
        "Triangle": "三角形",
        "Uniform - 0% gray": "均匀灰度—0%",
        "Uniform - 100% gray": "均匀灰度—100%",
        "Vertical Gradient 1": "垂直渐变 1",
        "Vertical Gradient 2": "垂直渐变 2",
        "Vertical Gradient 3": "垂直渐变 3",
        "Voronoi": "沃罗诺伊",
        "Voronoi edges": "沃罗诺伊边缘",
        "Whirl": "旋涡",
        "Yellow-Green ramp": "黄绿色渐变",
        "sRGB_to_Linear": "sRGB 转线性空间",
    },
}


def apply(product: str, reviewed: dict[str, str]) -> int:
    source = INSTALLED / product / "node_presets"
    observed = {path.stem for path in source.rglob("*.node_preset")}
    dictionary_dir = ROOT / product / "source" / "dictionaries"
    existing = {}
    paths = list(dictionary_dir.glob("dictionary_*_zh.json")) + list(
        (ROOT / "shared" / "dictionaries").glob("dictionary_*_zh.json")
    )
    for path in paths:
        existing.update(json.loads(path.read_text(encoding="utf-8"))["translations"])
    for key, value in reviewed.items():
        if key not in observed:
            raise ValueError(f"{product}: absent installed node preset: {key!r}")
        if not value.strip():
            raise ValueError(f"{product}: blank translation: {key!r}")
        if key in existing and existing[key] != value:
            raise ValueError(f"{product}: existing translation differs: {key!r}")
    output = dictionary_dir / "dictionary_node_presets_zh.json"
    payload = {
        "id": product.lower() + "-installed-node-presets-reviewed",
        "language": "zh-CN",
        "translations": dict(sorted(reviewed.items())),
    }
    if output.is_file() and json.loads(output.read_text(encoding="utf-8")) == payload:
        return len(reviewed)
    output.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return len(reviewed)


if __name__ == "__main__":
    for name, terms in REVIEWED.items():
        print(name, apply(name, terms), "reviewed node presets")
