#include <QApplication>
#include <QChart>
#include <QChartView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineSeries>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTimer>
#include <QVariant>
#include <iostream>
int main(int argc,char** argv) {
    QApplication app(argc,argv);
    if(app.arguments().size()!=2) return 2;
    QTemporaryDir temp;
    if(!temp.isValid()) return 3;
    const auto path=temp.filePath(QStringLiteral("持久化.db"));
    QString sqliteVersion;
    {
        auto db=QSqlDatabase::addDatabase("QSQLITE","toolchain");db.setDatabaseName(path);
        if(!db.open()) { std::cerr<<db.lastError().text().toStdString()<<std::endl;return 4; }
        {
            QSqlQuery q(db);
            if(!q.exec("CREATE TABLE probe(value TEXT NOT NULL) STRICT")) return 5;
            q.prepare("INSERT INTO probe VALUES(?)");q.addBindValue(QStringLiteral("机器人持久化验证"));
            if(!q.exec()) return 6;
        }
        db.close();if(!db.open()) return 7;
        {
            QSqlQuery q(db);
            if(!q.exec("SELECT value,sqlite_version() FROM probe") || !q.next()
                || q.value(0).toString()!=QStringLiteral("机器人持久化验证")) return 8;
            sqliteVersion=q.value(1).toString();
        }
        db.close();
    }
    QSqlDatabase::removeDatabase("toolchain");
    auto* line=new QLineSeries;line->append(0,1);line->append(1,3);line->append(2,2);
    auto* chart=new QChart;chart->addSeries(line);chart->createDefaultAxes();
    chart->setTitle(QStringLiteral("Windows 工具链验证 · 合成曲线"));
    QChartView view(chart);view.resize(720,440);view.show();
    QTimer::singleShot(250,&app,[&] {
        const bool saved=view.grab().save(app.arguments()[1]);
        QJsonObject result{{"qt_version",qVersion()},{"sqlite_version",sqliteVersion},
                           {"sqlite_reopen",true},{"chart_points",line->count()},{"screenshot_saved",saved}};
#ifdef _MSC_FULL_VER
        result["msvc_full_version"]=QString::number(_MSC_FULL_VER);
#endif
        std::cout<<QJsonDocument(result).toJson(QJsonDocument::Compact).constData()<<std::endl;
        app.exit(saved ? 0 : 9);
    });
    return app.exec();
}
