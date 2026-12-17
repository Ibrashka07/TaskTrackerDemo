#include "inputvalidation.h"
#include "taskdelegate.h"
#include "taskexchange.h"
#include "taskdatabase.h"
#include "taskdownload.h"
#include "mainwindow.h"
#include "progresswidget.h"
#include "udpsyncprotocol.h"

#include <QIntValidator>
#include <QAction>
#include <QPushButton>
#include <QProgressBar>
#include <QComboBox>
#include <QDir>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlDatabase>
#include <QStandardItemModel>
#include <QTemporaryDir>
#include <QtTest>

namespace {
struct TestDatabase {
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("release-test"));
    TestDatabase() { db.setDatabaseName(QStringLiteral(":memory:")); }
    ~TestDatabase() {
        db.close();
        db = {};
        QSqlDatabase::removeDatabase(QStringLiteral("release-test"));
    }
};
}

class ReleaseTests : public QObject {
    Q_OBJECT
private slots:
    void taskExchange_data() {
        QTest::addColumn<bool>("xml");
        QTest::newRow("JSON") << false;
        QTest::newRow("XML") << true;
    }

    void txtExport() {
        using namespace TaskExchange;
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        QString error;
        QByteArray bytes;
        const Records source{{1, QStringLiteral("Первая задача"), 5, 0, true, QDate(2026, 12, 25)},
                             {2, QStringLiteral("Вторая задача"), 2, 0, false, {}}};
        QVERIFY2(encodeTxt(source, bytes, error), qPrintable(error));
        QCOMPARE(bytes, QStringLiteral("Первая задача\nВторая задача\n").toUtf8());
        const auto path = temporary.filePath(QStringLiteral("tasks.txt"));
        QVERIFY2(save(path, bytes, error), qPrintable(error));
        QByteArray fromDisk;
        QVERIFY2(load(path, fromDisk, error), qPrintable(error));
        QCOMPARE(fromDisk, bytes);
        auto invalid = source;
        invalid.first().title = QStringLiteral("Две\nстроки");
        QVERIFY(!encodeTxt(invalid, bytes, error));
        QVERIFY(!error.isEmpty());
        QVERIFY(encodeTxt({}, bytes, error));
        QVERIFY(bytes.isEmpty());
    }

    void taskExchange() {
        QFETCH(bool, xml);
        using namespace TaskExchange;
        const auto format = xml ? Format::Xml : Format::Json;
        const Records original{{31, QStringLiteral("Исправить <сборку> & проверить"), 5, 0, true, QDate(2026, 12, 25)}};
        const auto originalBytes = encode(original, format);
        QVERIFY(!originalBytes.isEmpty());
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const auto file = temporary.filePath(QStringLiteral("tasks"));
        QString error;
        QByteArray loaded;
        QVERIFY2(save(file, originalBytes, error), qPrintable(error));
        QVERIFY2(load(file, loaded, error), qPrintable(error));
        QCOMPARE(loaded, originalBytes);
        Records records;
        QVERIFY2(decode(loaded, format, records, error), qPrintable(error));
        QCOMPARE(records.size(), 1);
        QCOMPARE(records.first().id, original.first().id);
        QCOMPARE(records.first().title, original.first().title);
        QCOMPARE(records.first().priority, original.first().priority);
        QCOMPARE(records.first().completed, true);
        QCOMPARE(records.first().dueDate, QDate(2026, 12, 25));
        const auto oldExport = xml
            ? QByteArray("<tasktracker version='1'><task id='3' priority='2' legacy='0'>old</task></tasktracker>")
            : QByteArray(R"({"format":"TaskTrackerDemo","version":1,"tasks":[{"id":"3","priority":2,"legacy":0,"title":"old"}]})");
        Records old;
        QVERIFY2(decode(oldExport, format, old, error), qPrintable(error));
        QCOMPARE(old.first().completed, false);
        QVERIFY(!old.first().dueDate.isValid());
        QVERIFY(!decode("<broken", format, records, error));
        QCOMPARE(records.first().id, original.first().id);
    }

    void sqliteRollback() {
        using namespace TaskExchange;
        TestDatabase fixture;
        QVERIFY2(fixture.db.open(), qPrintable(fixture.db.lastError().text()));
        QSqlQuery query(fixture.db);
        QVERIFY(query.exec(QStringLiteral("CREATE TABLE tasks(id INTEGER PRIMARY KEY, title TEXT NOT NULL UNIQUE, priority INTEGER NOT NULL, legacy INTEGER NOT NULL DEFAULT 0, completed INTEGER NOT NULL DEFAULT 0, due_date TEXT)")));
        QVERIFY(query.exec(QStringLiteral("INSERT INTO tasks VALUES(17,'old task',1,0,0,NULL)")));
        QString error;
        const Records invalid{{21, QStringLiteral("duplicate"), 2, 0}, {22, QStringLiteral("duplicate"), 3, 0}};
        QVERIFY(!replaceAll(fixture.db, invalid, error));
        QVERIFY(!error.isEmpty());
        Records restored;
        QVERIFY2(readAll(fixture.db, restored, error), qPrintable(error));
        QCOMPARE(restored.size(), 1);
        QCOMPARE(restored.first().id, 17);
        QCOMPARE(restored.first().title, QStringLiteral("old task"));
        QVERIFY2(replaceAll(fixture.db, {{18, QStringLiteral("new task"), 4, 0}}, error), qPrintable(error));
        QVERIFY2(readAll(fixture.db, restored, error), qPrintable(error));
        QCOMPARE(restored.first().id, 18);
        QVERIFY(!appendNew(fixture.db, {{999, QStringLiteral("another one"), 1, 0},
                                        {998, QStringLiteral("new task"), 1, 0}}, error));
        QVERIFY2(readAll(fixture.db, restored, error), qPrintable(error));
        QCOMPARE(restored.size(), 1);
        QVERIFY2(appendNew(fixture.db, {{999, QStringLiteral("added"), 2, 0, true, QDate(2026, 12, 24)}}, error),
                 qPrintable(error));
        QVERIFY2(readAll(fixture.db, restored, error), qPrintable(error));
        QCOMPARE(restored.size(), 2);
        QVERIFY(restored.last().id != 999);
        QVERIFY(restored.last().completed);
        QCOMPARE(restored.last().dueDate, QDate(2026, 12, 24));
    }

    void sqliteMigration() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QString error;
        TaskDatabase db;
        QVERIFY2(db.open(error, directory.filePath(QStringLiteral("v1.sqlite"))), qPrintable(error));
        QSqlQuery query(db.connection());
        QVERIFY(query.exec(QStringLiteral("CREATE TABLE tasks(id INTEGER PRIMARY KEY, title TEXT NOT NULL, priority INTEGER NOT NULL, legacy INTEGER NOT NULL)")));
        QVERIFY(query.exec(QStringLiteral("INSERT INTO tasks VALUES(13,'existing',4,1)")));
        QVERIFY(query.exec(QStringLiteral("PRAGMA user_version=1")));
        QVERIFY2(db.ensureSchema(error), qPrintable(error));
        QVERIFY2(db.ensureSchema(error), qPrintable(error)); // Migration may be invoked on every startup.
        QVERIFY(query.exec(QStringLiteral("SELECT id,title,priority,legacy,completed,due_date FROM tasks")));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(), 13);
        QCOMPARE(query.value(1).toString(), QStringLiteral("existing"));
        QCOMPARE(query.value(2).toInt(), 4);
        QCOMPARE(query.value(3).toInt(), 1);
        QCOMPARE(query.value(4).toInt(), 0);
        QVERIFY(query.isNull(5));
        query.finish();
        int completed = -1, total = -1;
        QVERIFY(db.taskProgress(completed, total));
        QCOMPARE(completed, 0);
        QCOMPARE(total, 1);
        QVERIFY(query.exec(QStringLiteral("UPDATE tasks SET completed=1,due_date='2026-12-25' WHERE id=13")));
        QVERIFY(db.taskProgress(completed, total));
        QCOMPARE(completed, 1);
        QCOMPARE(total, 1);
    }

    void secureLink() {
        QVERIFY(!TaskDownload::validUrl(QStringLiteral("https://example.com/tasks.json")).isEmpty());
        QVERIFY(TaskDownload::validUrl(QStringLiteral("http://example.com/tasks.json")).isEmpty());
        QVERIFY(TaskDownload::validUrl(QStringLiteral("file:///tmp/tasks.json")).isEmpty());
        QVERIFY(TaskDownload::validUrl(QStringLiteral("https://user:pass@example.com/tasks.json")).isEmpty());
        QVERIFY(TaskDownload::validUrl(QStringLiteral("https://example.com/tasks.json#fragment")).isEmpty());
        TaskDownload download;
        QSignalSpy failure(&download, &TaskDownload::failed);
        QVERIFY(!download.start(QStringLiteral("bad URL")));
        QCOMPARE(failure.size(), 1);
        QVERIFY(!download.isActive());
    }

    void inputValidation() {
        QLineEdit priority;
        priority.setValidator(new QIntValidator(1, 5, &priority));
        QTest::keyClicks(&priority, QStringLiteral("abc"));
        QVERIFY(priority.text().isEmpty());
        priority.setText(QStringLiteral("9"));
        QVERIFY(!priority.hasAcceptableInput());
        priority.setText(QStringLiteral("5"));
        QVERIFY(priority.hasAcceptableInput());

        QStandardItemModel model(1, 1);
        QWidget parent;
        TaskDelegate delegate;
        const auto index = model.index(0, 0);
        QVERIFY(model.setData(index, QStringLiteral("Старое название")));
        auto *line = qobject_cast<QLineEdit *>(delegate.createEditor(&parent, {}, index));
        QVERIFY(line);
        line->setText(QStringLiteral("   "));
        delegate.setModelData(line, &model, index);
        QCOMPARE(index.data().toString(), QStringLiteral("Старое название"));
        line->setText(QStringLiteral("  Новое название  "));
        delegate.setModelData(line, &model, index);
        QCOMPARE(index.data().toString(), QStringLiteral("Новое название"));
    }

    void uiRegression() {
        // This CTest process uses its own profile, never the real user's database.
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("UniversityTests"));
        QCoreApplication::setApplicationName(QStringLiteral("TaskTracker-LR18-%1")
                                               .arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
        const auto folder = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
        struct Cleanup {
            QDir folder;
            ~Cleanup() {
                QSettings().clear();
                folder.removeRecursively();
            }
        } cleanup{folder};
        {
            QString error;
            TaskDatabase db;
            QVERIFY2(db.open(error) && db.ensureSchema(error) && db.replaceAll({}, error), qPrintable(error));
            int completed = -1, total = -1;
            QVERIFY(db.taskProgress(completed, total));
            QCOMPARE(completed, 0);
            QCOMPARE(total, 0);
            QSqlQuery query(db.connection());
            QVERIFY(query.exec(QStringLiteral("INSERT INTO tasks(title,priority,completed,due_date) VALUES "
                                       "('Поздний срок',2,0,'2099-12-01'),('Без срока',2,0,NULL),"
                                       "('Ранний срок',3,0,'2000-01-01'),('Выполненная',4,1,'2099-11-01')")));
        }
        {
            MainWindow window;
            window.show();
            auto *table = window.findChild<QTableView *>();
            auto *ring = window.findChild<ProgressWidget *>();
            auto *filter = window.findChild<QComboBox *>(QStringLiteral("taskStatusFilter"));
            QVERIFY(table && ring && filter);
            auto *txtExport = window.findChild<QAction *>(QStringLiteral("exportTxtAction"));
            QVERIFY(txtExport && txtExport->isEnabled());
            QCOMPARE(txtExport->text(), QStringLiteral("Экспорт TXT"));
            auto *txtImport = window.findChild<QAction *>(QStringLiteral("importTxtAction"));
            QVERIFY(txtImport && txtImport->isEnabled());
            QCOMPARE(txtImport->text(), QStringLiteral("Импорт TXT…"));
            QVERIFY(window.findChildren<QProgressBar *>().isEmpty());
            for (const auto *button : window.findChildren<QPushButton *>()) {
                QVERIFY(!button->text().startsWith(QStringLiteral("Импорт из файла")));
                QVERIFY(button->text() != QStringLiteral("Отмена импорта"));
            }
            auto *model = table->model();
            QCOMPARE(model->rowCount(), 4);
            QVERIFY(ring->accessibleName().contains(QStringLiteral("1 из 4")));
            QCOMPARE(model->data(model->index(0, TaskDatabase::Title)).toString(), QStringLiteral("Ранний срок"));
            QVERIFY(model->data(model->index(0, TaskDatabase::DueDate)).toString().contains(QStringLiteral("просрочено")));
            QCOMPARE(model->data(model->index(3, TaskDatabase::Title)).toString(), QStringLiteral("Без срока"));
            filter->setCurrentIndex(1);
            QCOMPARE(model->rowCount(), 3);
            QVERIFY(ring->accessibleName().contains(QStringLiteral("1 из 4")));
            const auto checked = model->index(0, TaskDatabase::Completed);
            table->setCurrentIndex(checked);
            QTest::keyClick(table, Qt::Key_Space);
            QTRY_COMPARE(model->rowCount(), 2);
            QVERIFY(ring->accessibleName().contains(QStringLiteral("2 из 4")));
            filter->setCurrentIndex(2);
            QCOMPARE(model->rowCount(), 2);
            QVERIFY(!model->data(model->index(0, TaskDatabase::DueDate)).toString().contains(QStringLiteral("просрочено")));
            filter->setCurrentIndex(0);
            auto *title = window.findChild<QLineEdit *>(QStringLiteral("taskTitle"));
            QVERIFY(title);
            title->setText(QStringLiteral("Демонстрационная задача"));
            QTest::keyClick(title, Qt::Key_Return);
            QTRY_COMPARE(model->rowCount(), 5);
            QVERIFY(ring->accessibleName().contains(QStringLiteral("2 из 5")));
            window.close();
            QVERIFY(!QSettings().value(QStringLiteral("window/geometry")).toByteArray().isEmpty());
        }
        {
            MainWindow window;
            const auto *ring = window.findChild<ProgressWidget *>();
            QVERIFY(ring);
            QVERIFY(ring->accessibleName().contains(QStringLiteral("2 из 5")));
        }
    }

    void udpProtocol() {
        using namespace UdpSyncProtocol;
        QJsonObject packet, original{{"id", QStringLiteral("test-id")}, {"type", QStringLiteral("chat")}, {"text", QStringLiteral("Привет")}};
        QString error;
        QVERIFY2(decode(encode(original), &packet, &error), qPrintable(error));
        QCOMPARE(packet, original);
        QVERIFY(!decode(encode({{"type", QStringLiteral("chat")}}), &packet, &error));
        QVERIFY(!decode(QByteArray(kMaxDatagramSize + 1, 'a'), &packet, &error));
        QVERIFY(!decode(QByteArray(), &packet, &error));
    }
};

QTEST_MAIN(ReleaseTests)
#include "releasetests.moc"
