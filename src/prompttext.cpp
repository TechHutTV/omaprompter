#include "prompttext.h"

#include <QHash>
#include <QMatrix4x4>
#include <QQuickWindow>
#include <QSGTextNode>
#include <QSGTransformNode>

namespace {

struct ScrollNode : QSGTransformNode {
    QHash<int, QSGTextNode *> lines; // by their number in the layout
    int revision = -1;
    QColor color;
};

} // namespace

PromptText::PromptText(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
}

void PromptText::setPrompter(Prompter *prompter) {
    if (prompter == m_prompter)
        return;
    if (m_prompter)
        m_prompter->disconnect(this);
    m_prompter = prompter;
    if (m_prompter)
        connect(m_prompter, &Prompter::moved, this, &QQuickItem::update);
    update();
    emit prompterChanged();
}

void PromptText::setColor(const QColor &color) {
    if (color == m_color)
        return;
    m_color = color;
    update();
    emit colorChanged();
}

void PromptText::itemChange(ItemChange change, const ItemChangeData &data) {
    if (change == ItemSceneChange) {
        disconnect(m_frames);
        // Each frame on screen asks for the next one while the text moves, so
        // every window keeps its own monitor's pace.
        if (data.window)
            m_frames = connect(data.window, &QQuickWindow::frameSwapped, this, [this] {
                if (m_prompter && m_prompter->moving())
                    update();
            }, Qt::QueuedConnection);
    }
    QQuickItem::itemChange(change, data);
}

QSGNode *PromptText::updatePaintNode(QSGNode *old, UpdatePaintNodeData *) {
    // The GUI thread waits while this runs, so the layout holds still.
    auto *scroll = static_cast<ScrollNode *>(old);
    if (!m_prompter) {
        delete scroll;
        return nullptr;
    }
    if (!scroll)
        scroll = new ScrollNode;

    const PromptLayout &layout = m_prompter->layout();
    if (scroll->revision != layout.revision() || scroll->color != m_color) {
        while (QSGNode *line = scroll->firstChild()) {
            scroll->removeChildNode(line);
            delete line;
        }
        scroll->lines.clear();
        scroll->revision = layout.revision();
        scroll->color = m_color;
    }

    const QPointF origin = m_prompter->textOrigin();
    QMatrix4x4 matrix;
    matrix.translate(float(origin.x()), float(origin.y()));
    scroll->setMatrix(matrix);

    // The lines on the stage, and one either side for letters that reach out
    // of their line.
    const auto &lines = layout.lines();
    const double margin = layout.lineHeight();
    const int first = lines.isEmpty() ? 0 : layout.lineAt(-origin.y() - margin);
    const int last = lines.isEmpty() ? -1 : layout.lineAt(-origin.y() + height() + margin);
    for (auto it = scroll->lines.begin(); it != scroll->lines.end();) {
        if (it.key() < first || it.key() > last) {
            scroll->removeChildNode(it.value());
            delete it.value();
            it = scroll->lines.erase(it);
        } else {
            ++it;
        }
    }
    for (int i = first; i <= last; ++i) {
        const auto &line = lines[i];
        if (line.index < 0 || scroll->lines.contains(i))
            continue;
        QTextLayout *text = layout.textLayout(line.block);
        QSGTextNode *node = window()->createTextNode();
        // Outlines drawn by the GPU: letters this large lose their corners in
        // the default renderer, which scales them up from small ones.
        node->setRenderType(QSGTextNode::CurveRendering);
        node->setColor(m_color);
        // Drawn by the line, so one endless paragraph costs no more than many.
        node->addTextLayout(QPointF(0, line.y + line.inset - text->lineAt(line.index).y()), text, -1, -1, line.index, 1);
        scroll->appendChildNode(node);
        scroll->lines.insert(i, node);
    }
    return scroll;
}
