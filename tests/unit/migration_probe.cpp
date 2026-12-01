#include "common/migrations.h"
#include "common/database.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QVariant>
#include <iostream>
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    if (args.size()!=3 || (args[1]!="server" && args[1]!="client")) return 2;
    QString error;
    if (!palletizing::initializeDatabase(args[2],args[1]=="server" ? palletizing::DatabaseKind::Server : palletizing::DatabaseKind::Client,&error)) {
        std::cerr<<error.toStdString()<<std::endl; return 1;
    }
    QString sqliteVersion;
    if (!palletizing::withSqliteDatabase(args[2],&error,[&](QSqlDatabase& db,QString*) {
        QSqlQuery query(db);
        if (!query.exec("SELECT sqlite_version()") || !query.next()) return false;
        sqliteVersion=query.value(0).toString();return true;
    })) return 3;
    const QJsonObject result{{"event","migration_ok"},{"kind",args[1]},
                             {"schema_version",1},{"sqlite_version",sqliteVersion}};
    std::cout<<QJsonDocument(result).toJson(QJsonDocument::Compact).constData()<<std::endl;
    return 0;
}
