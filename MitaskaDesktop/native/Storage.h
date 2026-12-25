#pragma once
#include "../modules/MitaskaCore.h"
#include <QDir>
#include <QSaveFile>
#include <QCryptographicHash>
#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif
namespace MitaskaDesktop {
using namespace Mitaska;
class Storage final : public ISettingsStorage {
    const QDir root{QDir::homePath()+"/AppData/Local/Mitaska/Preferences"};
    QString path(const QString &k) const {
        return root.filePath(QString::fromLatin1(QCryptographicHash::hash(k.toUtf8(),QCryptographicHash::Sha256).toHex()));
    }
    static Result<QByteArray> convert(QByteArray bytes,bool protect) {
#ifdef Q_OS_WIN
        DATA_BLOB in{DWORD(bytes.size()),reinterpret_cast<BYTE*>(bytes.data())}, out{};
        const auto ok=protect
          ? CryptProtectData(&in,L"Mitaska",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out)
          : CryptUnprotectData(&in,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out);
        if(ok) {
            QByteArray copy(reinterpret_cast<char*>(out.pbData),out.cbData);
            SecureZeroMemory(out.pbData,out.cbData);
            LocalFree(out.pbData);
            return Result<QByteArray>::success(copy);
        }
#endif
        return Result<QByteArray>::failure(error(ErrorCode::Storage,"DPAPI unavailable"));
    }
public:
    Result<QByteArray> read(const QString &key) override {
        QFile f(path(key));
        if(!f.exists()) return Result<QByteArray>::failure(error(ErrorCode::NotFound,"New"));
        if(!f.open(QIODevice::ReadOnly)||f.size()>33554432) return Result<QByteArray>::failure(error(ErrorCode::Storage,"Read"));
        return convert(f.readAll(),false);
    }
    Result<void> write(const QString &key,const QByteArray &value) override {
        auto encrypted=convert(value,true);
        QSaveFile f(path(key));
        if(!encrypted.ok() || encrypted.value().size()>33554432 || !root.mkpath(".") ||
           !f.open(QIODevice::WriteOnly) || f.write(encrypted.value())!=encrypted.value().size() || !f.commit())
            return Result<void>::failure(error(ErrorCode::Storage,"Write"));
        return Result<void>::success();
    }
    Result<void> remove(const QString &key) override {
        if(!QFile::exists(path(key)) || QFile::remove(path(key))) return Result<void>::success();
        return Result<void>::failure(error(ErrorCode::Storage,"Remove"));
    }
};
}
