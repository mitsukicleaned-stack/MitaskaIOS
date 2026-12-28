#include "ChatArchiveExporter.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

namespace Mitaska {
namespace {

QJsonObject messageJson(const ArchivedMessage &message) {
    return {
        {"id", message.messageKey},
        {"sender", message.senderTitle},
        {"text", message.text},
        {"description", message.contentDescription},
        {"sentAtUtc", message.sentAtUtc.toUTC().toString(Qt::ISODateWithMs)},
        {"outgoing", message.outgoing}
    };
}

QString displayBody(const ArchivedMessage &message) {
    return message.text.isEmpty()
        ? message.contentDescription
        : message.text;
}

} // namespace

QByteArray ChatArchiveExporter::exportChat(
        const ArchiveChatSummary &chat,
        const QList<ArchivedMessage> &messages,
        ArchiveExportFormat format) {
    if (format == ArchiveExportFormat::Json) {
        QJsonArray items;
        for (const auto &message : messages) {
            items.push_back(messageJson(message));
        }

        const QJsonObject root{
            {"formatVersion", 1},
            {"title", chat.title},
            {"cloudAvailable", chat.cloudAvailable},
            {"readOnlyLocalCopy", true},
            {"messages", items}
        };
        return QJsonDocument(root).toJson(QJsonDocument::Indented);
    }

    if (format == ArchiveExportFormat::Text) {
        QString output;
        QTextStream stream(&output);

        stream << "Mitaska Chat Archive\n"
               << chat.title << '\n'
               << "Локальная копия, только для чтения.\n";
        if (!chat.cloudAvailable) {
            stream << "Переписка больше недоступна в Telegram. "
                      "Доступна сохранённая локальная копия.\n";
        }

        for (const auto &message : messages) {
            stream << "\n[" << message.sentAtUtc.toUTC().toString(Qt::ISODate)
                   << "] " << message.senderTitle
                   << (message.outgoing ? " (исходящее)" : "") << '\n'
                   << displayBody(message) << '\n';
        }

        stream.flush();
        return output.toUtf8();
    }

    QString html;
    QTextStream stream(&html);
    stream << "<!doctype html><html><head><meta charset=\"utf-8\">"
           << "<title>" << chat.title.toHtmlEscaped() << "</title>"
           << "<style>body{font-family:sans-serif;max-width:960px;margin:auto}"
              ".notice{background:#fff0c0;padding:12px}.message{border-bottom:"
              "1px solid #ccc;padding:10px}.meta{color:#666;font-size:90%}"
              ".body{white-space:pre-wrap}</style></head><body>"
           << "<h1>" << chat.title.toHtmlEscaped() << "</h1>"
           << "<p>Локальная копия Mitaska. Только для чтения.</p>";

    if (!chat.cloudAvailable) {
        stream << "<p class=\"notice\">Переписка больше недоступна в Telegram. "
                  "Доступна сохранённая локальная копия.</p>";
    }

    for (const auto &message : messages) {
        stream << "<article class=\"message\"><div class=\"meta\">"
               << message.sentAtUtc.toUTC().toString(Qt::ISODate).toHtmlEscaped()
               << " — " << message.senderTitle.toHtmlEscaped()
               << (message.outgoing ? " — исходящее" : "")
               << "</div><div class=\"body\">"
               << displayBody(message).toHtmlEscaped()
               << "</div></article>";
    }

    stream << "</body></html>";
    stream.flush();
    return html.toUtf8();
}

} // namespace Mitaska
