# OpenCV 图像预处理 Demo 设计一致性检查

核对依据为《OpenCV 图像预处理 Demo 软件设计说明书》V0.3（第二次修订）的正文、类图和时序图。目标版本按使用者补充固定为 Qt 5.9.7 与 OpenCV 4.2.0。检查使用当前源码包，历史提交 f15cb66 仅用于对比。

**结论**　已落实主要架构、数据结构和功能约定。Linux 同版本依赖的自动化测试通过。Windows/VS2015 平台验收尚未完成。本文记录实际检查范围，不代表评审通过。

## 按设计章节核对

| 文档 | 对应实现及检查结果 |
| --- | --- |
| §1、§2 架构 | 界面为 MainWindow 与 ImageView，控制层为 TaskController，执行层为 TaskWorker，算子层为 OperatorRegistry 与 IOperator，配置层为 ConfigStore。配置不访问 QWidget，也不执行 OpenCV 算子。 |
| §3 布局与操作 | mainwindow.ui 由 uic 生成界面。三个 QSplitter、树、列表、QFormLayout、QGraphicsView、日志与状态栏均已接入。菜单和工具栏共享 QAction。未选择任务或无输入时禁止绘制，导出要求当前有效结果。六个菜单按原型截图补充。 |
| §4 数据结构 | core.h 和 controller.h 包含 TaskSpec、RoiSpec、ImageFrame、PixelFormat、ExecutionRequest 和 TaskResult。taskId 采用 QUuid，序列化为 id。请求含 runId、mode、tasks、input、cancelToken。参数为 QVariantMap，ROI 几何为值对象。 |
| §5 算子 | core.cpp 的描述表与 operators.cpp 的工厂以小写 typeId 关联。15 个具体类分别实现处理，公用基类实现 validate、supportsRoi 和 execute。注册测试为每个类型创建两个实例，并校验默认参数及非法键。 |
| §6 任务 | taskwidgets.h 的 MIME 主字段传 typeId，辅助索引区分同类工具的预设。TaskController 统一校验、复制、粘贴、增删、移动和失效处理。单步仅取最近启用前序的输出，读图可独立运行。全部执行跳过禁用项，失败即停止。 |
| §7 ROI | ImageView 使用场景及像素图元，坐标经 mapToScene 和 mapFromScene 转换。roiitem.cpp 中五种 RoiItem 子类负责控制点与几何调节。shape、boundingRect 和 prepareGeometryChange 管理命中和重绘。换图保留像素坐标并检查边界。 |
| §8 配置 | ConfigStore 在临时 JSON 结构中校验版本、类型、UUID、参数、选区、未知字段及相对路径。QSaveFile 原子写入。流程加载清空旧源和缓存，询问是否载入源图，不自动运行。工具箱实例与已有任务分离。 |
| §9 线程 | QObject Worker 移入可复用的 QThread，跨线程的请求、结果、结束信号采用排队连接。运行前克隆输入，按 ID 过滤消息，使用原子标志在算子边界取消。关闭先取消，收到结束信号再退出并等待线程。工具栏打开和导出采用独立的临时读写请求。 |
| §10 辅助功能 | Qt Linguist 双语资源、LanguageChange、retranslateUi、版本资源及两种库加载方式已实现。日志记录时间、级别、runId、taskId、durationMs 及状态或异常原因，结束汇总成功、失败和取消数量。非运行事件使用 runId=0，非任务事件用 taskId=-。 |
| §11、§12 验收与交付 | TESTING.md 记录 T01～T10 用例与限制。源码包含示例、翻译、资源、构建说明和 Windows 验证脚本。公司规范、评审意见、最大图像尺寸和性能阈值未替用户确定。 |

## 实现约定与待确认项

- 设计说明书中的主界面是概念图。使用工作区的 Designer 模板和用户截图重建了运行界面，未取得用户电脑上的最终 .ui 文件。实际程序通过 QGraphicsView 展示图像，参数按类型动态生成。
- §7.3 的掩膜属于待确认方案，默认关闭。roi.enabled 控制图形，另设可选 roi.mask，只有为 true 才写入配置。原文的 schemaVersion 1 示例可直接读取。启用掩膜时，先全图计算，再对同尺寸、同类型、同色彩格式的结果合成。读写及格式转换禁止此操作。
- 形态学的五种操作共用 MorphologyOperator，通过 operation 选择。彩色转换由 ColorOperator 按输入标记及目标格式执行。每个工具实例拥有独立任务 ID 和参数。
- 核大小上限 99，迭代上限 100，属于实现取值。首版只接收 8 位单通道或三通道静态图。版本资源中的 CompanyName 使用 CVToolBox，正式发布前需要公司确认。
- ABI 从 1 改为 2，必须重编两端。旧库无法与新接口混用。版本号按评审稿保留 0.3.0.0。
- 尚未执行 Windows 原生编译、文件属性检查和原生交互验收。若需要签署完整验收，须记录这些实测结果及评审决议。
