#pragma once
#include <QList>
#include <QSqlDatabase>
#include <QStringList>
namespace palletizing {
enum class DatabaseKind { Server, Client };
struct Migration {
    int version;
    QString name;
    QStringList statements;
    QString checksum() const; // SHA-256 of the ordered statements, with length framing.
};
QList<Migration> bundledMigrations(DatabaseKind);
bool migrateDatabase(QSqlDatabase&, DatabaseKind, const QList<Migration>&, QString* error);
bool initializeDatabase(const QString& path, DatabaseKind, QString* error);
}
