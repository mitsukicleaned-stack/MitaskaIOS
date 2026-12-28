#pragma once
#include <QPointer>
#include <QTextCursor>
#include <QTextDocument>
namespace MitaskaDesktop {
// Keep the draft identity without retaining the document or its contents.
// A change to either selection endpoint or document revision invalidates it.
class DraftGuard {
public:
    explicit DraftGuard(const QTextCursor &cursor={})
        : document_(cursor.document()), revision_(document_?document_->revision():-1),
          position_(cursor.position()), anchor_(cursor.anchor()) {}
    bool matches(const QTextCursor &cursor) const {
        return document_ && cursor.document()==document_.data()
            && document_->revision()==revision_
            && cursor.position()==position_ && cursor.anchor()==anchor_;
    }
private:
    QPointer<QTextDocument> document_;
    int revision_,position_,anchor_;
};
}
