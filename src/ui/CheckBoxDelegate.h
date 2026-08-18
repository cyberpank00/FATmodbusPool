#pragma once

#include <QStyledItemDelegate>

// Delegate that renders a centered check box for a boolean (CheckStateRole)
// column. It toggles on click/space, never opens an editor, and does not draw
// selection/hover highlighting.
class CheckBoxDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
    bool editorEvent(QEvent *event, QAbstractItemModel *model,
                     const QStyleOptionViewItem &option, const QModelIndex &index) override;
    QWidget *createEditor(QWidget *, const QStyleOptionViewItem &,
                          const QModelIndex &) const override {
        return nullptr; // no input field
    }
};
