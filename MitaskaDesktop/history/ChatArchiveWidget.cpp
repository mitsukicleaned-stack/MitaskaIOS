#include "ChatArchiveWidget.h"

#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QVBoxLayout>

namespace Mitaska {

ChatArchiveWidget::ChatArchiveWidget(
        ChatArchiveService *service,
        QWidget *parent)
    : QWidget(parent)
    , m_service(service) {
    auto *mainLayout = new QVBoxLayout(this);

    auto *notice = new QLabel(
        QStringLiteral(
            "Локальные архивы доступны только для чтения и не являются облачными чатами."),
        this);
    notice->setWordWrap(true);
    mainLayout->addWidget(notice);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(QStringLiteral("Поиск по всем локальным архивам…"));
    mainLayout->addWidget(m_search);

    auto *content = new QHBoxLayout;
    m_chatList = new QListWidget(this);
    m_chatList->setMinimumWidth(240);
    content->addWidget(m_chatList, 1);

    m_messages = new QPlainTextEdit(this);
    m_messages->setReadOnly(true);
    m_messages->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    content->addWidget(m_messages, 3);
    mainLayout->addLayout(content, 1);

    auto *actions = new QHBoxLayout;
    actions->addStretch(1);

    m_exportFormat = new QComboBox(this);
    m_exportFormat->addItem(QStringLiteral("HTML"));
    m_exportFormat->addItem(QStringLiteral("JSON"));
    m_exportFormat->addItem(QStringLiteral("TXT"));
    actions->addWidget(m_exportFormat);

    m_exportButton = new QPushButton(QStringLiteral("Экспортировать…"), this);
    actions->addWidget(m_exportButton);

    m_deleteButton = new QPushButton(
        QStringLiteral("Безвозвратно удалить копию…"),
        this);
    actions->addWidget(m_deleteButton);
    mainLayout->addLayout(actions);

    connect(m_search, &QLineEdit::textChanged, this, [this] {
        refreshMessages();
    });

    connect(
        m_chatList,
        &QListWidget::currentRowChanged,
        this,
        [this](int) {
            refreshMessages();
        });

    connect(
        m_exportButton,
        &QPushButton::clicked,
        this,
        &ChatArchiveWidget::exportSelectedChat);

    connect(
        m_deleteButton,
        &QPushButton::clicked,
        this,
        &ChatArchiveWidget::deleteSelectedChat);

    if (m_service) {
        connect(
            m_service,
            &ChatArchiveService::changed,
            this,
            [this](const QString &accountKey) {
                if (accountKey == m_accountKey) {
                    refreshChats();
                }
            });

        connect(
            m_service,
            &ChatArchiveService::errorOccurred,
            this,
            [this](const QString &accountKey, const QString &message) {
                if (accountKey == m_accountKey) {
                    emit errorOccurred(message);
                }
            });
    }
}

void ChatArchiveWidget::setAccount(const QString &accountKey) {
    m_accountKey = accountKey;
    m_search->clear();
    refreshChats();
}

QString ChatArchiveWidget::selectedChatKey() const {
    const auto *item = m_chatList->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void ChatArchiveWidget::refreshChats() {
    const QString previousChat = selectedChatKey();

    m_chatList->clear();
    m_messages->clear();
    m_searchResults.clear();

    if (!m_service || m_accountKey.isEmpty()) {
        return;
    }

    const auto archives = m_service->chats(m_accountKey);
    for (const auto &archive : archives) {
        const QString availability = archive.cloudAvailable
            ? QString()
            : QStringLiteral("\nПереписка больше недоступна в Telegram. "
                             "Доступна сохранённая локальная копия.");

        auto *item = new QListWidgetItem(
            QStringLiteral("%1\n%2 сообщений%3")
                .arg(archive.title)
                .arg(archive.messageCount)
                .arg(availability),
            m_chatList);

        item->setData(Qt::UserRole, archive.chatKey);
        item->setToolTip(QStringLiteral(
            "Локальная копия · только для чтения"));

        if (archive.chatKey == previousChat) {
            m_chatList->setCurrentItem(item);
        }
    }

    if (m_chatList->count() > 0 && !m_chatList->currentItem()) {
        m_chatList->setCurrentRow(0);
    } else {
        refreshMessages();
    }
}

void ChatArchiveWidget::refreshMessages() {
    m_messages->clear();
    m_searchResults.clear();

    if (!m_service || m_accountKey.isEmpty()) {
        return;
    }

    QStringList blocks;
    const QString query = m_search->text().trimmed();

    if (!query.isEmpty()) {
        m_searchResults = m_service->search(m_accountKey, query);

        for (const auto &result : m_searchResults) {
            const auto &message = result.message;
            const QString body = message.text.isEmpty()
                ? message.contentDescription
                : message.text;

            blocks.push_back(QStringLiteral(
                "%1\nЛокальная копия · только для чтения\n%2 · %3\n%4")
                .arg(
                    result.chatTitle,
                    message.sentAtUtc.toLocalTime().toString(
                        QStringLiteral("dd.MM.yyyy HH:mm")),
                    message.senderTitle,
                    body));
        }
    } else {
        const QString chatKey = selectedChatKey();
        if (chatKey.isEmpty()) {
            return;
        }

        const auto archives = m_service->chats(m_accountKey);
        for (const auto &archive : archives) {
            if (archive.chatKey != chatKey) {
                continue;
            }

            blocks.push_back(QStringLiteral(
                "%1\nЛокальная копия · только для чтения")
                .arg(archive.title));

            if (!archive.cloudAvailable) {
                blocks.push_back(QStringLiteral(
                    "Переписка больше недоступна в Telegram. "
                    "Доступна сохранённая локальная копия."));
            }
            break;
        }

        const auto archivedMessages = m_service->messages(
            m_accountKey,
            chatKey);

        for (const auto &message : archivedMessages) {
            const QString body = message.text.isEmpty()
                ? message.contentDescription
                : message.text;

            blocks.push_back(QStringLiteral("%1 · %2%3\n%4")
                .arg(
                    message.sentAtUtc.toLocalTime().toString(
                        QStringLiteral("dd.MM.yyyy HH:mm")),
                    message.senderTitle,
                    message.outgoing
                        ? QStringLiteral(" · исходящее")
                        : QString(),
                    body));
        }
    }

    m_messages->setPlainText(blocks.join(QStringLiteral("\n\n")));
}

void ChatArchiveWidget::exportSelectedChat() {
    const QString chatKey = selectedChatKey();
    if (!m_service || chatKey.isEmpty()) {
        emit errorOccurred(QStringLiteral("Выберите архив для экспорта."));
        return;
    }

    ArchiveExportFormat format = ArchiveExportFormat::Html;
    QString extension = QStringLiteral("html");
    QString filter = QStringLiteral("HTML (*.html)");

    switch (m_exportFormat->currentIndex()) {
    case 1:
        format = ArchiveExportFormat::Json;
        extension = QStringLiteral("json");
        filter = QStringLiteral("JSON (*.json)");
        break;
    case 2:
        format = ArchiveExportFormat::Text;
        extension = QStringLiteral("txt");
        filter = QStringLiteral("Текст (*.txt)");
        break;
    default:
        break;
    }

    const QString fileName = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("Экспорт локального архива"),
        QStringLiteral("mitaska-archive.%1").arg(extension),
        filter);

    if (fileName.isEmpty()) {
        return;
    }

    QString error;
    const QByteArray data = m_service->exportChat(
        m_accountKey,
        chatKey,
        format,
        &error);

    if (data.isEmpty() && !error.isEmpty()) {
        emit errorOccurred(error);
        return;
    }

    QSaveFile file(fileName);
    if (!file.open(QIODevice::WriteOnly)
            || file.write(data) != data.size()
            || !file.commit()) {
        emit errorOccurred(QStringLiteral(
            "Не удалось записать файл экспорта: %1").arg(file.errorString()));
        return;
    }

    emit information(QStringLiteral("Экспорт завершён."));
}

void ChatArchiveWidget::deleteSelectedChat() {
    const QString chatKey = selectedChatKey();
    if (!m_service || chatKey.isEmpty()) {
        return;
    }

    const auto answer = QMessageBox::question(
        this,
        QStringLiteral("Удаление локального архива"),
        QStringLiteral(
            "Локальная копия будет удалена безвозвратно. "
            "Облачная переписка Telegram не изменится. Продолжить?"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);

    if (answer != QMessageBox::Yes) {
        return;
    }

    QString error;
    if (!m_service->deleteChat(m_accountKey, chatKey, &error)) {
        emit errorOccurred(error);
        return;
    }

    emit information(QStringLiteral("Локальная копия удалена."));
}

} // namespace Mitaska
