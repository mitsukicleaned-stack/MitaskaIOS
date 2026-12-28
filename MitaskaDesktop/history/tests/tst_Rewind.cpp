#include "../Rewind.h"
#include <QtTest/QTest>
using namespace Mitaska;
class TestRewind: public QObject {
    Q_OBJECT
private slots:
    void navigate(){
        Rewind r; r.session("a");
        ReadingPoint a{"a","chat","topic",1,43},b=a,c=a;
        b.message=2; c.message=3;
        auto yes=[](const auto&){return true;};
        using D=Rewind::Direction;
        r.leave("w",a); r.leave("w",b);
        QVERIFY(!r.move("other",c,D::Back,yes));
        QVERIFY(r.move("w",c,D::Back,[](const auto&p){return p.message!=2;})==a);
        QVERIFY(r.move("w",a,D::Forward,yes)==c);
        r.session("b"); r.session("a");
        QVERIFY(!r.move("w",c,D::Back,yes));
        r.setLimit(1); r.leave("w",a); r.leave("w",b);
        QVERIFY(r.move("w",c,D::Back,yes)==b);
        QVERIFY(!r.move("w",b,D::Back,yes));
        r.close("w"); QVERIFY(!r.move("w",b,D::Forward,yes));
        const ReadingPoint empty{"a","empty",{},0,0};
        r.leave("native",empty);
        QVERIFY(r.move("native",b,D::Back,yes)==empty);
        QVERIFY(r.move("native",empty,D::Forward,yes)==b);
    }
};
QTEST_GUILESS_MAIN(TestRewind)
#include "tst_Rewind.moc"
