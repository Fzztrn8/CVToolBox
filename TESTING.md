# 测试与验收记录

本轮测试覆盖设计稿 V0.3。主验证环境为 Debian 13 x86_64、GCC 14.2、Qt 5.9.7 和 OpenCV 4.2.0，采用 C++14、qmake 及 Qt offscreen。QtTest 首行的 GCC 5.3.1 是 Qt 预编译包使用的编译器。OpenCV 按 core、imgproc、imgcodecs 构建。复测环境为 Qt 5.15.15 与 OpenCV 4.10.0。

两组均报告 **17 通过、0 失败、0 跳过**，其中 15 个业务测试，另有初始化和清理各一项。主环境额外重复运行三次均通过。offscreen 的 propagateSizeHints 警告为平台插件提示，原始结果保留在下方。

| 计划 | 检查结果和证据 |
| --- | --- |
| T01 / R01 | registryContract、pixels、workflowTest 和 fileActions 检查全部工厂、接口错误返回、部分越界输入、中文路径、灰度、线性、均衡、两种阈值、五种形态学、三种滤波、三种边缘和双向颜色转换。参考像素以 OpenCV 的无穷范数差为零核对。 |
| T02 / R02 | dragTest 模拟 typeId MIME 拖入，interfaceTest 验证重复添加的任务 ID 和参数相互独立。 |
| T03 / R03 | controllerContract、menuAndLogging、dragTest 和 workflowTest 覆盖 QAction 复制粘贴删除、重排回调及缓存失效。尚未在 Windows 手动执行右键和系统鼠标拖动。 |
| T04 / R04 | controllerContract、workflowTest、fileActions 覆盖单步请求快照与克隆输入、前序缺失、无启用任务、读写失败、失败停止、跳过、重跑、导出保留缓存。五步演示输出与直接调用参考逐像素一致。 |
| T05 / R05 | shapes 对五种图形模拟绘制、命中、移动、缩放、旋转矩形调角，检查视图缩放不改变几何及掩膜内外采样。roiInputAndMasks 对矩形逐像素比对全图及掩膜输出、输入不变、拒绝不支持的格式转换及换图越界。 |
| T06 / R06 | config、documentExamples 及 controllerContract 验证两类 JSON 往返、相对路径、重复 UUID、错误版本、未知类型或字段、缺省参数、非法 ROI、损坏 JSON 及替换失败保留状态。 |
| T07 / R07 | threadedUi 运行 1536×1024 高斯任务时从 GUI 触发缩放及取消。cancellationBoundary 验证已完成结果保留且后续文件未写入。stop、interfaceTest 和 workflowTest 覆盖重复提交、停止和关闭。未制定性能合格线。 |
| T08 / R08 | 通过 MinGW windres 编译 version.rc 和 library.rc 为 Windows 资源并读回产品名、描述、公司、原始文件名、版权和两个版本字段，均与源码匹配。尚未检查 MSVC 链接后的 EXE、DLL 文件属性。 |
| T09 / R09 | interfaceTest、menuAndLogging 验证六菜单、状态互锁、日志字段、语言切换前后流程相同、调整窗口后生成 preview.png。未覆盖 Windows 高 DPI 显示。 |
| T10 / E01 | 在 Qt 5.9.7 和 OpenCV 4.2.0 下分别构建并启动内置、隐式链接及显式加载主程序。两种 PluginCheck 均返回 0，线性变换符合预期。显式模式缺库和 ABI 为 0 的测试库均返回 1 并给出对应错误。使用的是 Linux 共享库，Windows 实测待补。 |

## 修复与复查

- FIX-01　任务结构、参数接口、注册表和具体算子已按类图拆分。原先的 ABI 1 已失效。
- FIX-02　原先集中在视图内的图形调节拆成五个图元类。缩放和边界测试通过。
- FIX-03　工具箱拖放改传 typeId，额外保留预设索引。复制粘贴改由控制器赋予新 UUID。
- FIX-04　工具栏图像编解码从界面线程移到复用的 Worker。文件动作测试确认失败保留原始输入，导出不覆盖任务结果。
- FIX-05　日志补齐级别、标识、耗时和异常信息。补齐菜单和语言切换。
- FIX-06　Qt 5.9.7 编译暴露的 QTransform 头文件依赖已显式包含。主窗口拆分后重新运行 qmake，三个构建模式均通过。

## 主环境 QtTest 输出

```text
********* Start testing of DemoTests *********
Config: Using QtTest library 5.9.7, Qt 5.9.7 (x86_64-little_endian-lp64 shared (dynamic) release build; by GCC 5.3.1 20160406 (Red Hat 5.3.1-6))
PASS   : DemoTests::initTestCase()
PASS   : DemoTests::registryContract()
PASS   : DemoTests::controllerContract()
PASS   : DemoTests::fileActions()
PASS   : DemoTests::documentExamples()
QWARN  : DemoTests::menuAndLogging() This plugin does not support propagateSizeHints()
QWARN  : DemoTests::menuAndLogging() This plugin does not support propagateSizeHints()
PASS   : DemoTests::menuAndLogging()
PASS   : DemoTests::cancellationBoundary()
PASS   : DemoTests::pixels()
PASS   : DemoTests::config()
PASS   : DemoTests::workflowTest()
QWARN  : DemoTests::threadedUi() This plugin does not support propagateSizeHints()
QWARN  : DemoTests::threadedUi() This plugin does not support propagateSizeHints()
PASS   : DemoTests::threadedUi()
PASS   : DemoTests::roiInputAndMasks()
PASS   : DemoTests::stop()
QWARN  : DemoTests::dragTest() This plugin does not support propagateSizeHints()
QWARN  : DemoTests::dragTest() This plugin does not support propagateSizeHints()
PASS   : DemoTests::dragTest()
QWARN  : DemoTests::interfaceTest() This plugin does not support propagateSizeHints()
QWARN  : DemoTests::interfaceTest() This plugin does not support propagateSizeHints()
QWARN  : DemoTests::interfaceTest() This plugin does not support propagateSizeHints()
QWARN  : DemoTests::interfaceTest() This plugin does not support propagateSizeHints()
PASS   : DemoTests::interfaceTest()
PASS   : DemoTests::shapes()
PASS   : DemoTests::cleanupTestCase()
Totals: 17 passed, 0 failed, 0 skipped, 0 blacklisted, 2151ms
********* Finished testing of DemoTests *********
```
