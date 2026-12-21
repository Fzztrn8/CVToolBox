# 验证记录

在 Debian 13 x86_64、GCC 14.2、Qt 5.15.15、OpenCV 4.10.0 环境使用 qmake 和 C++14 编译。QtTest 使用 offscreen 平台，图像样本由固定种子产生。另用 examples/workflow.json 加载演示图片，将输出路径改到临时目录后执行并截取 preview.png。

| 验证项 | 实测结果 |
| --- | --- |
| T01 算子 | 灰度、线性、二值化、五种形态学操作、三种滤波、三种边缘、均衡、颜色转换与 OpenCV 参考结果逐像素一致。非法中值核、阈值顺序及彩色 Canny 被拒绝。 |
| T02 / T03 任务 | 模拟 MIME 拖入多次产生独立 ID，编辑参数互不影响。重排回调、插入、移除和下游缓存失效通过。未实机拖动系统鼠标或逐项操作右键菜单。 |
| T04 执行 | 中文路径读写、五步流程 PNG 比对、前序缺失、单步重跑、禁用、失败停止通过。 |
| T05 ROI | 模拟鼠标绘制、移动、缩放五种选区及旋转矩形角度调整，检查掩膜内外采样点及换小图时的越界拒绝。 |
| T06 配置 | 工具箱及流程往返、参数补全、错误版本、损坏 JSON、未知算子和重复 ID 检查通过。 |
| T07 异步 | 拒绝重复启动、取消后末项无结果、运行时请求关闭并等待退出通过。未做大图压力测试。 |
| T08 版本 | 已提供 Windows 资源。未在 Windows 编译或检查文件属性。 |
| T09 界面 | 切换中英文后按钮更新、流程保持一致，窗口调整后已检查截图。offscreen 提示不支持 propagateSizeHints，不影响断言。 |
| T10 扩展 | Linux 下分别构建并运行隐式链接和 QLibrary 显式加载检查程序，线性算子结果正确。移除显式加载库及换成 API 版本 0 的测试库后均正常报告失败。Windows DLL 仍待验证。 |

## QtTest 原始记录

```text
QStandardPaths: XDG_RUNTIME_DIR not set, defaulting to '/tmp/runtime-agent'
********* Start testing of DemoTests *********
Config: Using QtTest library 5.15.15, Qt 5.15.15 (x86_64-little_endian-lp64 shared (dynamic) release build; by GCC 14.2.0), debian 13
PASS   : DemoTests::initTestCase()
PASS   : DemoTests::pixels()
PASS   : DemoTests::config()
PASS   : DemoTests::workflowTest()
PASS   : DemoTests::stop()
QWARN  : DemoTests::dragTest() This plugin does not support propagateSizeHints()
PASS   : DemoTests::dragTest()
QWARN  : DemoTests::interfaceTest() This plugin does not support propagateSizeHints()
QWARN  : DemoTests::interfaceTest() This plugin does not support propagateSizeHints()
QWARN  : DemoTests::interfaceTest() This plugin does not support propagateSizeHints()
QWARN  : DemoTests::interfaceTest() This plugin does not support propagateSizeHints()
PASS   : DemoTests::interfaceTest()
PASS   : DemoTests::shapes()
PASS   : DemoTests::cleanupTestCase()
Totals: 9 passed, 0 failed, 0 skipped, 0 blacklisted, 539ms
********* Finished testing of DemoTests *********
```
