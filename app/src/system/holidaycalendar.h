// SPDX-License-Identifier: MIT
#pragma once

#include <QByteArray>
#include <QDate>
#include <QList>
#include <QString>

#include <optional>

// Argentina's holidays of one year, from two sources:
//
// - the official file of Jefatura de Gabinete (datos.gob.ar, "Feriados
//   nacionales", CC BY 4.0), one per year;
// - the dates that Law 27.399 fixes, for a year whose file is not out yet. In
//   January 2027, the file for 2027 was not.
namespace HolidayCalendar {

struct Holiday {
    QDate date;
    QString name;   // "Día de la Memoria"
    QString detail; // "Feriado nacional"
};

// What the official file says about `year`, in order. The file mixes in the
// non-working days of each religion ("no_laborable"): left out. The holidays
// of some provinces only ("especial") are kept if they name `province`.
// Nothing, if this is not such a file.
std::optional<QList<Holiday>> parse(const QByteArray &json, int year, const QString &province);

// Law 27.399, articles 1 and 6. It lacks the tourist bridge days, which the
// government picks each year, and leaves on its date a movable holiday that
// falls on a weekend: since Decree 614/2025 the government may move it.
QList<Holiday> byLaw(int year);

QDate easter(int year);

// A movable holiday on Tuesday or Wednesday goes to the Monday before; on
// Thursday or Friday, to the Monday after.
QDate moved(const QDate &date);

} // namespace HolidayCalendar
