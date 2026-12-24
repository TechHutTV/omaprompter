#pragma once

#include <QColor>
#include <QPointer>
#include <QQuickItem>

#include "prompter.h"

// The moving text. It fills a stage and draws the lines of the prompter's
// layout that are on it. Between frames only one offset changes, so a long
// script scrolls as cheaply as a short one.
class PromptText : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(Prompter *prompter READ prompter WRITE setPrompter NOTIFY prompterChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)

public:
    explicit PromptText(QQuickItem *parent = nullptr);

    Prompter *prompter() const { return m_prompter; }
    void setPrompter(Prompter *prompter);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);

signals:
    void prompterChanged();
    void colorChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;

private:
    QPointer<Prompter> m_prompter;
    QColor m_color = Qt::white;
    QMetaObject::Connection m_frames;
};
