#include "ui/CheckBoxDelegate.h"

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QStyleOptionButton>

void CheckBoxDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                             const QModelIndex &index) const
{
    QStyleOptionViewItem opt(option);
    initStyleOption(&opt, index);

    const QWidget *widget = opt.widget;
    QStyle *style = widget ? widget->style() : QApplication::style();

    // Paint the background manually (base / alternate base only): going
    // through the style would add selection/hover accents (e.g. the blue
    // indicator bar of the Windows 11 style).
    const bool alternate = opt.features & QStyleOptionViewItem::Alternate;
    painter->fillRect(option.rect,
                      alternate ? opt.palette.alternateBase() : opt.palette.base());

    if (!(index.flags() & Qt::ItemIsUserCheckable))
        return;

    const bool checked =
        index.data(Qt::CheckStateRole).toInt() == Qt::Checked;

    QStyleOptionButton box;
    box.state = QStyle::State_Enabled | (checked ? QStyle::State_On : QStyle::State_Off);
    const QRect indicator = style->subElementRect(QStyle::SE_CheckBoxIndicator, &box, widget);
    box.rect = QRect(option.rect.x() + (option.rect.width() - indicator.width()) / 2,
                     option.rect.y() + (option.rect.height() - indicator.height()) / 2,
                     indicator.width(), indicator.height());
    style->drawPrimitive(QStyle::PE_IndicatorCheckBox, &box, painter, widget);
}

bool CheckBoxDelegate::editorEvent(QEvent *event, QAbstractItemModel *model,
                                   const QStyleOptionViewItem &option, const QModelIndex &index)
{
    Q_UNUSED(option);
    if (!(index.flags() & Qt::ItemIsUserCheckable) || !(index.flags() & Qt::ItemIsEnabled))
        return false;

    auto toggle = [&]() {
        const bool checked = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
        model->setData(index, checked ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
    };

    switch (event->type()) {
    case QEvent::MouseButtonRelease: {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton) {
            toggle();
            return true;
        }
        return false;
    }
    case QEvent::MouseButtonDblClick:
        return true; // swallow, never open an editor
    case QEvent::KeyPress: {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Space || ke->key() == Qt::Key_Select) {
            toggle();
            return true;
        }
        return false;
    }
    default:
        return false;
    }
}
