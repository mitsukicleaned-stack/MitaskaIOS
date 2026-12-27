#include "QuickReplies.h"
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QUuid>
#include <QVBoxLayout>

namespace Mitaska {
namespace {

QJsonArray serialize(const QList<QuickReply> &items) {
    QJsonArray result;
    for (const auto &item : items)
        result.append(QJsonObject{
            {"id", item.id}, {"name", item.name}, {"shortcut", item.shortcut},
            {"category", item.categoryId}, {"text", item.text}
        });
    return result;
}

} // namespace

QuickReplyService::QuickReplyService(SettingsManager *settings) : settings_(settings) {
    categories_.insert("general", QStringLiteral("General"));
}

void QuickReplyService::reload() {
    replies_.clear();
    removed_.reset();
    categories_.clear();
    categories_.insert("general", QStringLiteral("General"));
    const auto root = settings_->value(SettingScope::Account, "quickReplies").toObject();
    const auto categories = root.value("categories").toArray();
    for (const auto &value : categories) {
        const auto object = value.toObject();
        categories_.insert(object.value("id").toString(), object.value("name").toString());
    }
    for (const auto &value : root.value("items").toArray()) {
        const auto o = value.toObject();
        replies_.append({o.value("id").toString(), o.value("name").toString(),
            o.value("shortcut").toString(), o.value("category").toString(),
            o.value("text").toString()});
    }
}

Result<void> QuickReplyService::save() {
    QJsonArray categories;
    for (auto it = categories_.cbegin(); it != categories_.cend(); ++it)
        categories.append(QJsonObject{{"id", it.key()}, {"name", it.value()}});
    return settings_->set(SettingScope::Account, "quickReplies", QJsonObject{
        {"categories", categories}, {"items", serialize(replies_)}
    });
}

Result<QString> QuickReplyService::addCategory(const QString &name) {
    const auto trimmed = name.trimmed();
    if (trimmed.isEmpty() || trimmed.size() > 60 || categories_.size() >= 100)
        return Result<QString>::failure(error(ErrorCode::InvalidArgument, "Invalid category"));
    for (const auto &existing:categories_) {
        if (existing.compare(trimmed,Qt::CaseInsensitive)==0)
            return Result<QString>::failure(error(ErrorCode::AlreadyExists,"Category already exists"));
    }
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    categories_.insert(id, trimmed);
    auto saved = save();
    if (!saved.ok()) { categories_.remove(id); return Result<QString>::failure(saved.error()); }
    return Result<QString>::success(id);
}

QHash<QString,QString> QuickReplyService::categories() const {return categories_;}

Result<QString> QuickReplyService::add(const QString &name, const QString &shortcut,
        const QString &categoryId, const QString &text) {
    if (name.trimmed().isEmpty() || name.size() > 80 || shortcut.size() > 64 ||
        text.isEmpty() || text.size() > 100000 || replies_.size() >= 1000 ||
        !categories_.contains(categoryId))
        return Result<QString>::failure(error(ErrorCode::InvalidArgument, "Invalid quick reply"));
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    replies_.append({id, name.trimmed(), shortcut, categoryId, text});
    auto saved = save();
    if (!saved.ok()) { replies_.removeLast(); return Result<QString>::failure(saved.error()); }
    return Result<QString>::success(id);
}

Result<void> QuickReplyService::update(const QuickReply &reply) {
    for (auto &current : replies_) {
        if (current.id != reply.id) continue;
        if (reply.name.trimmed().isEmpty() || reply.name.size() > 80 ||
            reply.shortcut.size() > 64 || reply.text.isEmpty() || reply.text.size() > 100000 ||
            !categories_.contains(reply.categoryId))
            return Result<void>::failure(error(ErrorCode::InvalidArgument, "Invalid quick reply"));
        const auto previous = current;
        current = reply;
        current.name = current.name.trimmed();
        auto saved = save();
        if (!saved.ok()) current = previous;
        return saved;
    }
    return Result<void>::failure(error(ErrorCode::NotFound, reply.id));
}

Result<void> QuickReplyService::remove(const QString &id) {
    for (qsizetype i = 0; i < replies_.size(); ++i) {
        if (replies_[i].id != id) continue;
        const auto previous = removed_;
        removed_ = replies_[i];
        replies_.removeAt(i);
        const auto saved = save();
        if (!saved.ok()) {
            replies_.insert(i, *removed_);
            removed_ = previous;
        }
        return saved;
    }
    return Result<void>::failure(error(ErrorCode::NotFound, id));
}

Result<void> QuickReplyService::restoreLastRemoved() {
    if (!removed_) return Result<void>::failure(error(ErrorCode::NotFound, "Nothing to restore"));
    if (replies_.size() >= 1000)
        return Result<void>::failure(error(ErrorCode::Capacity, "Reply limit"));
    replies_.append(*removed_);
    const auto saved = save();
    if (saved.ok()) removed_.reset();
    else replies_.removeLast();
    return saved;
}

QList<QuickReply> QuickReplyService::search(
        const QString &query, const QString &categoryId) const {
    QList<QuickReply> result;
    for (const auto &reply : replies_) {
        if (!categoryId.isEmpty() && reply.categoryId != categoryId) continue;
        if (!query.isEmpty() && !reply.name.contains(query, Qt::CaseInsensitive) &&
            !reply.shortcut.contains(query, Qt::CaseInsensitive) &&
            !reply.text.contains(query, Qt::CaseInsensitive)) continue;
        result.append(reply);
    }
    return result;
}

QString QuickReplyService::preview(const QString &id) const {
    for (const auto &reply : replies_) {
        if (reply.id != id) continue;
        auto text = reply.text;
        const auto now = QDateTime::currentDateTime();
        text.replace("{date}", QLocale().toString(now.date(), QLocale::ShortFormat));
        text.replace("{time}", QLocale().toString(now.time(), QLocale::ShortFormat));
        return text;
    }
    return {};
}

Result<void> QuickReplyService::insert(const QString &id,
        const QuickReplyTarget &target, IQuickReplyEditor *editor) const {
    if (!editor || target.accountId != settings_->accountId() || !editor->canInsert(target))
        return Result<void>::failure(error(ErrorCode::Permission, "Draft target is unavailable"));
    const auto text = preview(id);
    if (text.isEmpty()) return Result<void>::failure(error(ErrorCode::NotFound, id));
    return editor->insertText(target, text);
}

ModuleDescriptor QuickRepliesModule::descriptor() const {
    return {"mitaska.quickreplies", QObject::tr("Quick Replies"), 1, {}};
}

Result<void> QuickRepliesModule::initialize(const ModuleContext &context) {
    context_ = context;
    service_ = std::make_unique<QuickReplyService>(context.settings);
    service_->reload();
    return Result<void>::success();
}

Result<void> QuickRepliesModule::start() { return Result<void>::success(); }
void QuickRepliesModule::stop() {}
void QuickRepliesModule::sessionChanged() { if (service_) service_->reload(); }

QuickReplyWidget::QuickReplyWidget(QuickReplyService *service, QWidget *parent)
    : QWidget(parent), service_(service), search_(new QLineEdit(this)),
      list_(new QListWidget(this)) {
    auto *layout = new QVBoxLayout(this);
    search_->setPlaceholderText(tr("Search quick replies"));
    layout->addWidget(search_);
    layout->addWidget(list_);
    auto *add = new QPushButton(tr("Add"), this);
    auto *remove = new QPushButton(tr("Delete"), this);
    auto *restore = new QPushButton(tr("Restore"), this);
    layout->addWidget(add);
    layout->addWidget(remove);
    layout->addWidget(restore);
    connect(search_, &QLineEdit::textChanged, this, [this] { refresh(); });
    connect(add, &QPushButton::clicked, this, [this] {
        const auto name = QInputDialog::getText(this, QObject::tr("Quick reply"), QObject::tr("Name"));
        const auto text = QInputDialog::getMultiLineText(this, QObject::tr("Quick reply"), QObject::tr("Text"));
        if (service_->add(name, {}, "general", text).ok()) refresh();
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        if (auto *item = list_->currentItem()) {
            if (service_->remove(item->data(Qt::UserRole).toString()).ok()) refresh();
        }
    });
    connect(restore, &QPushButton::clicked, this, [this] {
        if (service_->restoreLastRemoved().ok()) refresh();
    });
    refresh();
}

void QuickReplyWidget::refresh() {
    list_->clear();
    for (const auto &reply : service_->search(search_->text())) {
        auto *item = new QListWidgetItem(reply.name, list_);
        item->setData(Qt::UserRole, reply.id);
        item->setToolTip(service_->preview(reply.id));
    }
}

} // namespace Mitaska
