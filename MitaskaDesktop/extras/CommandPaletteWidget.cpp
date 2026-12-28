#include "CommandPaletteWidget.h"

#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QVBoxLayout>

namespace Mitaska {

CommandPaletteWidget::CommandPaletteWidget(
        CommandRegistry *registry,
        QWidget *parent)
    : QDialog(parent)
    , m_registry(registry) {
    setWindowTitle(QStringLiteral("Mitaska Command Palette"));
    setModal(false);
    resize(680, 520);

    auto *layout = new QVBoxLayout(this);

    auto *hint = new QLabel(
        QStringLiteral("Введите команду. F2 — добавить или удалить из избранного."),
        this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(QStringLiteral("Поиск команд…"));
    m_search->installEventFilter(this);
    layout->addWidget(m_search);

    m_results = new QListWidget(this);
    m_results->setUniformItemSizes(true);
    m_results->installEventFilter(this);
    layout->addWidget(m_results, 1);

    connect(m_search, &QLineEdit::textChanged, this, [this] {
        refresh();
    });

    connect(
        m_results,
        &QListWidget::itemActivated,
        this,
        &CommandPaletteWidget::executeItem);
}

void CommandPaletteWidget::openForAccount(const QString &accountKey) {
    m_accountKey = accountKey;
    m_search->clear();
    refresh();
    show();
    raise();
    activateWindow();
    m_search->setFocus();
}

bool CommandPaletteWidget::eventFilter(QObject *watched, QEvent *event) {
    if ((watched != m_search && watched != m_results) || event->type() != QEvent::KeyPress) {
        return QDialog::eventFilter(watched, event);
    }

    auto *key = static_cast<QKeyEvent *>(event);

    if (watched==m_search && key->key() == Qt::Key_Down) {
        m_results->setCurrentRow(
            qMin(m_results->currentRow() + 1, m_results->count() - 1));
        return true;
    }

    if (watched==m_search && key->key() == Qt::Key_Up) {
        m_results->setCurrentRow(qMax(m_results->currentRow() - 1, 0));
        return true;
    }

    if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
        executeItem(m_results->currentItem());
        return true;
    }

    if (key->key() == Qt::Key_Escape) {
        close();
        return true;
    }

    if (key->key() == Qt::Key_F2 && m_results->currentItem()) {
        const QString id = m_results->currentItem()->data(Qt::UserRole).toString();
        m_registry->setFavorite(
            m_accountKey,
            id,
            !m_registry->isFavorite(m_accountKey, id));
        refresh();
        for (int row=0;row<m_results->count();++row) {
            if (m_results->item(row)->data(Qt::UserRole).toString()==id) {
                m_results->setCurrentRow(row);break;
            }
        }
        emit preferencesChanged();
        return true;
    }

    return false;
}

void CommandPaletteWidget::refresh() {
    const int previousRow = m_results->currentRow();
    m_results->clear();

    const auto matches = m_registry->search(
        m_accountKey,
        m_search->text(),
        100);

    for (const auto &match : matches) {
        QString text = match.title;
        if (!match.category.isEmpty()) {
            text += QStringLiteral(" — ") + match.category;
        }
        if (match.favorite) {
            text.prepend(QStringLiteral("★ "));
        }
        if (!match.available) {
            text += QStringLiteral(" [недоступно]");
        }

        auto *item = new QListWidgetItem(text, m_results);
        item->setData(Qt::UserRole, match.id);
        item->setToolTip(match.description);

        if (!match.available) {
            item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
        }
    }

    if (m_results->count() != 0) {
        m_results->setCurrentRow(
            previousRow >= 0
                ? qMin(previousRow, m_results->count() - 1)
                : 0);
    }
}

void CommandPaletteWidget::executeItem(QListWidgetItem *item) {
    if (!item || !(item->flags() & Qt::ItemIsEnabled)) {
        return;
    }

    const QString id = item->data(Qt::UserRole).toString();
    hide();

    QString error;
    if (!m_registry->execute(m_accountKey, id, &error)) {
        emit commandError(error);
    } else {
        emit preferencesChanged();
    }
}

} // namespace Mitaska
