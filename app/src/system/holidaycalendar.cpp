// SPDX-License-Identifier: MIT
#include "holidaycalendar.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

using HolidayCalendar::Holiday;

namespace {
const QString kNational = QStringLiteral("Feriado nacional");

// The file's names are long ("Paso a la Inmortalidad del Gral. Don Martín
// Miguel de Güemes (17/6)"): shorter ones for the best known.
QString shortName(const QString &official)
{
    static const QList<std::pair<QString, QString>> names{
        {QStringLiteral("Memoria por la Verdad"), QStringLiteral("Día de la Memoria")},
        {QStringLiteral("Malvinas"), QStringLiteral("Día de Malvinas")},
        {QStringLiteral("Viernes Santo"), QStringLiteral("Viernes Santo")},
        {QStringLiteral("Revolución de Mayo"), QStringLiteral("Revolución de Mayo")},
        {QStringLiteral("Güemes"), QStringLiteral("Paso a la Inmortalidad de Güemes")},
        {QStringLiteral("Belgrano"), QStringLiteral("Día de la Bandera")},
        {QStringLiteral("San Martín"), QStringLiteral("Paso a la Inmortalidad de San Martín")},
        {QStringLiteral("Soberanía Nacional"), QStringLiteral("Soberanía Nacional")},
        {QStringLiteral("Inmaculada Concepción"), QStringLiteral("Inmaculada Concepción")},
        {QStringLiteral("fines turísticos"), QStringLiteral("Puente turístico")},
    };
    for (const auto &[part, name] : names)
        if (official.contains(part, Qt::CaseInsensitive))
            return name;
    QString name = official;
    if (name.endsWith(u')') && name.contains(u'(')) // "(20/11)": its usual date
        name.truncate(name.lastIndexOf(u'('));
    return name.simplified();
}

void sortByDate(QList<Holiday> &holidays)
{
    std::stable_sort(holidays.begin(), holidays.end(),
                     [](const Holiday &a, const Holiday &b) { return a.date < b.date; });
}
} // namespace

std::optional<QList<Holiday>> HolidayCalendar::parse(const QByteArray &json, int year, const QString &province)
{
    QList<Holiday> holidays;
    const QJsonArray items = QJsonDocument::fromJson(json)
                                 .object().value(QStringLiteral("mainEntity"))
                                 .toObject().value(QStringLiteral("itemListElement")).toArray();
    for (const QJsonValue &element : items) {
        const QJsonObject item = element.toObject().value(QStringLiteral("item")).toObject();
        const QDate date = QDate::fromString(item.value(QStringLiteral("startDate")).toString(), Qt::ISODate);
        const QString name = item.value(QStringLiteral("name")).toString().simplified();
        const QString type = item.value(QStringLiteral("additionalProperty"))
                                 .toObject().value(QStringLiteral("value")).toString();
        // A file also carries January 1 of the next year.
        if (date.year() != year || name.isEmpty())
            continue;
        if (type == QLatin1String("inamovible") || type == QLatin1String("trasladable")) {
            holidays.append({date, shortName(name), kNational});
        } else if (type == QLatin1String("turistico")) {
            holidays.append({date, shortName(name), QStringLiteral("Día no laborable")});
        } else if (type == QLatin1String("especial")) {
            // "Visita de … feriado en Córdoba y Ciudad Autónoma de Buenos Aires"
            const qsizetype where = name.indexOf(QLatin1String("feriado en"), 0, Qt::CaseInsensitive);
            if (where > 0 && name.indexOf(province, where) > 0)
                holidays.append({date, name.left(where).trimmed(), QStringLiteral("Feriado en ") + province});
        }
    }
    // Every year has at least the law's eleven fixed days: fewer is another
    // file, or half of this one.
    if (holidays.size() < 11)
        return std::nullopt;
    sortByDate(holidays);
    return holidays;
}

// The anonymous Gregorian algorithm (Meeus).
QDate HolidayCalendar::easter(int year)
{
    const int a = year % 19, b = year / 100, c = year % 100;
    const int h = (19 * a + b - b / 4 - (b - (b + 8) / 25 + 1) / 3 + 15) % 30;
    const int l = (32 + 2 * (b % 4) + 2 * (c / 4) - h - c % 4) % 7;
    const int m = (a + 11 * h + 22 * l) / 451;
    const int n = h + l - 7 * m + 114;
    return {year, n / 31, n % 31 + 1};
}

QDate HolidayCalendar::moved(const QDate &date)
{
    switch (date.dayOfWeek()) {
    case Qt::Tuesday:
    case Qt::Wednesday:
        return date.addDays(1 - date.dayOfWeek());
    case Qt::Thursday:
    case Qt::Friday:
        return date.addDays(8 - date.dayOfWeek());
    default:
        return date;
    }
}

QList<Holiday> HolidayCalendar::byLaw(int year)
{
    const auto fixed = [year](int month, int day, const char *name) {
        return Holiday{QDate(year, month, day), QString::fromUtf8(name), kNational};
    };
    const auto movable = [year](int month, int day, const char *name) {
        const QDate date(year, month, day);
        return Holiday{moved(date), QString::fromUtf8(name),
                       date.dayOfWeek() >= Qt::Saturday ? QStringLiteral("Feriado nacional · Puede cambiar de día")
                                                        : kNational};
    };
    const QDate sunday = easter(year);
    QList<Holiday> holidays{
        fixed(1, 1, "Año Nuevo"),
        {sunday.addDays(-48), QStringLiteral("Carnaval"), kNational},
        {sunday.addDays(-47), QStringLiteral("Carnaval"), kNational},
        fixed(3, 24, "Día de la Memoria"),
        fixed(4, 2, "Día de Malvinas"),
        {sunday.addDays(-2), QStringLiteral("Viernes Santo"), kNational},
        fixed(5, 1, "Día del Trabajador"),
        fixed(5, 25, "Revolución de Mayo"),
        movable(6, 17, "Paso a la Inmortalidad de Güemes"),
        fixed(6, 20, "Día de la Bandera"),
        fixed(7, 9, "Día de la Independencia"),
        movable(8, 17, "Paso a la Inmortalidad de San Martín"),
        movable(10, 12, "Día del Respeto a la Diversidad Cultural"),
        movable(11, 20, "Soberanía Nacional"),
        fixed(12, 8, "Inmaculada Concepción"),
        fixed(12, 25, "Navidad"),
    };
    sortByDate(holidays);
    return holidays;
}
