// SPDX-License-Identifier: MIT
//
// Calendar math for the Calendario page, as a plain ES module so it can be
// unit-tested without a UI (tests/tst_ui.cpp loads it with QJSEngine).
// Months are 0-based, as in JavaScript's Date.

// Argentina's fixed national holidays ("feriados inamovibles"). The movable
// ones (moved to a Monday by law) and Carnival/Easter need a yearly table:
// not handled yet.
export const fixedHolidays = {
    "0-1": "Año Nuevo",
    "2-24": "Día de la Memoria",
    "3-2": "Día de Malvinas",
    "4-1": "Día del Trabajador",
    "4-25": "Revolución de Mayo",
    "5-20": "Día de la Bandera",
    "6-9": "Día de la Independencia",
    "11-8": "Inmaculada Concepción",
    "11-25": "Navidad",
};

export const monthNames = ["Enero", "Febrero", "Marzo", "Abril", "Mayo", "Junio", "Julio",
                           "Agosto", "Septiembre", "Octubre", "Noviembre", "Diciembre"];
export const dayNames = ["Domingo", "Lunes", "Martes", "Miércoles", "Jueves", "Viernes", "Sábado"];

export function holidayName(month, day) {
    return fixedHolidays[month + "-" + day] || "";
}

// The six weeks shown for a month, starting on Monday: 42 cells.
export function monthCells(year, month, today) {
    const first = new Date(year, month, 1);
    const offset = (first.getDay() + 6) % 7; // Monday = 0
    const cells = [];
    for (let i = 0; i < 42; ++i) {
        const d = new Date(year, month, 1 - offset + i);
        const inMonth = d.getMonth() === month;
        cells.push({
            day: d.getDate(),
            weekday: d.getDay(),
            inMonth: inMonth,
            isToday: d.getFullYear() === today.getFullYear() && d.getMonth() === today.getMonth()
                     && d.getDate() === today.getDate(),
            holiday: inMonth ? holidayName(month, d.getDate()) : "",
        });
    }
    return cells;
}

// The holidays of one month, in order: [{ day, name }].
export function holidaysOf(month) {
    return Object.keys(fixedHolidays)
        .filter(key => Number(key.split("-")[0]) === month)
        .map(key => ({ day: Number(key.split("-")[1]), name: fixedHolidays[key] }))
        .sort((a, b) => a.day - b.day);
}

// ISO 8601 week number: weeks start on Monday and week 1 holds the first
// Thursday of the year.
export function isoWeek(date) {
    const d = new Date(Date.UTC(date.getFullYear(), date.getMonth(), date.getDate()));
    const weekday = d.getUTCDay() || 7;
    d.setUTCDate(d.getUTCDate() + 4 - weekday);
    const yearStart = Date.UTC(d.getUTCFullYear(), 0, 1);
    return Math.ceil(((d - yearStart) / 86400000 + 1) / 7);
}
