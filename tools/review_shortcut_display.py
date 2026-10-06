"""Reviewed command-ID display labels confirmed by IlluGen screenshots."""
import re
from audit_ui_coverage import ROOT, OUT, PRODUCTS, analysis, read, write
from formal_dictionary import load_dictionary, save_dictionary

REVIEWED = '''
export-all=全部导出
open-export-variations=打开变体导出
reset-timeline-zoom=重置时间轴缩放
reset-curve-editor-zoom=重置曲线编辑器缩放
toggle-debug=切换调试界面
toggle-profiler=切换性能分析器
toggle-software-cursor=切换软件光标
toggle-input-feedback=切换输入反馈
toggle-application-fullscreen=切换应用全屏
toggle-jason-sharex-mode=切换 Jason ShareX 模式
create-next-node=创建下一个节点
open-node-menu=打开节点菜单
select-connected-wired=选择通过连线连接的节点
export-graph-to-svg=将节点图导出为 SVG
toggle-color-theme-editor=切换配色主题编辑器
toggle-odin-inspector=切换 Odin 检查器
toggle-resource-inspector=切换资源检查器
toggle-measuring-tool=切换测量工具
toggle-technique-inspector=切换渲染技术检查器
toggle-verbose-mode=切换详细信息模式
toggle-hot-reload-mode=切换热重载模式
toggle-timeline=切换时间轴
toggle-gizmos=切换操纵器显示
copy-viewport-to-clipboard=将视口复制到剪贴板
toggle-node-graph-minimap=切换节点图小地图
toggle-water-preview=切换水面预览
toggle-water=切换水面显示
toggle-lighting=切换光照
toggle-preview-matrix=切换预览矩阵
toggle-node-graph-gpu-timings=切换节点图 GPU 耗时显示
toggle-retrigger_capture=切换重新触发捕获
toggle-verbose-capture=切换详细捕获
toggle-auto-refresh=切换自动刷新
toggle-solver-tuner=切换求解器调优面板
toggle-diagnostics-panel=切换诊断面板
toggle-path-tracer=切换路径追踪器
ui-profiler-up-parent=在性能分析器中返回父级
switch-tab-to-favorites=切换到收藏选项卡
fit-timeline-view-to-all=使时间轴显示全部内容
fit-timeline-view-to-selected=使时间轴显示选中内容
switch-tab-to-parameters=切换到参数选项卡
search-node-graph=搜索节点图
search-section=搜索分区
render-preview-default-zoom=恢复渲染预览默认缩放
switch-tab-to-viewport=切换到视口选项卡
switch-tab-to-render=切换到渲染选项卡
switch-tab-to-export=切换到导出选项卡
search-node-details=搜索节点详情
search-timeline=搜索时间轴
jui-debug-trap-next-pressed=在下一次按下控件时触发 JUI 调试断点
force-play=强制播放
force-quit=强制退出
align-top=顶部对齐
align-left=左侧对齐
align-right=右侧对齐
align-bottom=底部对齐
convert-to-subgraph=转换为子图
extract-delete=移除节点并衔接连线
swap-first-two-inputs=交换前两个输入
go-to-parent-graph=返回父级节点图
randomize-selected-node-parameters=随机化选中节点的参数
manipulator-tool=操纵器工具
spline-tool-2=样条工具 2
snap-spline-small=样条小步长吸附
spline-xfrm=样条变换
snap-spline-large=样条大步长吸附
modulation-toggle=切换调制
switch-to-diagnostics-panel-models-tab=切换到诊断面板的模型选项卡
_Inherited=继承
_Reference=引用
toggle-viewport-vertices=切换视口顶点显示
toggle-viewport-normals=切换视口法线显示
toggle-viewport-vertices-indices=切换视口顶点索引显示
toggle-viewport-points=切换视口点显示
toggle-viewport-points-indices=切换视口点索引显示
toggle-viewport-wireframe=切换视口线框显示
set-viewport-rendering-hemispheric=将视口渲染设为半球光照
set-viewport-rendering-uv-grid-checker=将视口渲染设为 UV 棋盘格
set-viewport-rendering-uv-grid=将视口渲染设为 UV 网格
set-viewport-rendering-vertex_color=将视口渲染设为顶点颜色
toggle-viewport-striped-lines=切换视口条纹线显示
toggle-viewport-red_outside=切换视口范围外红色标记
toggle-viewport-tiling=切换视口平铺显示
toggle-viewport-bilinear=切换视口双线性过滤
toggle-viewport-histogram=切换视口直方图
toggle-manipulator-worldspace=切换操纵器世界坐标模式
select-spline-connected=选择相连的样条
toggle-spline-linear=切换样条线性模式
split-spline-selection=拆分选中的样条
join-spline-selection=连接选中的样条
toggle-viewport-color-meter=切换视口颜色测量器
toggle-final-preview=切换最终预览
set-viewport-rendering-raymarch=将视口渲染设为光线步进
set-viewport-rendering-pathtracing=将视口渲染设为路径追踪
set-viewport-quality-ultra=将视口质量设为极高
toggle-viewport-fly-mode=切换视口飞行模式
toggle-viewport-tiles-main=切换视口主流体瓦片显示
toggle-viewport-tiles-ww-only=切换视口仅白水瓦片显示
_From_parent=来自父级
_From_graph=来自节点图
'''


def main():
    reviewed = dict(x.split('=',1) for x in REVIEWED.strip().splitlines())
    for value in (512,1024,2048,4096,8192,16384):
        reviewed['set-planet-resolution-'+str(value)]='将行星分辨率设为 '+str(value)
    for value in (1,2,4,8,16,32):
        reviewed['set-meters_per_pixel-'+str(value)]='将每像素米数设为 '+str(value)
    for value in (256,512,1024,2048,4096,8192):
        reviewed['set-terrain_size-'+str(value)]='将地形尺寸设为 '+str(value)
    report = {}
    for product in PRODUCTS:
        native = {x['text'] for x in read(analysis(product)/'odin-strings.json')}
        existing = load_dictionary(product)['translations']
        additions, evidence = {}, []
        for raw,target in reviewed.items():
            if raw not in native:
                continue
            label = re.sub('[-_]+',' ',raw).strip().title()
            if label in existing:
                continue
            additions[label]=target
            evidence.append({'native':raw,'display':label,'translation':target})
        save_dictionary(ROOT/product/'source/dictionaries/dictionary_zh.json',{'translations':additions})
        report[product]=evidence
        print(product,len(additions),'added')
    write(OUT/'shortcut-display-review.json',report)


if __name__=='__main__':
    main()
