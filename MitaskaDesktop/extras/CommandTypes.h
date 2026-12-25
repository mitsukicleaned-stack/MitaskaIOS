#pragma once

#include <QString>
#include <QStringList>

#include <functional>

namespace Mitaska {

using CommandAction = std::function<void()>;
using CommandAvailability = std::function<bool()>;

struct Command final {
    QString id;
    QString title;
    QString category;
    QString description;
    QStringList keywords;
    CommandAction action;
    CommandAvailability availability;
};

struct CommandMatch final {
    QString id;
    QString title;
    QString category;
    QString description;
    int score = 0;
    bool available = false;
    bool favorite = false;
    bool recent = false;
};

} // namespace Mitaska
