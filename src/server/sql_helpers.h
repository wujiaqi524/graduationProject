#pragma once
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>
namespace palletizing {
struct DatabaseFailure {};
inline QSqlQuery checkedQuery(QSqlDatabase& db,const QString& statement,const QVariantList& values={}) {
    QSqlQuery query(db);
    if(!query.prepare(statement))throw DatabaseFailure{};
    for(const auto& value:values)query.addBindValue(value);
    if(!query.exec())throw DatabaseFailure{};
    return query;
}
}
