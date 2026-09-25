# LiquiGen 中文显示

安装包位于本地 `dist/LiquiGenChineseInstaller.exe`。安装时选择包含 `LiquiGen.exe` 的目录，之后从“LiquiGen 中文版”快捷方式启动。可在安装过程中选择关联 `.liquigen` 工程；卸载入口位于 Windows“已安装的应用”。

补丁只替换屏幕显示文字与字体，不改动原程序和工程。当前本机版本已验证首页、`animated_gravity_force.liquigen` 预设的流体节点和节点图翻译。仍有未收录的节点参数和提示，词典正在逐批人工补全。软件更新若改变文字函数或字体资源，中文版启动器会停止加载并显示错误，原版入口不受影响。

正式词典在 `source/dictionaries` 和 `../shared/dictionaries`；`carryover.candidate.json` 是未直接加载的参考候选。安装包及可再生成的中间文件分别在 `dist`、`build`。
