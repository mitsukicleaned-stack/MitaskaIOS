#include "DeletedMessageWidget.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QVBoxLayout>

namespace Mitaska {

DeletedMessageWidget::DeletedMessageWidget(
        DeletedMessageArchive *archive,
        QWidget *parent)
    : QWidget(parent)
    , m_archive(archive) {
    auto *layout = new QVBoxLayout(this);

    auto *title = new QLabel(
        QStringLiteral("Удалённые сообщения — только локальные копии"),
        this);
    layout->addWidget(title);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(QStringLiteral("Поиск по локальному архиву…"));
    layout->addWidget(m_search);

    auto *content = new QHBoxLayout;
    m_list = new QListWidget(this);
    m_details = new QPlainTextEdit(this);
    m_details->setReadOnly(true);

    content->addWidget(m_list, 1);
    content->addWidget(m_details, 2);
    layout->addLayout(content, 1);

    connect(m_search, &QLineEdit::textChanged, this, [this] { refresh(); });

    connect(m_list, &QListWidget::currentRowChanged, this,
        [this](int row) {
            if (row < 0 || row >= m_visible.size()) {
                m_details->clear();
                return;
            }
            m_details->setPlainText(
                DeletedMessageArchive::inlineDisplayText(m_visible.at(row)));
        });

    if (archive) {
        connect(archive, &DeletedMessageArchive::changed, this,
            [this](const QString &account) {
                if (account == m_accountKey) {
                    refresh();
                }
            });
    }
}

void DeletedMessageWidget::setAccount(const QString &accountKey) {
    m_accountKey = accountKey;
    refresh();
}

void DeletedMessageWidget::refresh() {
    m_list->clear();
    m_details->clear();
    m_visible.clear();

    if (!m_archive || m_accountKey.isEmpty()) {
        return;
    }

    m_visible = m_archive->deletedMessages(
        m_accountKey,
        QString(),
        m_search->text());

    for (const auto &record : m_visible) {
        const QString preview = record.text.isEmpty()
            ? record.contentDescription
            : record.text.left(100);

        auto *item = new QListWidgetItem(
            QStringLiteral("%1\n%2 · %3")
                .arg(
                    record.chatTitle,
                    preview,
                    record.deletedAtUtc.toLocalTime().toString(
                        QStringLiteral("dd.MM.yyyy HH:mm"))),
            m_list);
        item->setToolTip(QStringLiteral("Локальная копия, только для чтения"));
    }
}

} // namespace Mitaska
