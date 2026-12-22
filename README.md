# OpenCV 图像预处理 Demo

Qt Widgets 桌面项目，版本 0.3.0.0。默认将算子编入主程序。可选 ImageOperators 共享库支持链接时和运行时两种加载方式。

![演示流程运行界面](preview.png)

## 快速演示

1. 启动程序，从「文件 → 加载流程」选择 [examples/workflow.json](examples/workflow.json)。加载只恢复配置。
2. 按 F5 执行全部。读图任务从流程目录读取 input.png，依次转灰度、高斯滤波、Otsu 二值化，保存到同目录的 output.png。再次执行会覆盖这个输出文件。
3. 选择第 4 项查看滤波后的输入，点击「显示结果」查看二值图。工具栏的「保存结果」单独导出所选任务的有效输出。
4. 选择第 3 项，在输入视图打开 ROI 菜单并拖动绘制矩形。勾选「仅在 ROI 内应用」，执行当前。再次运行全部可更新后续输出。

工具箱支持拖放和双击添加。列表支持上下拖动、勾选启用及右键复制、粘贴、删除。更改任务会清除该项和后续缓存。执行当前需要最近一个启用任务的有效输出，首项可用工具栏打开的原图，读取任务始终使用自身路径。执行全部遇错停止。停止在算子之间生效，已完成的写入保留。运行中可查看结果、缩放和平移。

## Windows 构建

建议使用 VS2015 Update 3、Qt 5.9.7 的 MSVC2015 x64 套件及同一工具链编译的 OpenCV 4.2.0。代码使用独立的 imgcodecs 模块，未适配 OpenCV 2.4。请使用与编译器、位数及运行库匹配的 OpenCV 包。以下为 x64 Native Tools 命令提示符中的 Release 示例，按实际安装位置和库名修改。也可在 Qt Creator 中打开 ImagePreprocessDemo.pro，设置同名环境变量。

```bat
set PATH=C:\Qt\5.9.7\msvc2015_64\bin;%PATH%
set OPENCV_DIR=C:/opencv/build
set OPENCV_LIB=C:/opencv/build/x64/vc14/lib/opencv_world420.lib
set PATH=C:\opencv\build\x64\vc14\bin;%PATH%
mkdir build
cd build
qmake ..\ImagePreprocessDemo.pro "CONFIG+=release" "CONFIG-=debug"
nmake
windeployqt --release release\ImagePreprocessDemo.exe
release\ImagePreprocessDemo.exe
```

OPENCV_DIR 下应有 include/opencv2。Debug 构建须改用 opencv_world420d.lib。分发时将匹配的 OpenCV 运行库放在 exe 旁，并安装 VC 运行库。EXE 和 DLL 版本资源见 version.rc 和 library.rc，CompanyName 暂用项目名 CVToolBox。目标 Windows 环境仍需实机编译和属性检查。

可选的 Windows 验收脚本见 [verify-windows.ps1](verify-windows.ps1)。在 VS2015 x64 开发者命令提示符设置上述环境变量后，从源码根目录运行 `powershell -NoProfile -File .\verify-windows.ps1`。脚本使用新的 build-win 目录，依次构建内置模式、QtTest、算子库、两种加载检查程序和对应主程序，并检查文件版本。请确保 qmake、nmake、cl、Qt 和 OpenCV 运行库均可访问。此脚本尚未在 Windows 运行。

## Linux 构建与测试

在 Debian 安装 g++、make、qtbase5-dev、qt5-qmake、libopencv-dev 和 pkg-config。已包含中英文 qm，修改 ts 后可用 Qt Linguist 的 lrelease 重新生成。

```sh
mkdir -p build tests-build
(cd build && qmake ../ImagePreprocessDemo.pro && make -j2)
./build/ImagePreprocessDemo
(cd tests-build && qmake ../ImagePreprocessDemo.pro CONFIG+=tests && make -j2 && QT_QPA_PLATFORM=offscreen ./DemoTests)
```

## 可选算子库

先在独立目录通过 qmake 构建 ImageOperators.pro，再在新的应用构建目录对 ImagePreprocessDemo.pro 使用以下参数之一。库、应用、测试需采用相同 ABI、编译器、Qt、OpenCV、运行库和构建类型。导出函数及版本号见 core.h，算子由创建模块销毁。IOperator 接口已变更，ABI 版本升至 2，必须同步重新构建主程序与算子库。

- `CONFIG+=implicit_load` 需要把 ImageOperators.lib 或 libImageOperators.so 及其版本链接放到应用构建目录中，再运行 qmake。运行时确保系统能找到共享库。
- `CONFIG+=explicit_load` 只需把 ImageOperators.dll 或 libImageOperators.so 放在可执行文件旁。首次执行时用 QLibrary 解析导出符号并检查版本。
- 可将主工程换成 plugincheck.pro 验证加载。默认使用隐式加载，显式模式加 `CONFIG+=explicit_load`。返回 0 代表线性变换输出符合预期。完整 QtTest 套件单独用内置模式构建。

## ROI 与输入约束

支持 8 位单通道灰度及三通道静态图片。透明通道和高位深输入会被拒绝。二值化、边缘和均衡要求灰度输入。RGB 和 HSV 之间需要先转 BGR。滤波核上限 99，形态学迭代上限 100。内存需求随图片大小和有效缓存任务数增长。

- 滚轮缩放，按中键或在选区外拖动平移，Esc 取消绘制。矩形及旋转矩形按对角拖出，圆和椭圆从中心拖出。多边形单击加点，双击闭合。
- 拖动区域内部移动，拖动控制点调整大小。旋转矩形上方的点控制角度，多边形右下方额外的点控制整体缩放。
- 每项保留一个像素坐标选区。默认只显示几何。启用 mask 后先计算整图，再将区域内结果写到输入副本。滤波可能参考区域外像素。读写、转灰度和颜色转换不开放掩膜。
- 换图后不缩放已有选区。越界时切回输入视图，清除或重绘选区。

## 配置与代码

两种 JSON 均使用 UTF-8 和 schemaVersion 1。示例 [toolbox.json](examples/toolbox.json) 仅保留演示使用的工具，重启恢复内置全套。typeId 取 core.cpp 注册名的小写。加载时相对路径以配置目录为基准，保存已解析的路径时使用绝对路径。流程不保存像素或缓存。使用外部流程前请检查保存任务的输出路径。

- [mainwindow.ui](mainwindow.ui) 是主窗口布局，运行时由 mainwindow.cpp 调用 setupUi。工具箱、任务列表与图像视图分别提升为 Toolbox、TaskList 和 ImageView。Designer 预览使用 Qt 基类，参数、任务、图像和 ROI 在运行时填充。
- core.h 定义 TaskSpec、RoiSpec、ImageFrame、IOperator、OperatorRegistry 与 ConfigStore。core.cpp 实现注册描述、参数校验及图像读写，configstore.cpp 负责配置，roispec.cpp 负责几何和序列化。
- operators.cpp 实现 15 个具体算子类和工厂，execution.cpp 负责统一执行和可选掩膜合成。
- controller.h / controller.cpp 管理任务、结果缓存、运行快照、取消及读写原图。工具栏的读写使用临时请求，不插入任务列表。
- taskwidgets.h 实现拖放，view.cpp 管理图像、缩放和场景交互，roiitem.cpp 实现五类图元。
- 测试与验收见 [TESTING.md](TESTING.md)，需求对应关系见 [CONSISTENCY.md](CONSISTENCY.md)。

## 配置示例和兼容性

流程的 tasks 按执行顺序排列。每个任务以 id 存储 UUID，以 typeId 存储小写算子标识。缺省的参数使用注册器默认值。roi 可以省略或设为 {}。矩形使用 x、y、width、height，旋转矩形使用 cx、cy、width、height、angleDeg，圆使用 cx、cy、radius，椭圆使用 cx、cy、rx、ry，多边形使用 points 数组，顶点为 [x,y]。形状标识依次为 rect、rotated、circle、ellipse、polygon。

说明书第 8 节的 enabled 表示启用图形。可选字段 mask 仅在勾选局部处理时写入，省略表示不进行掩膜合成。该选项沿用已有工程的配置扩展，尚待评审确认。
