#pragma once
#include <QtWidgets>
#include <functional>
class Toolbox : public QTreeWidget {
  public:
    explicit Toolbox(QWidget* parent = nullptr) : QTreeWidget(parent) {}

  private:
    void startDrag(Qt::DropActions) override {
        auto item = currentItem();
        if (!item || !item->parent())
            return;
        auto mime = new QMimeData;
        mime->setData("application/x-tool", item->data(0, Qt::UserRole + 1).toString().toUtf8());
        mime->setData("application/x-tool-index",
                      QByteArray::number(item->data(0, Qt::UserRole).toInt()));
        QDrag drag(this);
        drag.setMimeData(mime);
        drag.exec(Qt::CopyAction);
    }
};
class TaskList : public QListWidget {
    void startDrag(Qt::DropActions) override {
        if (currentRow() < 0)
            return;
        auto mime = new QMimeData;
        mime->setData("application/x-task", QByteArray::number(currentRow()));
        QDrag drag(this);
        drag.setMimeData(mime);
        drag.exec(Qt::CopyAction);
    }

  public:
    std::function<void(int, int, bool)> dropped;
    std::function<int(QString, int)> resolveTool;
    explicit TaskList(QWidget* parent = nullptr) : QListWidget(parent) {
        setDragDropMode(DragDrop);
        setDefaultDropAction(Qt::MoveAction);
        setDropIndicatorShown(true);
    }
    void dragEnterEvent(QDragEnterEvent* e) override {
        if (e->source() == this || e->mimeData()->hasFormat("application/x-tool"))
            e->acceptProposedAction();
    }
    void dragMoveEvent(QDragMoveEvent* e) override { e->acceptProposedAction(); }
    void dropEvent(QDropEvent* e) override {
        auto item = itemAt(e->pos());
        int i = item ? row(item) + int(e->pos().y() > visualItemRect(item).center().y()) : count();
        bool internal = e->source() == this;
        if (!internal && !e->mimeData()->hasFormat("application/x-tool"))
            return;
        bool ok = false;
        int hint = e->mimeData()->data("application/x-tool-index").toInt(&ok);
        int from = internal ? e->mimeData()->data("application/x-task").toInt()
                            : resolveTool(QString::fromUtf8(e->mimeData()->data("application/x-tool")),
                                          ok ? hint : -1);
        if (from < 0)
            return;
        // Own the reorder, prevent the base view from removing the source.
        e->setDropAction(Qt::CopyAction);
        e->accept();
        dropped(from, i, internal);
    }
};
