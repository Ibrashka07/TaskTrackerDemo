#include "applog.h"
#include "inputvalidation.h"
#include "taskdelegate.h"

#include <QFile>
#include <QIntValidator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStandardItemModel>
#include <QTemporaryDir>
#include <QtTest>

class Lab15Tests : public QObject {
    Q_OBJECT
private slots:
    void journal() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        qputenv("XDG_DATA_HOME", root.path().toUtf8());
        QCoreApplication::setApplicationName(QStringLiteral("lab15-smoke"));
        const auto path = AppLog::install();
        QVERIFY(!path.isEmpty());
        QVERIFY(path.endsWith(QStringLiteral("/log.txt")));
        qDebug().noquote() << "lab15 debug sentinel";
        qWarning().noquote() << "line one\nline two";
        qCritical().noquote() << "lab15 critical sentinel";
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto log = QString::fromUtf8(file.readAll());
        QVERIFY(QRegularExpression(QStringLiteral(R"(\d{4}-\d{2}-\d{2}T.* \[DEBUG\] lab15 debug sentinel)")).match(log).hasMatch());
        QVERIFY(log.contains(QStringLiteral("[WARNING] line one\\nline two")));
        QVERIFY(log.contains(QStringLiteral("[CRITICAL] lab15 critical sentinel")));
    }
    void input() {
        QLineEdit edit;
        edit.setValidator(new QIntValidator(1, 5, &edit));
        QTest::keyClicks(&edit, QStringLiteral("abc"));
        QVERIFY(edit.text().isEmpty());
        edit.setText(QStringLiteral("9"));
        QVERIFY(!edit.hasAcceptableInput());
        edit.setText(QStringLiteral("5"));
        QVERIFY(edit.hasAcceptableInput());
        InputValidation::line(&edit, 1000);
        edit.setText(QStringLiteral("  "));
        QVERIFY(!InputValidation::required(&edit));
        edit.setText(QStringLiteral("Проверить цену"));
        QVERIFY(InputValidation::required(&edit));
        InputValidation::Address address;
        QString valid = QStringLiteral("127.0.0.1");
        QString invalid = QStringLiteral("999.0.0.1");
        int pos = 0;
        QCOMPARE(address.validate(valid, pos), QValidator::Acceptable);
        QVERIFY(address.validate(invalid, pos) != QValidator::Acceptable);
    }
    void tableTitle() {
        QStandardItemModel model(1, 1);
        QWidget parent;
        TaskDelegate delegate;
        const auto index = model.index(0, 0);
        QVERIFY(model.setData(index, QStringLiteral("Было")));
        auto *line = qobject_cast<QLineEdit *>(delegate.createEditor(&parent, {}, index));
        QVERIFY(line);
        line->setText(QStringLiteral("   "));
        delegate.setModelData(line, &model, index);
        QCOMPARE(index.data().toString(), QStringLiteral("Было"));
        line->setText(QStringLiteral("  Стало  "));
        delegate.setModelData(line, &model, index);
        QCOMPARE(index.data().toString(), QStringLiteral("Стало"));
    }
};
QTEST_MAIN(Lab15Tests)
#include "smoke.moc"
